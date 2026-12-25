#include "reader.h"
#include "power.h"
#include "selection.h"
#include "lyrics.h"
#include "mix.h"
#include "packet.h"
#include "speech.h"
static P locate(void){
    MEMORY_BASIC_INFORMATION m;P next=0,previous=0,found=0;
    while(VirtualQuery((void*)next,&m,sizeof m)==sizeof m){
        P a=(P)m.AllocationBase,end=(P)m.BaseAddress+m.RegionSize;
        if(end<=next)break;
        next=end;
        if(!a||a==previous||m.State!=MEM_COMMIT||m.Protect&(PAGE_GUARD|PAGE_NOACCESS))continue;
        previous=a;
        MEMORY_BASIC_INFORMATION tail;
        if(VirtualQuery((void*)(a+0xb06cfff),&tail,sizeof tail)!=sizeof tail||
           (P)tail.AllocationBase!=a||!matches(a))continue;
        if(found&&found!=a)return 0;
        found=a;
    }
    return found;
}
static HANDLE logfile(const wchar_t *prefix,ULONGLONG session){
    wchar_t dir[MAX_PATH],path[MAX_PATH];
    DWORD n=GetEnvironmentVariableW(L"LOCALAPPDATA",dir,MAX_PATH);
    if(n<3||n>MAX_PATH-90||dir[1]!=L':'||dir[2]!=L'\\')return INVALID_HANDLE_VALUE;
    wcscat(dir,L"\\VWCoreProbe");
    if(!CreateDirectoryW(dir,NULL)&&GetLastError()!=ERROR_ALREADY_EXISTS)return INVALID_HANDLE_VALUE;
    if(GetFileAttributesW(dir)&FILE_ATTRIBUTE_REPARSE_POINT)return INVALID_HANDLE_VALUE;
    if(swprintf(path,MAX_PATH,L"%ls\\%ls-%lu-%llu.csv",dir,prefix,GetCurrentProcessId(),session)<0)return INVALID_HANDLE_VALUE;
    return CreateFileW(path,GENERIC_WRITE,FILE_SHARE_READ,NULL,CREATE_NEW,FILE_ATTRIBUTE_NORMAL,NULL);
}
static bool line(HANDLE file,const char *s){
    DWORD n=(DWORD)strlen(s),w=0;
    return WriteFile(file,s,n,&w,NULL)&&w==n;
}
#include "law.h"
#include "card.h"
#include "display.h"
static Display display;
// The plugin and data share an installation root even when the host runs from bin/.
static bool runtime_catalog(wchar_t path[MAX_PATH],const wchar_t *module){
    if(!module||wcslen(module)>=MAX_PATH)return false;
    wcscpy(path,module);
    wchar_t *leaf=wcsrchr(path,L'\\');
    if(!leaf||_wcsicmp(leaf+1,L"ViceWave.dll"))return false;
    *leaf=0;
    wchar_t *folder=wcsrchr(path,L'\\');
    if(!folder||(_wcsicmp(folder+1,L"mod")&&_wcsicmp(folder+1,L"mods"))||folder-path>=MAX_PATH-36)return false;
    wcscpy(folder,L"\\plugins\\ViceWave\\catalog.vsc");
    return true;
}
#ifndef VW_TEST
static wchar_t module_path[MAX_PATH];
#endif
static bool open_library(Library *lib){
#ifdef VW_TEST
    extern const wchar_t *test_catalog;
    return catalog_open(&lib->catalog,test_catalog);
#else
    wchar_t path[MAX_PATH];
    if(!runtime_catalog(path,module_path))return false;
    display_init(&display,path);
    return catalog_open(&lib->catalog,path);
#endif
}
static DWORD WINAPI collect(void *arg){
    (void)arg;
    SetThreadPriority(GetCurrentThread(),THREAD_PRIORITY_BELOW_NORMAL);
    ULONGLONG session=GetTickCount64();
    HANDLE file=logfile(L"native15_4",session);if(file==INVALID_HANDLE_VALUE)return 1;
    HANDLE law=INVALID_HANDLE_VALUE;
    Library *lib=NULL;
    if(!line(file,"wall_ms,status,game_ms,frame,source,station,retune,track_candidate,sample_us,vise_loaded,vicehook_loaded,detail,station_align4,items,kind,state,track_align4,selected_track,selection,track_ms,clock_source,lyric_status,cue_index,cue_start,cue_end,child,route,ack,attempts,display_error,radio_active,preloaded,launch_ms,first_publish,first_ack,heartbeat_age,max_beat_gap,receiver_active,power_mode,vehicle_power,override_on,power_reason,npc_stage,npc_total,npc_valid,npc_nearby,npc_owner,npc_component,npc_objects,npc_playing,npc_keys,npc_hits,npc_visible,card_on,bc_status,bc_mixed,bc_hits,bc_confirmed,bc_stream,bc_ms,bc_decodes,bc_visible_samples,bc_sent,mix_marker,display_track,display_ms,dispatch_hits,dispatch_visible\r\n"))goto done;
    P base=0;
    for(int i=0;i<30&&!base;i++){
        Sleep(i<5?1000:4000);
        base=locate();
    }
    if(!base){line(file,"0,no_unique_image,,,,,,,,,,,,,,,,,,,,,,,,,,,,,,,,,,,,,,,,,,,,,,,,,,,,\r\n");goto done;}
    LARGE_INTEGER hz;QueryPerformanceFrequency(&hz);
    lib=HeapAlloc(GetProcessHeap(),HEAP_ZERO_MEMORY,sizeof *lib);
    if(lib)open_library(lib);
    law=logfile(L"law15_4",session);
    if(law!=INVALID_HANDLE_VALUE&&!line(law,LAW_HEADER)){CloseHandle(law);law=INVALID_HANDLE_VALUE;}
    ULONGLONG next_law=0;U samples=0;
    TrackState history={0};
    ULONGLONG log_at=0;unsigned logged=0;
    for(unsigned i=0;;i++){
        LARGE_INTEGER start,end;QueryPerformanceCounter(&start);
        Clock c;Radio r;
        if(!(i%20)&&!matches(base)){line(file,"0,image_changed,,,,,,,,,,,,,,,,,,,,,,,,,,,,,,,,,,,,,,,,,,,,,,,,,,,,\r\n");break;}
        if(!GET(base+0xabbef40,c)){line(file,"0,clock_unavailable,,,,,,,,,,,,,,,,,,,,,,,,,,,,,,,,,,,,,,,,,,,,,,,,,,,,\r\n");break;}
        bool ok=radio_read(base,&r);
        Power power;
        bool powered=radio_power(base,&r,&power);
        uint64_t now=GetTickCount64();
        Selection selected=select_track(&history,now,r.station,r.track,ok&&powered&&r.track_valid&&!r.tuning,r.state==4);
        Position pos=position_read(base,&r,selected.track);
        MixResult segment=mix_song(r.station,selected.track,pos.ms);
        Match match=lyric(lib,segment.key,segment.ms);
        bool vise=GetModuleHandleW(L"vise_core.dll")!=NULL;
        bool vicehook=GetModuleHandleW(L"ViceHook.dll")!=NULL;
        bool duplicate=GetModuleHandleW(L"ViceWave.asi")||GetModuleHandleW(L"ViceSubNative.asi");
        if(duplicate){card=(Card){0};next_law=0;}
        else if(now>=next_law){
            next_law=now+150;
            HWND w=GetForegroundWindow();DWORD owner=0;
            if(w)GetWindowThreadProcessId(w,&owner);
            bool front=w&&owner==GetCurrentProcessId()&&!IsIconic(w);
            LARGE_INTEGER a,b;QueryPerformanceCounter(&a);
            Law snap=front?law_snapshot(base):(Law){.active=-1,.range=-1,.incident="background",.heat="unknown"};
            display.player_ready=front&&snap.player!=0;
            update_card(&snap,now);
            snap.card_requested=front&&display.police&&card_visible();
            snap.card_phase=card.phase;snap.card_mask=card.mask;snap.street_id=card.street;snap.seen_seconds=card.seen_seconds;
            QueryPerformanceCounter(&b);
            if(law!=INVALID_HANDLE_VALUE&&samples++<43200&&!law_write(law,&snap,now,c.ms,(b.QuadPart-a.QuadPart)*1000000LL/hz.QuadPart)){
                CloseHandle(law);law=INVALID_HANDLE_VALUE;
            }
        }
        display_step(&display,lib,powered?segment.key:0,segment.ms,duplicate,c,base,ok&&powered&&!r.tuning?r.station:0);
        QueryPerformanceCounter(&end);
        DWORD delay=display.enabled&&((powered&&(selected.track||bc.station))||dispatch.enabled)&&!duplicate?64:(display.ambient&&probe.stage>=6?90:250);
        if(now<log_at||logged>=43200){wait_controls(&display,delay,duplicate);continue;}
        log_at=now+240;logged++;
        char buf[768];
        int len=snprintf(buf,sizeof buf,"%llu,%s,%u,%u,%d,%u,%d,%u,%lld,%d,%d,%s,%u,%u,%u,%u,%u,%u,%s,%d,%s,%s,%d,%u,%u,%lu,%lu,%ld,%lu,%lu,%d,%d,%lu,%lu,%lu,%lu,%llu,%d,%d,%d,%d,%s,%u,%u,%u,%u,%u,%u,%u,%u,%u,%u,%u,%d,%s,%u,%u,%u,%u,%u,%u,%u,%d,%u,%u,%d,%u,%u\r\n",
            now,ok?"station":"clock",c.ms,c.frames,r.source,r.station,r.tuning,r.track,
            (end.QuadPart-start.QuadPart)*1000000LL/hz.QuadPart,
            vise,vicehook,r.detail,r.align,r.items,r.kind,r.state,r.track_align,selected.track,selected.reason,
            pos.ms,pos.source,match.status,match.index,match.start,match.end,display.child,display.last_route,display.p?display.p->ack:0L,display.attempts,display.error,powered,
            display.preloaded,display.launch_ms,display.first_publish,display.first_ack,
            display.last_heartbeat?GetTickCount()-display.last_heartbeat:0UL,display.beat_gap,power.active,power.mode,power.vehicle,power.override_on,power.reason,
            probe.stage,probe.total,probe.valid,probe.nearby,probe.owner,probe.component,probe.objects,probe.playing,probe.keys,probe.hits,probe.visible,display.p&&display.p->police[5]!=0,
            bc.why?bc.why:"off",bc.mixed,bc.hits,bc.confirmed,bc.stream,bc.pos,bc.count,bc.draws,
            display.p&&display.last_route==1&&display.p->present[0],segment.marker,segment.key,segment.ms,dispatch.hits,dispatch.shown);
        if(len<=0||(size_t)len>=sizeof buf||!line(file,buf))logged=43200;
        wait_controls(&display,delay,duplicate);
    }
done:if(law!=INVALID_HANDLE_VALUE)CloseHandle(law);
    display_close(&display);police_close();if(lib){catalog_close(&lib->catalog);HeapFree(GetProcessHeap(),0,lib);}
    CloseHandle(file);return 0;
}
#ifndef VW_TEST
BOOL WINAPI DllMain(HINSTANCE dll,DWORD reason,LPVOID unused){
    (void)unused;
    if(reason==DLL_PROCESS_ATTACH){
        wchar_t host[MAX_PATH];DWORD n=GetModuleFileNameW(NULL,host,MAX_PATH);
        if(!n||n>=MAX_PATH)return TRUE;
        wchar_t *name=wcsrchr(host,L'\\');
        if(!name||!_wcsicmp(name+1,L"game_scarlett_master.exe"))return TRUE;
        DWORD length=GetModuleFileNameW(dll,module_path,MAX_PATH);
        wchar_t check[MAX_PATH];
        if(!length||length>=MAX_PATH||!runtime_catalog(check,module_path))return TRUE;
        DisableThreadLibraryCalls(dll);
        // Native mods remain loaded for the full launcher process lifetime.
        HANDLE worker=CreateThread(NULL,0,collect,NULL,0,NULL);
        if(worker)CloseHandle(worker);
    }
    return TRUE;
}
#endif

