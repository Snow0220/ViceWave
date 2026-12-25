#pragma once
#include "exposure.h"
// SH11 1.0.2.1. Diagnostic snapshots only, no game calls or HUD output.
typedef struct { U count,pad; P ptr; } LawMap;
typedef struct { unsigned char tag[16];struct {U key,pad;P ptr;} cells[16]; } LawGroup;
_Static_assert(sizeof(LawGroup)==0x110,"law groups");
typedef struct {U owner,key,face,clothes,vehicle,model;} Clue;
typedef struct {
    U player,agency,handle,number,subject,evasion,age,window,records,groups;
    int active,range;float last_point[3];
    U point_mask;float points[3][3];
    const char *incident,*heat;
    Clue clues[16];
    Evidence memory[16];Present current;
    bool stable,sampled;
    U card_requested;
    U owned,bearing,weapon,card_phase,card_mask,street_id,seen_seconds;
    bool weapon_ok;uint64_t actor_model;
} Law;
static bool law_ptr(P p){return p>=65536&&p<0x0000800000000000ULL&&!(p&7);}
static bool agency_slot(P base,U key,U *slot){
    U n;P map;*slot=0;
    if(!key)return true;
    if(!GET(base+0xa9e8ae0,n)||!n||n>65536||(n&(n-1))||!PTR(base+0xa9e8ae8,map))return false;
    for(U i=0;i<n&&i<32;i++){
        struct {U key,pad;P info;} item;
        if(!GET(map+16ULL*((key+i)&(n-1)),item)||!item.key)return false;
        if(item.key==key)return law_ptr(item.info)&&GET(item.info+0x74,*slot)&&*slot<4;
    }
    return false;
}
static void read_incident(P base,P actor,Law *v){
    P law=checked_row(base,v->player,74,0xcc04),pool,data,flags,table,fn;
    U slot,mask,generation,stride,now,seen,again,agency;
    if(!law||!GET(law+0xcc00,v->agency)){v->incident="law_unavailable";return;}
    if(!agency_slot(base,v->agency,&slot)){v->incident="agency_unknown";return;}
    P field=law+0x56f0+slot*0x1e0;
    if(!GET(field,v->handle)){v->incident="handle_error";return;}
    U h=v->handle,i=h&0x1ffff;
    if(h==0x1ffff){v->active=0;v->incident="idle";return;}
    v->incident="pool_unavailable";
    if(i==0x1ffff||!PTR(base+0xa02ceb8,pool)||!PTR(pool+0x28,flags)||
       !GET(flags+4*i,generation)||!GET(pool+0x30,mask))return;
    if(((h^generation)>0x1ffff)||(mask&~generation)){v->incident="expired";return;}
    if(!PTR(pool,data)||!GET(pool+8,stride)||stride<0xb245||stride>0x100000)return;
    P rec=data+(P)i*stride;
    unsigned char state;
    if(!PTR(rec,table)||!GET(table+0x80,fn)||fn!=base+0xe4f3e0){v->incident="unknown_type";return;}
    if(!GET(rec+0xb244,state))return;
    if(state&2){v->active=0;v->incident="retired";return;}
    if(!GET(rec+0x2c2c,v->number)||!GET(rec+0x2a78,v->subject)||!GET(rec+0xb22c,v->evasion)||
       !GET(rec+0xb180,seen)||!GET(base+0xa955174,now)||!GET(base+0x9e4484c,v->window))return;
    // Time and point are candidates. No assumption that recent observation means line of sight.
    v->age=now-seen;
    Coords pos;float last[3];
    if(v->subject==v->player&&GET(actor+0x70,pos)&&GET(rec+0x3020,last)){
        float x=pos.x+32.f*pos.cx-last[0],y=pos.y+32.f*pos.cy-last[1],z=pos.z-last[2];
        float d=sqrtf(x*x+y*y+z*z);
        if(isfinite(d)&&d<=40000&&(last[0]||last[1])){
            memcpy(v->last_point,last,sizeof last);v->range=(int)(d+0.5f);
            v->bearing=((U)floorf(atan2f(-x,-y)*1.27323954f+8.5f))&7;
        }
    }
    // Diagnostic only. Neither the HUD nor the card consumes these candidate points.
    U valid=0;float points[3][3]={{0}};
    if(v->player && v->subject==v->player){
        const U offsets[]={0x2ad0,0x2b10,0x3020};
        for(U k=0;k<3;k++){
            float xyz[3],other[3];
            if(!GET(rec+offsets[k],xyz)||!GET(rec+offsets[k],other)||memcmp(xyz,other,sizeof xyz))continue;
            if(!(xyz[0]||xyz[1])||!isfinite(xyz[0])||!isfinite(xyz[1])||!isfinite(xyz[2]))continue;
            memcpy(points[k],xyz,sizeof xyz);valid|=1u<<k;
        }
    }
    if(!GET(field,again)||again!=h||!GET(law+0xcc00,agency)||agency!=v->agency||
       !GET(flags+4*i,again)||again!=generation||!GET(rec+0xb244,state)||(state&2)){
        v->incident="changed";return;
    }
    v->point_mask=valid;memcpy(v->points,points,sizeof points);
    v->incident="live";v->active=1;
    if(v->subject!=v->player)return;
    unsigned char one[0x148],two[0x148];
    if(!GET(field,one))return;

    if(!GET(field,two)||memcmp(one,two,4)||memcmp(one+0x20,two+0x20,0x60)||
       memcmp(one+0xe0,two+0xe0,0x44)||!GET(law+0xcc00,again)||again!=v->agency)return;
    U key;memcpy(&key,one,4);if(key!=h)return;
    v->current.report=evidence_at(one+0x20,one+0xe0);
    v->stable=true;
}
static U word_mask(const U *p,int count){
    U m=0;for(int i=0;i<count;i++)if(p[i])m|=1u<<i;return m;
}
static bool clue_list(P list,U owner,U key,Law *v,U *budget){
    struct {U pad,count;P ptr;} a,b;
    if(!law_ptr(list)||!GET(list,a)||a.count>8||(a.count&&!law_ptr(a.ptr)))return false;
    for(U i=0;i<a.count;i++){
        P p;U words[54],check[2];
        if(!*budget)return false;
        --*budget;
        if(!PTR(a.ptr+8*i,p)||!GET(p,words))return false;
        if(words[53]!=0x6b1418b5||words[1]!=1)continue;
        if(v->records>=16||!GET(p+0xd0,check)||memcmp(check,words+52,sizeof check))return false;
        const unsigned char *raw=(const unsigned char *)words;
        v->memory[v->records]=evidence_at(raw+0x10,raw+0x70);
        v->clues[v->records++]=(Clue){owner,key,word_mask(words+4,8),word_mask(words+12,3),
            word_mask(words+28,2),words[28]};
    }
    return GET(list,b)&&a.ptr==b.ptr&&a.count==b.count;
}
static bool law_groups(P header,int depth,U owner,Law *v,U *budget){
    LawMap a,b;
    if(!law_ptr(header)||!GET(header,a)||a.count>32||(a.count&&!law_ptr(a.ptr)))return false;
    for(U i=0;i<a.count;i++){
        LawGroup g,check;
        if(!*budget)return false;
        --*budget;
        if(!GET(a.ptr+i*sizeof g,g))return false;
        v->groups++;
        for(int j=0;j<16;j++){
            if(g.tag[j]&128)continue;
            P p=g.cells[j].ptr;U k=g.cells[j].key;
            if(!*budget)return false;
            --*budget;
            if(depth==0){if(!law_groups(p,1,k,v,budget))return false;}
            else if(!clue_list(p,owner,k,v,budget))return false;
        }
        if(!GET(a.ptr+i*sizeof g,check)||memcmp(&g,&check,sizeof g))return false;
    }
    return GET(header,b)&&a.count==b.count&&a.ptr==b.ptr;
}
static void read_clues(P base,Law *v){
    P desc=base+0xabbfa58,indices,pool,rows,stride;
    U step;unsigned char col;uint16_t idx,again;
    v->heat="descriptor";
    if(!GET(desc+0x14,step)||!step||step>4096||!GET(desc+0x6d,col)||col==255||col>=step||
       !PTR(desc+0x20,indices)||!PTR(desc+0x30,pool))return;
    P index=indices+2ULL*((v->player&0x1ffff)*step+col);
    v->heat="no_component";
    if(!GET(index,idx)||idx==65535||!PTR(pool+16*col,rows)||!GET(pool+16*col+8,stride)||
       stride<0x68||stride>0x100000)return;
    U budget=96;
    if(!law_groups(rows+stride*idx+0x58,0,0,v,&budget)||!GET(index,again)||again!=idx){
        v->records=0;v->heat="incomplete";return;
    }
    v->heat="ok";
}
static Law law_snapshot(P base){
    Law v={.active=-1,.range=-1,.incident="no_player",.heat="unknown"};
    U saved=probe.stage;P actor=player_entity(base);probe.stage=saved;
    if(!actor||!GET(actor+0x9c,v.player)||!ped_id(v.player))return v;
    v.current.seated=-1;
    read_incident(base,actor,&v);read_clues(base,&v);
    // Report lifetime and personal history are independent. Do not carry
    // matches across frames or replace police evidence with current gear.
    for(U i=0;i<v.records;i++)
        if(v.clues[i].owner==pool_key(v.player))v.owned++;
    if(v.stable||v.owned){
        v.current.got=current_look(base,v.player,&v.current.current);
        current_vehicle(base,v.player,&v.current);
        // Same entity model field used by current_vehicle. Treat as a candidate until matched.
        P info,again;uint64_t first,second;
        if(v.current.got && PTR(actor+0x20,info) && GET(info+0x60,first) && first &&
           GET(actor+0x20,again) && again==info && GET(info+0x60,second) && first==second)
            v.actor_model=first;
        v.sampled=true;
    }
    // Selected weapon only. This does not establish police recognition.
    if(v.active==1||v.owned){
        P row=checked_row(base,v.player,25,0x98),item,again;
        if(row&&GET(row+0x90,item)&&(!item||(law_ptr(item)&&GET(item+0x28,v.weapon)))&&
           GET(row+0x90,again)&&again==item)v.weapon_ok=true;
    }
    U check;
    if(!GET(actor+0x9c,check)||check!=v.player)
        return (Law){.active=-1,.range=-1,.incident="switched",.heat="unknown"};
    return v;
}
static bool law_write(HANDLE file,const Law *v,ULONGLONG wall,U ms,LONGLONG cost){
    char buf[4096];
    const Present *p=&v->current;
    Match11 live=v->stable?compare11(p,&p->report):(Match11){-1,-1,-1,0};
    int age=v->active==1&&v->age<604800000u?(int)v->age:-1;
    int n=snprintf(buf,sizeof buf,"%llu,%u,%lld,%08x,%s,%d,%08x,%08x,%u,%08x,%u,%u,%u,%d,%s,%u,%u,%d,%d,%d,%d,%d,%08x,%08x,%08x,%08x,%08x,%08x,%08x,%08x,%08x,%08x,%08x,%08x,%d,%d,%d,%x,%d,",
        wall,ms,cost,v->player,v->incident,v->active,v->agency,v->handle,v->number,v->subject,
        v->evasion,v->age,v->window,v->range,v->heat,v->groups,v->records,
        v->stable,p->got,p->report.person_ok,v->sampled?p->seated:-1,p->report.car_ok,
        p->current.part[2],p->current.part[4],p->current.part[6],p->current.part[8],p->current.part[9],
        p->report.look.part[8],p->report.look.part[9],p->vehicle,p->model[0],p->model[1],
        p->report.vehicle,p->report.car[0],live.face,live.clothes,live.car,live.equal,age);
    if(n<0||(size_t)n>=sizeof buf)return false;
    for(U i=0;i<v->records;i++){
        const Clue *c=&v->clues[i];
        Match11 hist={-1,-1,-1,0};
        if(v->sampled&&c->owner==pool_key(v->player))hist=compare11(p,v->memory+i);
        int k=snprintf(buf+n,sizeof buf-n,"%s%08x/%08x/%x/%x/%x/%08x/%d/%d/%d/%x/%u/%u/%08x/%08x/%08x/%08x",i?"|":"",
            c->owner,c->key,c->face,c->clothes,c->vehicle,c->model,hist.face,hist.clothes,hist.car,hist.equal,
            v->memory[i].person_ok,v->memory[i].car_ok,v->memory[i].vehicle,v->memory[i].car[1],
            v->memory[i].look.part[8],v->memory[i].look.part[9]);
        if(k<0||(size_t)k>=sizeof buf-n)return false;
        n+=k;
    }
    int extra=snprintf(buf+n,sizeof buf-n,",%u,%u,%u,%u,%u,%u,%08x,%08x,%08x,%08x,%08x,%u,%u,%08x,%08x,%08x,%d,%08x,%u,%u,%u,%u,%016llx,%08x,%08x,%08x,%08x",
        p->current.cover,p->current.eyes,p->current.mask,
        p->report.look.cover,p->report.look.eyes,p->report.look.mask,
        p->report.look.part[2],p->report.look.part[4],p->report.look.part[6],p->report.car[1],
        pool_key(v->player),v->owned,v->sampled,pool_key(p->vehicle),p->current.part[0],p->current.part[1],v->weapon_ok,v->weapon_ok?v->weapon:0,v->card_phase,v->card_mask,v->street_id,v->seen_seconds,(unsigned long long)v->actor_model,p->current.part[3],p->current.part[5],p->current.part[7],p->current.part[10]);
    if(extra<0||(size_t)extra+3>sizeof buf-n)return false;
    n+=extra;
    extra=snprintf(buf+n,sizeof buf-n,",%u",v->point_mask);
    if(extra<0||(size_t)extra+3>sizeof buf-n)return false;
    n+=extra;
    for(U k=0;k<3;k++){
        const float *q=v->points[k];
        extra=(v->point_mask&(1u<<k))?snprintf(buf+n,sizeof buf-n,",%.9g,%.9g,%.9g",q[0],q[1],q[2]):snprintf(buf+n,sizeof buf-n,",,,");
        if(extra<0||(size_t)extra+3>sizeof buf-n)return false;
        n+=extra;
    }
    extra=snprintf(buf+n,sizeof buf-n,",%u",v->card_requested);
    if(extra<0||(size_t)extra+3>sizeof buf-n)return false;
    n+=extra;
    memcpy(buf+n,"\r\n",3);
    return line(file,buf);
}
#define LAW_HEADER "wall_ms,game_ms,law_us,player,incident,active,agency,handle,case_id,subject,evasion,age_ms,window_ms,range_m,heat,groups,records,stable,current_ok,report_ok,seated,report_car_ok,wear2,wear4,wear6,top,lower,known_top,known_lower,car_id,model,variant,known_id,known_model,face_candidate,outfit_tenths,vehicle_candidate,equal_mask,observed_age,clues,now31,now32,now33,known31,known32,known33,known2,known4,known6,known_variant,owner_key,owned,sampled,vehicle_key,look0,look1,weapon_ok,selected_weapon,card_phase,card_mask,street_id,seen_seconds_plus_one,actor_model,look3,look5,look7,look10,point_mask,incident_x,incident_y,incident_z,script_x,script_y,script_z,reference_x,reference_y,reference_z,card_requested\r\n"
