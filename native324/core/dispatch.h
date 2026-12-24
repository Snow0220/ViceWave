#pragma once
#include "police.h"
// Independent of station selection. Only reuse confirmed, advancing voices.
typedef struct {
    Recording rec;
    U stream,role,kind,slot,position,stamp;
    uint64_t id;
    ULONGLONG advanced;
    const Cue *cue;
} CallLane;
static struct {
    CallLane lanes[3];
    U serial,mask,hits,shown,hold,owner,agency,number;
    bool enabled;
    uint64_t next;
} dispatch;
static void calls_clear(void){
    for(int i=0;i<3;i++){dispatch.lanes[i].id=0;dispatch.lanes[i].cue=NULL;}
    dispatch.shown=dispatch.hits=0;
}
static void calls_config(const wchar_t *settings){
    dispatch.mask=0;
    if(GetPrivateProfileIntW(L"Subtitles",L"Officers",1,settings))dispatch.mask|=(1u<<OFFICER)|(1u<<OFFICER_RADIO);
    if(GetPrivateProfileIntW(L"Subtitles",L"Central",1,settings))dispatch.mask|=1u<<CENTRAL;
    if(GetPrivateProfileIntW(L"Subtitles",L"Air",1,settings))dispatch.mask|=(1u<<HELI)|(1u<<AVIATION);
    dispatch.hold=GetPrivateProfileIntW(L"Subtitles",L"DispatchHoldMs",3500,settings);
    if(dispatch.hold>10000)dispatch.hold=3500;
    calls_clear();
}
static void calls_begin(bool active){
    if(!active||card.owner!=dispatch.owner||card.agency!=dispatch.agency||card.number!=dispatch.number)calls_clear();
    dispatch.enabled=active&&dispatch.mask;
    dispatch.owner=card.owner;dispatch.agency=card.agency;dispatch.number=card.number;
    dispatch.serial++;dispatch.hits=dispatch.shown=0;
}
static void calls_sample(Catalog *cat,Entry e,uint64_t offset,U i,U ms,ULONGLONG now,int delay){
    U kind=e.key>>29,stream=e.key&STREAM_MASK;
    if(kind<OFFICER||kind>OFFICER_RADIO||!(dispatch.mask&(1u<<kind))||e.address==UINT32_MAX)return;
    dispatch.hits++;
    CallLane *lane=NULL;
    for(int j=0;j<3;j++){
        CallLane *v=dispatch.lanes+j;
        if(v->id&&v->slot==i&&v->stream==stream&&v->rec.address==e.address){lane=v;break;}
        if(v->stamp!=dispatch.serial&&(!lane||!v->id||(lane->id&&v->advanced<lane->advanced)))lane=v;
    }
    if(!lane)return;
    if(!lane->id||lane->slot!=i||lane->stream!=stream||lane->rec.address!=e.address||lane->stamp+1!=dispatch.serial||ms<lane->position){
        lane->id=0;lane->cue=NULL;
        if(!catalog_read(cat,e.address,&lane->rec)||lane->rec.kind!=kind||ms>=lane->rec.duration)return;
        unsigned role=0,len=0;
        police_intel(offset,stream,&role,&len);
        lane->role=role&&role<=4?role:kind==CENTRAL?1:(kind==HELI||kind==AVIATION)?3:2;
        lane->kind=kind;lane->slot=i;lane->stream=stream;lane->id=++dispatch.next;
        lane->advanced=0;
    }else if(ms>lane->position){
        lane->advanced=now;
        int64_t pos=(int64_t)ms-delay;
        const Cue *cue=pos>=0?recording_cue(&lane->rec,(U)pos):NULL;
        if(cue){lane->cue=cue;}else lane->cue=NULL;
    }
    lane->position=ms;lane->stamp=dispatch.serial;
}
static void calls_finish(ULONGLONG now){
    dispatch.shown=0;
    for(int j=0;j<3;j++){
        CallLane *v=dispatch.lanes+j;
        if(!v->id)continue;
        if(!dispatch.enabled||(!v->advanced&&v->stamp!=dispatch.serial)||
           (v->advanced&&now-v->advanced>(dispatch.hold>180?dispatch.hold:180))){
            v->id=0;v->cue=NULL;
        }
        if(v->cue)dispatch.shown++;
    }
}
static void calls_packet(QtPacket *p,bool on){
    for(int j=0;j<3;j++){
        CallLane *v=dispatch.lanes+j;const Cue *q=v->cue;
        if(!on||!dispatch.enabled||!q||!v->id){
            if(p->calls[j].lo||p->calls[j].hi)memset(p->calls+j,0,sizeof p->calls[j]);
            continue;
        }
        bool tw=subtitle_hant&&q->hant_size;size_t len=tw?q->hant_size:q->zh_size;
        memset(p->calls+j,0,sizeof p->calls[j]);
        if(len>=MAX_TEXT||q->original_size>=MAX_TEXT)continue;
        p->calls[j].lo=(U)v->id;p->calls[j].hi=(U)(v->id>>32);
        p->calls[j].kind=v->kind;p->calls[j].role=v->role;
        if(len)memcpy(p->calls[j].zh,tw?q->original+q->original_size:q->zh,len);
        if(q->original_size)memcpy(p->calls[j].en,q->original,q->original_size);
    }
}
