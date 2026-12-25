#pragma once
// All comparisons are observations, never UI commands. -1 is unknown.
typedef struct {U part[12]; unsigned char valid,cover,eyes,mask;} Look;
_Static_assert(sizeof(Look)==0x34,"look fields");
typedef struct {Look look; U car[2],vehicle;unsigned char person_ok,car_ok;} Evidence;
typedef struct {int face,clothes,car;U equal;} Match11;
typedef struct {Look current;Evidence report;U model[2],vehicle;int seated;bool got;} Present;
static P checked_row(P base,U id,U col,U minimum){
    P pool,stride;
    if(!PTR(base+0xabbeee8,pool)||!GET(pool+16*col+8,stride)||stride<minimum)return 0;
    return ped_row(base,id,col);
}
static bool current_look(P base,U id,Look *out){
    P desc=base+0xabbfa58,indices,pool,rows,stride;
    unsigned char col;U step;uint16_t idx,again;
    if(!ped_id(id)||!GET(desc+0x14,step)||!step||step>4096||!GET(desc+0x63,col)||
        col==255||col>=step||!PTR(desc+0x20,indices)||!PTR(desc+0x30,pool))return false;
    P index=indices+2ULL*((id&0x1ffff)*step+col);
    if(!GET(index,idx)||idx==65535||!PTR(pool+16*col,rows)||!GET(pool+16*col+8,stride)||
       stride<0xe0+sizeof *out||stride>0x100000)return false;
    Look a,b;P p=rows+stride*idx+0xe0;
    if(!GET(p,a)||a.valid!=1||!GET(index,again)||again!=idx||!GET(p,b)||memcmp(&a,&b,sizeof a))return false;
    *out=a;return true;
}
static void current_vehicle(P base,U id,Present *out){
    out->seated=-1;
    P row=checked_row(base,id,71,0x8a0),car,info,again;U state,check,h,v;
    if(!row||!GET(row+0x10,state))return;
    if(!(state&0x20)){out->seated=0;return;}
    U pair[2];
    if(!PTR(row+0x898,car)||!GET(car+0x9c,h)||(h&0x3e0000)!=0x40000||
       (h&0x1ffff)==0x1ffff||!PTR(car+0x20,info)||!GET(info+0x60,pair)||
       !GET(car+0x9c,v)||v!=h||!GET(row+0x898,again)||again!=car||
       !GET(row+0x10,check)||!(check&0x20)||!(pair[0]|pair[1]))return;
    out->vehicle=h;memcpy(out->model,pair,sizeof pair);out->seated=1;
}
static Evidence evidence_at(const unsigned char *raw,const unsigned char *car){
    Evidence e={0};
    memcpy(&e.look,raw,sizeof e.look);
    memcpy(e.car,car,sizeof e.car);
    memcpy(&e.vehicle,car+0x1c,4);
    e.person_ok=raw[0x5e]==1;e.car_ok=car[0x40]&1;
    return e;
}
static int face_candidate(const Look *a,const Look *b){
    const U *x=a->part,*y=b->part;
    if(a->cover==1&&x[6])return 1;
    if(x[2]&&x[2]==y[2])return 1;
    if(x[0]!=y[0]||x[1]!=y[1])return 0;
    if(y[4]&&x[4]==y[4])return 1;
    if(a->mask==1&&a->eyes)return 0;
    if(a->cover||b->cover)return 0;
    return !(((a->mask|b->mask)&1)&&((a->eyes|b->eyes)&1));
}
// Tenths, with the four accessory comparisons kept separate from the two outfit fields.
static int clothing_score(const U *x,const U *y){
    int points=(x[2]==y[2])+(x[4]==y[4])+(x[6]==y[6])+(x[10]==y[10]);
    if(!x[8]&&!x[9])return points+(!y[8]&&!y[9]?6:0);
    if(!x[8])return points;
    if(x[8]==y[8])points+=5;
    if((x[9]||x[8]==y[8])&&x[9]==y[9])points++;
    return points;
}
// Entity IDs include five type bits. Evidence stores pool slot + generation only.
static U pool_key(U id){return (id&0x1ffffu)|((id>>22)<<17);}
static Match11 compare11(const Present *a,const Evidence *b){
    Match11 m={-1,-1,-1,0};
    if(a->got&&b->person_ok){
        for(int i=0;i<11;i++)if(a->current.part[i]==b->look.part[i])m.equal|=1u<<i;
        m.face=face_candidate(&a->current,&b->look);
        m.clothes=clothing_score(a->current.part,b->look.part);
    }
    if(a->seated==0)m.car=0;
    else if(a->seated==1&&b->car_ok&&(b->car[0]|b->car[1])){
        m.car=memcmp(a->model,b->car,sizeof a->model)?0:1;
        if(m.car&&pool_key(a->vehicle)==b->vehicle)m.car=2;
    }
    return m;
}
