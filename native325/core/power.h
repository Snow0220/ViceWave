#pragma once
// Mirrors the two read-only vehicle predicates in the supported build.
// An active station alone is insufficient. Never dispatch through a game pointer.
typedef struct {int active,mode,vehicle,override_on;const char *reason;} Power;
static P power_row(P base,U id,U column){
    P indices,pool,data,stride;U step;uint16_t index;
    if((id&0x3e0000)!=0x40000||!GET(base+0xabbdfe4,step)||step<=column||step>4096||
       !PTR(base+0xabbdff0,indices)||!GET(indices+2ULL*((id&0x1ffff)*step+column),index)||
       index==65535||!PTR(base+0xabbe000,pool)||!PTR(pool+16*column,data)||
       !GET(pool+16*column+8,stride)||stride<(column==9?0xb0u:0x11u)||stride>0x100000)return 0;
    return data+stride*index;
}
static bool radio_power(P base,const Radio *r,Power *out){
    *out=(Power){0,0,-1,-1,"inactive"};
    unsigned char active,flag;P table,fn,vehicle,again;U id,check,value;
    if(!r->radio||!GET(r->radio+0x3d7,active)||!(active&1))return false;
    out->active=1;out->reason="unknown_type";
    if(!PTR(r->radio,table)||!GET(table+0x68,fn))return false;
    if(fn==base+0x4870){
        out->mode=1;
        if(r->source!=1){out->reason="unconfirmed_listener";return false;}
        out->reason="direct";
        return true;
    }
    if(fn!=base+0x245c9d0)return false;
    out->mode=2;out->reason="vehicle_missing";
    if(!PTR(r->radio+0x3e8,vehicle)||!GET(vehicle+0x9c,id))return false;
    P main=power_row(base,id,9),aux=power_row(base,id,18);
    if(main&&GET(main+0xac,value))out->vehicle=value==1;
    if(aux&&GET(aux+0x10,flag))out->override_on=(flag&4)!=0;
    if(!GET(r->radio+0x3e8,again)||again!=vehicle||!GET(vehicle+0x9c,check)||check!=id||
       !GET(r->radio,again)||again!=table||!GET(r->radio+0x1c0,again)||again!=r->play||
       !GET(r->radio+0x3d7,active)||!(active&1)){out->reason="changed";return false;}
    if(out->vehicle==1||out->override_on==1){out->reason="vehicle_on";return true;}
    out->reason=out->vehicle<0&&out->override_on<0?"unavailable":"vehicle_off";return false;
}
