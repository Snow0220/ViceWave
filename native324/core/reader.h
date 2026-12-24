#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <stdint.h>
#include <stdbool.h>
#include <stdio.h>
#include <wchar.h>
#include <string.h>
typedef uintptr_t P;
typedef uint32_t U;
typedef struct {U ms,frames;} Clock;
typedef struct {U station,track;int source,tuning,track_valid;const char *detail;U align,items,kind,state,track_align;P play,radio;} Radio;
static bool read_at(P a,void *dst,size_t n){
    SIZE_T bytes=0;
    return a>=65536&&a<0x0000800000000000ULL-n&&
        ReadProcessMemory(GetCurrentProcess(),(void*)a,dst,n,&bytes)&&bytes==n;
}
#define GET(addr,x) read_at((addr),&(x),sizeof(x))
#define PTR(addr,x) (GET(addr,x)&&(x)>=65536&&(x)<0x0000800000000000ULL&&!((x)&7))
static bool matches(P base){
    IMAGE_DOS_HEADER d;IMAGE_NT_HEADERS64 h;
    if(!GET(base,d)||d.e_magic!=IMAGE_DOS_SIGNATURE||d.e_lfanew<64||d.e_lfanew>4096||
        !GET(base+d.e_lfanew,h)||h.Signature!=IMAGE_NT_SIGNATURE||
        h.FileHeader.Machine!=IMAGE_FILE_MACHINE_AMD64||h.OptionalHeader.Magic!=IMAGE_NT_OPTIONAL_HDR64_MAGIC||
        h.FileHeader.TimeDateStamp!=0x6af783d4||h.OptionalHeader.SizeOfImage!=0xb06d000)return false;
    unsigned char timer[7],frame[7];
    return GET(base+0x5f2ef0,timer)&&GET(base+0x3eb1ef0,frame)&&
        !memcmp(timer,"\x8b\x05\x4a\xc0\x5c\x0a\xc3",7)&&!memcmp(frame,"\x8b\x05\x4e\xd0\xd0\x06\xc3",7);
}
static P active_radio(P base,P mgr){
    P user,actor,key=0,map;U n;
    if(!PTR(base+0xab56e38,user)||!GET(user+0x20,actor)||
       (actor&&!GET(actor+0x60,key))||!GET(mgr+0xfa0,n)||!n||n>4096||
       (n&(n-1))||!PTR(mgr+0xfa8,map))return 0;
    typedef struct {unsigned char tag[16];struct {P key,value;} item[16];} Bucket;
    for(U i=0;i<n&&i<8;i++){
        Bucket b;bool empty=false;
        if(!GET(map+(((key>>7)+i)&(n-1))*sizeof b,b))return 0;
        for(int j=0;j<16;j++){
            if(b.tag[j]==128)empty=true;
            if(b.tag[j]==(key&127)&&b.item[j].key==key){
                P radio=b.item[j].value;unsigned char active;
                return radio&&GET(radio+0x3d7,active)&&active?radio:0;
            }
        }
        if(empty)break;
    }
    return 0;
}
/* Local listener only. Unknown object layouts are never dispatched. */
static P group_component(P base,P group,U hash){
    P rows,types,flags,slots;U mask,gen,size;unsigned short idx,num;unsigned char state;
    if(!GET(group+0x46,state)||!(state&8)||!GET(group+0x20,num)||!num||num>512||
       !PTR(group+0x18,rows))return 0;
    U lo=0,hi=num;
    while(lo<hi){
        U mid=(lo+hi)/2,k;
        if(!GET(rows+8*mid,k))return 0;
        if(k<hash)lo=mid+1;else hi=mid;
    }
    U k;P component;
    if(lo==num||!GET(rows+8*lo,k)||k!=hash||!GET(rows+8*lo+4,idx)||
       !PTR(base+0x758fc30,types)||!PTR(types+0x28,flags)||!GET(types+0x30,mask)||
       !GET(flags+4*idx,gen)||(mask&~gen)||!GET(types+8,size)||size<8||size>65536||
       !PTR(types,slots)||!PTR(slots+(P)size*idx,component))return 0;
    return component;
}
static P listener_radio(P base,P mgr){
    P listener,indices,pool,entries,stride,owner,table,fn;
    U id,step;unsigned short idx;
    if(!PTR(mgr+0xf90,listener)||!GET(listener+0x9c,id)||(id&0x3e0000)!=0x40000||
       !GET(base+0xabbdfe4,step)||!step||step>4096||!PTR(base+0xabbdff0,indices)||
       !GET(indices+2ULL*((id&0x1ffff)*step+9),idx)||idx==65535||
       !PTR(base+0xabbe000,pool)||!PTR(pool+0x90,entries)||!GET(pool+0x98,stride)||
       stride<48||stride>0x100000||!PTR(entries+stride*idx+0x28,owner)||!PTR(owner,table)||
       !GET(table+0x160,fn)||fn!=base+0x4e6da50)return 0;
    P result=group_component(base,owner+0x1b0,0x6e24e5b7);
    return result?result+0x70:0;
}
// IDs live in resource records. Only the 32-bit value at +8 is consumed.
static bool record(P addr,P *ptr,U *id){
    return GET(addr,*ptr)&&*ptr>=65536&&*ptr<0x0000800000000000ULL&&
           !(*ptr&3)&&GET(*ptr+8,*id)&&*id&&*id!=UINT32_MAX;
}
// A station owns multiple playback entries. Walk newest first, only music.
// Never reuse an older track if a selected entry is incomplete.
static const char *music(P play,Radio *r){
    U n;P list;
    if(!GET(play+0x14,n))return "count_read";
    r->items=n;
    if(!n)return "empty";
    if(n>64||!PTR(play+0x18,list))return "list_invalid";
    P entries[64];
    if(!read_at(list,entries,sizeof(P)*n))return "list_read";
    for(U i=n;i>0;i--){
        P item=entries[i-1];U kind,state,id,check;P song,again;
        unsigned char enabled;
        if(item<65536||item>=0x0000800000000000ULL||(item&7)||!GET(item+0x90,kind))return "entry_read";
        r->kind=kind;
        if(kind!=1)continue;
        if(!GET(item+0x54,state))return "state_read";
        r->state=state;
        if(state!=5){
            if(state<2||state>4)continue;
            if(!GET(item+0x62,enabled))return "flag_read";
            if(enabled!=1&&state!=4)continue;
            // State 4 can depend on mixer state. Tag the candidate separately.
        }
        if(!record(item+0x2f8,&song,&id))return "song_record";
        if(!GET(item+0x2f8,again)||again!=song||!GET(song+8,check)||check!=id||
           !GET(item+0x54,check)||check!=state||!GET(item+0x90,check)||check!=1||
           !GET(play+0x14,check)||check!=n||!GET(play+0x18,again)||again!=list||
           !GET(list+8*(i-1),again)||again!=item)return "entry_changed";
        r->track=id;r->track_valid=1;r->track_align=(song&4)!=0;
        return state==4?"mixer_candidate":"candidate";
    }
    return "no_music";
}
static bool radio_read(P base,Radio *out){
    *out=(Radio){.tuning=-1,.detail="manager"};
    P mgr,radio,play,station,again;
    if(!PTR(base+0xab5cdf8,mgr))return false;
    radio=active_radio(base,mgr);int source=1;
    if(!radio){radio=listener_radio(base,mgr);source=2;}
    if(!radio){out->detail="listener";return false;}
    out->source=source;
    U mode,id;
    if(!GET(radio+0x38c,mode)||!PTR(radio+0x1c0,play)){out->detail="station_object";return false;}
    if(!record(play+0x360,&station,&id)){out->detail="station_record";return false;}
    Radio r={.source=source,.station=id,.tuning=mode==3,.align=(station&4)!=0};
    r.detail=r.tuning?"retune":music(play,&r);
    U endMode,check;
    if(!GET(play+0x360,again)||again!=station||!GET(station+8,check)||check!=id||
       !GET(radio+0x1c0,again)||again!=play||!GET(radio+0x38c,endMode)||
       endMode!=mode||!GET(base+0xab5cdf8,again)||again!=mgr){out->detail="station_changed";return false;}
    r.play=play;r.radio=radio;*out=r;return true;
}
