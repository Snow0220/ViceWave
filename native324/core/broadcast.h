// SPDX-License-Identifier: GPL-3.0-only
// Independent, read-only adapter for the same 1.0.2.1 wave pool as Beta2 R2 audio.c.
// Only the existing worker touches this state. No game callbacks or retained game pointers.
#pragma once
#include "dispatch.h"
enum { BC_POOL=0x09af29f8, BC_MASK=0x09aeb630, BC_CLOCK=BC_MASK+0x23a8,
       BC_BANKS=0x0a9246e8, BC_STRIDE=0x868, BC_LIMIT=1280 };
typedef struct {P objects;U capacity,stride;} BPool;
typedef struct {U reserved,samples,levels,format;} BCursor;
typedef struct {uint16_t bank,index;} BPair;
typedef struct {U serial,addr,ms;ULONGLONG advanced;} BHistory;
typedef struct {
    BHistory prev[BC_LIMIT];U serial,station,decoded,stream,pos,mixed,hits,reads;
    U confirmed,mode,count,draws; bool valid,visible;
    const char *why;Recording rec;Frame frame;
} Broadcast;
static Broadcast bc;
static const Program *bc_lookup(const Catalog *cat,U station,U stream,U addr){
    U l=0,h=cat->program_count;
    while(l<h){U m=l+(h-l)/2;if(cat->programs[m].stream<stream)l=m+1;else h=m;}
    const Program *found=NULL;
    for(;l<cat->program_count&&cat->programs[l].stream==stream;l++){
        const Program *p=cat->programs+l;
        if(p->address!=addr||!p->duration||(p->station&&p->station!=station))continue;
        if(found&&found->address!=p->address)return NULL;
        found=p;
    }
    return found;
}
static const Program *wave_identify(const Catalog *cat,U station,P banks,BPair pair,Entry *call,uint64_t *offset){
    P resource,dir;U header[14],test;
    if(pair.bank>INT16_MAX||!PTR(banks+(P)pair.bank*BC_STRIDE+8,resource)||
       !PTR(resource+0x30,dir)||!read_at(dir,header,16)||header[0]!=0x54414441)return NULL;
    U n=header[2],stream,address;
    if(header[1]==0xff250001&&n==2){
        if(!GET(dir,header)||!catalog_is_stem(header))return NULL;
        stream=header[9]&STREAM_MASK;address=catalog_stem(cat,header);
    }else if(header[1]==0xff020001&&n&&n<=65535&&pair.index<n){
        // catalog_bank reads only the first, middle, last and two trailer words.
        static U words[65541];U *entries=words+4;memcpy(words,header,16);
        P a=dir+16;
        if(!GET(a+4u*pair.index,test))return NULL;
        stream=test&STREAM_MASK;
        U lo=0,hi=cat->program_count;
        while(lo<hi){U mid=lo+(hi-lo)/2;if(cat->programs[mid].stream<stream)lo=mid+1;else hi=mid;}
        if(!call&&(lo==cat->program_count||cat->programs[lo].stream!=stream))return NULL;
        if(!GET(a,entries[0])||!GET(a+4u*(n/2),entries[n/2])||
           !read_at(a+4u*(n-1),entries+n-1,12))return NULL;
        const Bank *bank=catalog_bank(cat,words,entries);
        if(!bank||!GET(dir+8,test)||test!=n)return NULL;
        Entry slot=cat->slots[bank->base+pair.index];
        if((slot.key&STREAM_MASK)!=stream)return NULL;
        if((slot.key>>29)!=RADIO){
            P current;
            if(call&&GET(resource+0x30,current)&&current==dir){*call=slot;*offset=bank->offset;}
            return NULL;
        }
        address=slot.address;
    }else return NULL;
    P check;
    if(address==UINT32_MAX||!GET(resource+0x30,check)||check!=dir)return NULL;
    return bc_lookup(cat,station,stream,address);
}
#ifdef VW_TEST
static const Program *bc_identify(const Catalog *cat,U station,P banks,BPair pair){
    return wave_identify(cat,station,banks,pair,NULL,NULL);
}
#endif
static void bc_poll(P base,Catalog *cat,U station,ULONGLONG now,int delay){
    bc.visible=false;bc.stream=bc.pos=bc.mixed=bc.hits=bc.reads=bc.confirmed=0;
    bc.why="off";bc.serial++;
    if(!station||station!=bc.station){
        if(bc.station||station)memset(bc.prev,0,sizeof bc.prev);
        bc.station=station;bc.valid=false;
    }
    if((!station&&!dispatch.enabled)||!cat||!cat->view)return;
    BPool pool;P banks;U mask[BC_LIMIT/32];static BCursor time[BC_LIMIT];
    bc.why="pool";
    if(!GET(base+BC_POOL,pool)||pool.objects<65536||pool.objects>=0x800000000000ULL||
       !pool.capacity||pool.capacity>BC_LIMIT||pool.stride<0xc0||pool.stride>1024||
       !PTR(base+BC_BANKS,banks)||!GET(base+BC_MASK,mask)||
       !read_at(base+BC_CLOCK,time,pool.capacity*sizeof *time))return;
    const Program *best=NULL;U position=0,score=0;bool clash=false;
    bc.why="no_match";
    for(U i=0;i<pool.capacity;i++){
        BCursor c=time[i];U rate=c.format&65535,ch=(c.format>>16)&3;
        if(!(mask[i/32]&(1u<<(i%32)))||(c.format&0x180000)!=0x180000||!c.samples||
           c.samples==UINT32_MAX||rate<8000||!ch)continue;
        bc.mixed++;
        P slot=pool.objects+(P)i*pool.stride+0x68;BPair pair,again;
        if(!GET(slot,pair))continue;
        bc.reads++;
        Entry call={0};uint64_t offset=0;
        const Program *p=wave_identify(cat,station,banks,pair,dispatch.enabled?&call:NULL,&offset);
        if((!p&&!call.key)||!GET(slot,again)||memcmp(&pair,&again,sizeof pair))continue;
        if(call.key)calls_sample(cat,call,offset,i,(U)(((uint64_t)c.samples*1000)/(rate*ch)),now,delay);
        if(!station||!p)continue;
        bc.hits++;
        U ms=(U)(((uint64_t)c.samples*1000)/(rate*ch));
        if(ms>=p->duration)continue;
        BHistory *h=bc.prev+i;
        bool same=h->serial+1==bc.serial&&h->addr==p->address&&ms>=h->ms;
        ULONGLONG advanced=same?(ms>h->ms?now:h->advanced):0;
        *h=(BHistory){bc.serial,p->address,ms,advanced};
        if(!advanced||now-advanced>180){bc.why="waiting";continue;}
        bc.confirmed++;
        U priority=p->mode==SPEECH?3:p->station?2:1;
        if(priority>score){best=p;score=priority;position=ms;clash=false;}
        else if(priority==score&&best&&p->address!=best->address)clash=true;
    }
    if(!best)return;
    if(clash){bc.why="ambiguous";return;}
    bc.stream=best->stream;bc.pos=position;bc.mode=best->mode;
    if(!bc.valid||bc.decoded!=best->address){
        bc.valid=catalog_read(cat,best->address,&bc.rec)&&bc.rec.kind==RADIO;
        if(!bc.valid){bc.why="decode_failed";return;}
        bc.decoded=best->address;bc.count++;
    }
    int64_t adjusted=(int64_t)position-delay;
    bc.why="gap";
    if(adjusted<0||adjusted>=best->duration)return;
    bc.frame.lines[PROGRAM].alpha=0;
    playback_program(&bc.frame,&bc.rec,(U)adjusted,BILINGUAL);
    bc.visible=bc.frame.lines[PROGRAM].alpha>0;
    if(bc.visible){bc.draws++;bc.why="cue";}
}
static void bc_packet(QtPacket *p,const Layout *l,bool active){
    p->present[0]=0;p->podcast=0;
    const Channel *c=l->channels+BROADCAST;
    if(!active||!bc.visible||!c->enabled||!c->opacity)return;
    DWORD values[]={c->horizontal,c->vertical,c->size,c->language,c->opacity,c->color};
    memcpy(p->channels[0],values,sizeof values);
    p->podcast=bc.mode==PODCAST;
    const Caption *line=bc.frame.lines+PROGRAM;
    memcpy(p->media[0],line->zh,MAX_TEXT);memcpy(p->media[1],line->original,MAX_TEXT);
    p->present[0]=1;
}

