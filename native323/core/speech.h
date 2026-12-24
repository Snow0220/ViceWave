#pragma once
// Read-only snapshots. Never call into game objects or retain raw pointers between polls.
typedef struct { P a,b; } ActorKey;
typedef struct { unsigned char tag[16]; struct {ActorKey key;P link;} item[16]; } ActorBucket;
_Static_assert(sizeof(ActorBucket)==0x190,"actor layout");
typedef struct {float x,y,z;int16_t cx,cy;} Coords;
typedef struct {U voice,alt,query,partial,take;} SpeechKey;
typedef struct {U stage,total,valid,nearby,owner,component,objects,playing,keys,hits,visible;} Probe;
typedef struct {U actor,voice,stream,start;bool seen;Recording rec;const Cue *cue;} VoiceLane;
static VoiceLane lanes[2];
static Probe probe;
static P turn64(P x,int k){return (x<<k)|(x>>(64-k));}
static P mix64(P x){
    x=(x^(x>>33))*0xff51afd7ed558ccdULL;
    x=(x^(x>>33))*0xc4ceb9fe1a85ec53ULL;
    return x^(x>>33);
}
// Murmur3 x64, one 16-byte entity key, seed zero.
static U actor_index(ActorKey key){
    const P a=0x87c37b91114253d5ULL,b=0x4cf5ad432745937fULL;
    P u=turn64(turn64(key.a*a,31)*b,27)*5+0x52dce729;
    P v=(turn64(turn64(key.b*b,33)*a,31)+u)*5+0x38495ab5;
    u^=16;v^=16;u+=v;v+=u;
    return (U)(mix64(u)+mix64(v));
}
static P player_entity(P base){
    P user,node,object,vt,fn,map;U n;ActorKey key;
    if(!PTR(base+0xab56e38,user)||!PTR(user+0x10,node))return 0;
    probe.stage=1;
    for(int i=0;i<48;i++){
        if(!PTR(node,object)||!PTR(object,vt)||!GET(vt+8,fn))return 0;
        if(fn==base+0x52488c0){
            probe.stage=2;
            if(!GET(object+8,key)||!key.a||!GET(base+0x7445e40,n)||!n||n>1048576||
               (n&(n-1))||!PTR(base+0x7445e48,map))return 0;
            U h=actor_index(key);probe.stage=3;
            for(U k=0;k<n&&k<8;k++){
                ActorBucket b;
                if(!GET(map+(((h>>7)+k)&(n-1))*sizeof b,b))return 0;
                for(int j=0;j<16;j++)if(b.tag[j]==(h&127)&&!memcmp(&key,&b.item[j].key,sizeof key)){
                    P entity;ActorKey check;probe.stage=4;
                    return PTR(b.item[j].link+0x18,entity)&&GET(object+8,check)&&
                        !memcmp(&check,&key,sizeof key)?entity:0;
                }
                if(memchr(b.tag,128,16))break;
            }
            return 0;
        }
        if(!PTR(node+8,node))break;
    }
    return 0;
}
static bool ped_id(U h){return (h&0x3e0000)==0x60000&&(h&0x1ffff)!=0x1ffff;}
static P ped_row(P base,U h,U col){
    P indices,pool,rows,stride;U step;uint16_t idx;
    if(!ped_id(h)||!GET(base+0xabbeecc,step)||step<=col||step>4096||
       !PTR(base+0xabbeed8,indices)||!PTR(base+0xabbeee8,pool)||
       !GET(indices+2ULL*((h&0x1ffff)*step+col),idx)||idx==65535||
       !PTR(pool+col*16,rows)||!GET(pool+col*16+8,stride)||
       stride<(col==11?0x3ec:0x68)||stride>0x100000)return 0;
    return rows+idx*stride;
}
static P resolve_ped(P base,U h){
    P pool,data,flags;U mask,f,stride,id,index=h&0x1ffff;
    if(!ped_id(h)||!PTR(base+0xabbe7d8,pool)||!PTR(pool+0x28,flags)||
       !GET(flags+4*index,f)||((f>>17)&1023)!=(h>>22)||!GET(pool+0x30,mask)||
       (mask&~f)||!PTR(pool,data)||!GET(pool+8,stride)||stride<160||stride>0x100000)return 0;
    P p=data+(P)stride*index;
    return GET(p+0x9c,id)&&id==h?p:0;
}
static bool within(Coords a,Coords b,U meters){
    float x=(a.x-b.x)+32.f*(a.cx-b.cx),y=(a.y-b.y)+32.f*(a.cy-b.cy),z=a.z-b.z;
    return meters&&meters<=30&&x*x+y*y+z*z<=meters*meters;
}
static U speech_stream(SpeechKey s){
    if(s.query&&s.query!=UINT32_MAX)return s.query&STREAM_MASK;
    if(!s.partial||!s.take||s.take>9999)return 0;
    char buf[16];snprintf(buf,sizeof buf,"_%02u",s.take);
    U h=s.partial;
    for(const char *p=buf;*p;p++){h=(h+(unsigned char)*p)*1025;h^=h>>6;}
    h*=9;return ((h^(h>>11))*32769)&STREAM_MASK;
}
#include "trace.h"
static const char *accept_voice(Catalog *cat,U actor,U voice,U stream,U ms,int limit){
    const Entry *e=catalog_speech(cat,voice,stream);
    if(!e)return tracing()?miss_reason(cat,voice,stream):"miss";
    if((e->key>>29)!=NPC)return "non_npc";
    probe.hits++;
    VoiceLane *slot=NULL;
    for(int i=0;i<limit;i++){
        VoiceLane *v=lanes+i;
        if(v->actor==actor){
            if(v->voice==voice&&v->stream==stream){v->seen=true;return "match";}
            if(v->seen)return "actor_busy";
            slot=v;break;
        }
        if(!v->actor&&!slot)slot=v;
    }
    if(!slot)return "lanes_full";
    slot->actor=0;slot->cue=NULL;
    if(!catalog_read(cat,e->address,&slot->rec))return "decode_failed";
    if(slot->rec.kind!=NPC)return "wrong_kind";
    if(!slot->rec.count)return "empty";
    slot->actor=actor;slot->voice=voice;slot->stream=stream;slot->start=ms;slot->seen=true;
    return "match";
}
static void scan_speech(P base,P ped,U id,Catalog *cat,U ms,int limit){
    P row=ped_row(base,id,9),owner,vt,fn,list;uint16_t n;
    if(!row||!PTR(row+0x60,owner)||!PTR(owner,vt)||!GET(vt+0x160,fn))return;
    probe.owner++;
    if(fn!=base+0x504c120)return;
    P comp=group_component(base,owner+0x130,0xe41402ca);
    if(!comp)return;
    probe.component++;comp+=0x68;
    if(!GET(comp+0x18,n)||!n||n>8||!PTR(comp+0x10,list))return;
    for(int i=0;i<n;i++){
        P obj,data,again;U phase,check;unsigned char flags;SpeechKey key,copy;
        if(!PTR(list+i*8,obj)||!GET(obj+0x214,phase))continue;
        probe.objects++;
        if(phase!=5&&(phase==6||!GET(obj+0x2ac,flags)||!(flags&2)))continue;
        probe.playing++;
        if(!PTR(obj+0x1c8,data)||!GET(data+0xa30,key)){
            trace_event(id,(SpeechKey){0},0,"read_failed");continue;
        }
        if(!key.voice){trace_event(id,key,0,"no_id");continue;}
        if(!GET(ped+0x9c,check)||check!=id||!GET(obj+0x1c8,again)||again!=data||
           !GET(data+0xa30,copy)||memcmp(&copy,&key,sizeof key)){
            trace_event(id,(SpeechKey){0},0,"unstable");continue;
        }
        U stream=speech_stream(key);
        if(!stream){trace_event(id,key,0,"invalid_stream");continue;}
        probe.keys++;
        const char *reason=accept_voice(cat,id,key.voice,stream,ms,limit);
        trace_event(id,key,stream,reason);
    }
}
static void nearby(P base,Catalog *cat,U ms,U meters,int limit){
    P player=player_entity(base);U id;Coords origin;
    if(!player)return;
    probe.stage=5;
    if(!GET(player+0x9c,id)||!ped_id(id)||!GET(player+0x70,origin))return;
    probe.stage=6;
    P row=ped_row(base,id,11);struct {U h[24],count;} snapshot;
    if(!row||!GET(row+0x388,snapshot)||snapshot.count>24)return;
    probe.stage=7;probe.total=snapshot.count;
    for(U i=0;i<snapshot.count;i++){
        U h=snapshot.h[i];Coords pos;if(h==id)continue;
        P p=resolve_ped(base,h);
        if(!p||!GET(p+0x70,pos))continue;
        probe.valid++;
        if(!within(origin,pos,meters))continue;
        probe.nearby++;scan_speech(base,p,h,cat,ms,limit);
    }
}
static void speech_finish(U ms,int delay){
    probe.visible=0;
    for(int i=0;i<2;i++){
        VoiceLane *v=lanes+i;v->cue=NULL;
        if(!v->seen){v->actor=0;continue;}
        v->seen=false;
        int64_t pos=(int64_t)(U)(ms-v->start)-delay;
        if(pos>=0&&pos<3600000)v->cue=recording_cue(&v->rec,(U)pos);
        if(v->cue)probe.visible++;
    }
}
static void speech_packet(QtPacket *p,const Layout *layout,bool active){
    const Channel *c=layout->channels+DIALOGUE;
    p->x=c->horizontal;p->y=c->vertical;p->size=c->size;p->language=c->language;
    p->color=c->color;p->opacity=c->opacity;p->speakers=0;
    p->bindings[3]=(layout->subtitle_tw<<1)|(layout->interface_tw<<2);
    for(int i=0;i<2;i++){
        const Cue *q=active?lanes[i].cue:NULL;
        p->alpha[i]=0;p->text[2*i][0]=p->text[2*i+1][0]=0;
        if(!q)continue;
        bool tw=subtitle_hant&&q->hant_size;
        size_t len=tw?q->hant_size:q->zh_size;
        if(len>=MAX_TEXT||q->original_size>=MAX_TEXT)continue;
        if(len)memcpy(p->text[2*i],tw?q->original+q->original_size:q->zh,len);
        p->text[2*i][len]=0;
        if(q->original_size)memcpy(p->text[2*i+1],q->original,q->original_size);
        p->text[2*i+1][q->original_size]=0;
        p->alpha[i]=1000;p->kind[i]=NPC;p->speaker[i]='A'+i;p->speakers++;
    }
}
