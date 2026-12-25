#pragma once
#include "streets.h"
// Called by the single worker. No clock, star count or proximity can set a recognition bit.
enum { CARD_OFF, CARD_REPORTED, CARD_CHASE, CARD_SEARCH, CARD_HEAT, CARD_TRACK, CARD_PURSUIT };
typedef struct {U phase,mask,bearing,meters,top,layer,extra,cover,eyes,unit,owner,model,variant,street,seen_seconds;ULONGLONG stamp,road_stamp;uint64_t actor_model;U groom,accessory;bool area,anchored;U agency,handle,number;} Card;
static Card card;
// Agency history survives leaving a crime area. Until membership is independently
// verified, history is diagnostic only and cannot keep the renderer visible.
static bool card_visible(void){
    return card.phase!=CARD_OFF && card.phase!=CARD_HEAT;
}
static void update_card(const Law *v,ULONGLONG wall){
    Card out={.owner=v->player,.stamp=wall};
    if(!v->player||!strcmp(v->incident,"background")||!strcmp(v->incident,"switched")){
        card=(Card){0};return;
    }
    bool live=v->active==1&&v->subject==v->player;
    bool heat=v->active==0&&v->owned&&v->agency&&!strcmp(v->heat,"ok");
    if(!live&&!heat){
        if((v->active<0||!strcmp(v->heat,"incomplete"))&&card.owner==v->player&&wall-card.stamp<350)return;
        card=(Card){0};return;
    }
    const Present *p=&v->current;
    const Evidence *best=NULL;
    int score=-1;bool car=false,face=false;
    // A stable incident description takes precedence over older reports.
    for(U i=0;i<=v->records;i++){
        const Evidence *e;
        if(!i){
            if(!live||!v->stable)continue;
            e=&p->report;
        }else{
            const Clue *c=v->clues+i-1;
            if(c->owner!=pool_key(v->player)||c->key!=v->agency)continue;
            e=v->memory+i-1;
        }
        Match11 m=compare11(p,e);
        if((!i||!live||!v->stable||!p->report.person_ok)&&e->person_ok){
            if(m.face==1)face=true;
            if(m.clothes>score){score=m.clothes;best=e;}
        }
        if((!i||!live||!v->stable||!p->report.car_ok)&&m.car==2)car=true;
    }
    if(heat){
        bool local=false;
        for(U i=0;i<v->records;i++)if(v->clues[i].owner==pool_key(v->player)&&v->clues[i].key==v->agency)local=true;
        if(!local){card=(Card){0};return;}
        out.phase=CARD_HEAT;
    }else if(v->evasion==1)out.phase=CARD_CHASE;
    else if(v->evasion==6)out.phase=CARD_PURSUIT;
    else if(v->evasion==2||v->evasion==3){
        // No sighting timestamp yet: keep the search heading without asserting lost sight.
        out.phase=v->age<604800000u?CARD_SEARCH:CARD_TRACK;
    }
    else out.phase=v->evasion==0?CARD_REPORTED:CARD_TRACK;
    if(face){out.mask|=1;out.actor_model=v->actor_model;out.groom=p->current.part[0];out.accessory=p->current.part[6];out.cover=p->current.part[2];out.eyes=p->current.part[4];}
    // Observed positive at 8/10 and negative at 3/10. Keep the threshold provisional.
    if(score>=8&&best&&(best->look.part[8]||best->look.part[9]||best->look.part[10])){
        out.mask|=2;out.top=best->look.part[8];out.layer=best->look.part[9];out.extra=best->look.part[10];
    }
    if(car){out.mask|=4;out.unit=pool_key(p->vehicle);out.model=p->model[0];out.variant=p->model[1];}
    // State 6 showed pursuit stars without a new sighting. It cannot move an anchor.
    bool last=out.phase==CARD_SEARCH||out.phase==CARD_PURSUIT;
    bool prior_last=card.phase==CARD_SEARCH||card.phase==CARD_PURSUIT;
    bool seen=v->age<604800000u;
    if(last&&seen)out.seen_seconds=1+v->age/1000;
    out.agency=v->agency;out.handle=v->handle;out.number=v->number;
    bool same=card.owner==out.owner&&card.agency==out.agency&&card.handle==out.handle&&
              card.number==out.number&&wall>=card.stamp&&wall-card.stamp<=750;
    if(same&&card.anchored&&((last&&prior_last&&seen)||
       (out.phase==CARD_REPORTED&&card.phase==CARD_REPORTED))){
        out.anchored=true;out.street=card.street;out.area=true;
    }else if(last&&seen){
        if(out.phase==CARD_PURSUIT){
            if(same&&card.phase==CARD_CHASE&&card.street)out.street=card.street;
        }else if(v->range>=0)out.street=road_label(v->last_point,&out.area);
        out.anchored=out.street!=0;out.area=true;
    }else if(out.phase==CARD_CHASE&&seen&&v->range>=0){
        out.street=road_label(v->last_point,&out.area);
        if(out.street)out.road_stamp=wall;
        else if(same&&card.phase==CARD_CHASE&&card.street&&wall-card.road_stamp<=800){
            // Never renew the grace interval on a miss.
            out.street=card.street;out.road_stamp=card.road_stamp;out.area=true;
        }
    }else if(out.phase==CARD_REPORTED && (v->point_mask&1)){
        out.street=road_label(v->points[0],&out.area);
        out.anchored=true;out.area=true;
    }
    card=out;
}
static void fill_card(QtPacket *p,const Layout *layout,bool on){
    const Channel *c=layout->channels+DISPATCHES;
    DWORD cfg[]={c->horizontal,c->vertical,c->size,c->language,c->opacity,on?1u:0u};
    memcpy(p->police,cfg,sizeof cfg);
    p->radio_x=layout->radio_x;p->radio_y=layout->radio_y;p->voice_size=layout->radio_size;
    p->card_bg=layout->card_bg;p->card_ink=c->color;p->voice_ink=layout->radio_color;
    p->incident=p->recognition=0;memset(p->intel6,0,sizeof p->intel6);
    if(!on)return;
    p->recognition=card.mask;
    p->incident=4u|((card.phase==CARD_CHASE||card.phase==CARD_PURSUIT)?2u|(1u<<19):card.phase==CARD_SEARCH?1u:0u);
    if(card.mask&4)p->incident|=(1u+card.unit%4095u)<<20;
    // Versioned companion consumes the tail, never interpreted as a second suspect.
    U meta[]={0x56573135,card.phase,card.top,card.layer,card.extra,card.cover,card.eyes,card.seen_seconds,card.model,card.variant,(U)card.actor_model,(U)(card.actor_model>>32),card.groom,card.accessory};
    memcpy(p->intel6+192,meta,sizeof meta);
    if(card.street){
        const char *road=streets[card.street];
        if(strlen(road)>48)road="";
        snprintf(p->intel6+448,64,"0|0|%s%s",card.area?"~":"",road);
    }
}
