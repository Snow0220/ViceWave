#pragma once
#include "catalog.h"
#include <math.h>
typedef struct {int ms; const char *source;} Position;
typedef struct {Catalog catalog;Recording recording;U track;const char *status;} Library;
typedef struct {int index;U start,end;const char *status;} Match;
static Position position_seconds(double seconds,const char *source){
    if(!isfinite(seconds)||seconds<0||seconds>=86400)return (Position){-1,"invalid"};
    return (Position){(int)((float)seconds*1000.0f),source};
}
static Position stream_time(P base,P item){
    struct Handle {U generation;uint16_t slot;uint8_t flags,pad;} h,check;
    P pools,data;U stride,gen;unsigned char mode;double sec;
    Position no={-1,"no_stream"};
    if(!GET(item+0x340,h)||!h.generation||(h.flags&15)==15||(h.slot&2047)>=1280||
       !PTR(base+0xab73aa0,pools)||!GET(base+0xab73a88,stride)||stride<0x178||stride>0x100000)return no;
    P group=pools+(h.flags&15)*0x8ad0;
    U idx=h.slot&2047;
    P ref=group+((h.flags&16)?0x7608:0x6208)+4*idx;
    if(!GET(ref,gen)||gen!=h.generation||!PTR(group+0x8ab8,data))return no;
    P stream=data+(P)stride*idx;
    if(!GET(stream+0xfe,mode)||(mode&3)!=2||!GET(stream+0x170,sec)||
       !GET(ref,gen)||gen!=h.generation||!GET(item+0x340,check)||memcmp(&check,&h,sizeof h))return no;
    return position_seconds(trunc(sec*1000.0)*0.001,"stream");
}
static Position item_time(P base,P item){
    struct Timing {P ref;double origin,offset;} t,again;
    Position pos={-1,"no_clock"};
    if(!GET(item+0x78,t)||!isfinite(t.origin)||!isfinite(t.offset))return pos;
    uint16_t i;P mixer;unsigned char active;double now;
    if(t.origin>=0&&t.ref>=65536&&t.ref<0x800000000000ULL&&GET(t.ref+8,i)&&i<=204&&PTR(base+0xa924088,mixer)){
        P clock=mixer+0x1660+0x3030+i*0x468;
        if(GET(clock+0x460,active)&&active&&GET(clock,now)&&isfinite(now)){
            double elapsed=now-t.origin+t.offset;
            pos=position_seconds(elapsed<0?0:elapsed,"mixer");
        }
    }
    if(pos.ms<0)pos=stream_time(base,item);
    // The saved offset alone is not proof that audio is advancing.
    if(!GET(item+0x78,again)||memcmp(&t,&again,sizeof t))return (Position){-1,"timing_changed"};
    return pos;
}
static Position position_read(P base,const Radio *r,U chosen){
    Position no={-1,"none"};
    if(!chosen||!r->play||!r->radio||r->tuning)return no;
    P list,entries[64],again,meta;U count,check;
    if(!GET(r->play+0x14,count)||count<1||count>64||!PTR(r->play+0x18,list)||
       !read_at(list,entries,count*sizeof(P)))return (Position){-1,"list"};
    for(U j=count;j>0;j--){
        P e=entries[j-1],song;U kind,state,id;
        if(e<65536||e>=0x800000000000ULL||(e&7)||!GET(e+0x90,kind)||kind!=1||
           !GET(e+0x54,state)||state<2||state>5||!record(e+0x2f8,&song,&id)||id!=chosen)continue;
        Position p=item_time(base,e);
        if(!GET(e+0x2f8,again)||again!=song||!GET(song+8,check)||check!=chosen||
           !GET(e+0x54,check)||check!=state||!GET(list+8*(j-1),again)||again!=e||
           !GET(r->play+0x18,again)||again!=list||!GET(r->play+0x14,check)||check!=count||
           !record(r->play+0x360,&meta,&check)||check!=r->station||
           !GET(r->radio+0x1c0,again)||again!=r->play||!GET(r->radio+0x38c,check)||check==3)
            return (Position){-1,"changed"};
        return p;
    }
    return (Position){-1,"not_in_list"};
}
static Match lyric(Library *lib,U track,int ms){
    Match m={-1,0,0,"idle"};
    if(!track)return m;
    if(!lib||!lib->catalog.view){m.status="no_catalog";return m;}
    Recording *r=&lib->recording;
    if(track!=lib->track){
        lib->track=track;r->count=0;
        U addr=catalog_track(&lib->catalog,track);
        if(addr==UINT32_MAX)lib->status="unmapped";
        else if(!catalog_read(&lib->catalog,addr,r))lib->status="bad_record";
        else if(r->kind!=MUSIC)lib->status="program";
        else lib->status="music";
    }
    m.status=lib->status;
    if(!r->count||r->kind!=MUSIC)return m;
    if(ms<0){m.status="no_clock";return m;}
    const Cue *c=recording_cue(r,(U)ms);
    if(!c){m.status="gap";return m;}
    return (Match){(int)(c-r->cues),c->start,c->end,"cue"};
}
