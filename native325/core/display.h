#pragma once
#include "startup_hint.h"
#include "broadcast.h"


typedef struct {
    Layout layout;
    StartupHint hint;bool player_ready,show_hint;
    wchar_t settings[1024];
    wchar_t dir[1024];
    HANDLE mapping,wake,process,job;
    QtPacket *p;
    Health health;
    DWORD attempts,error,child,last_route,last_track;
    ULONGLONG retry,stable,last_change;
    U prev_ms,prev_id;
    bool enabled,preloaded,song,ambient,police;
    int voices,delay;
    DWORD launch_ms,first_publish,first_ack;
    ULONGLONG last_beat,beat_gap;
    DWORD last_heartbeat;
} Display;
static void display_config(Display *d){
    const wchar_t *settings=d->settings;
    layout_read(&d->layout,settings);
    subtitle_hant=d->layout.subtitle_tw;
    Channel *ch=d->layout.channels+SONG;
    bool global=GetPrivateProfileIntW(L"Subtitles",L"Enabled",1,settings)&&
        GetPrivateProfileIntW(L"Overlay",L"Enabled",1,settings);
    d->song=global&&ch->enabled&&
        (ch->opacity||((d->layout.spectrum.style>=1&&d->layout.spectrum.style<=3)&&d->layout.spectrum.opacity&&d->layout.spectrum.brightness));
    ch=d->layout.channels+DIALOGUE;
    d->ambient=global&&ch->enabled&&ch->opacity&&GetPrivateProfileIntW(L"Subtitles",L"Ambient",1,settings);
    d->voices=GetPrivateProfileIntW(L"Subtitles",L"DualVoices",1,settings)?2:1;
    d->delay=(int)GetPrivateProfileIntW(L"Subtitles",L"DelayMs",0,settings);
    if(d->delay<-5000||d->delay>5000)d->delay=0;
    ch=d->layout.channels+DISPATCHES;
    d->police=global&&ch->enabled&&ch->opacity;
    d->enabled=global;
    calls_config(settings);
}
static void display_init(Display *d,const wchar_t *catalog_path){
    if(wcslen(catalog_path)>950)return;
    wchar_t settings[1024];
    wcscpy(settings,catalog_path);
    wchar_t *sep=wcsrchr(settings,L'\\');if(!sep)return;
    sep[1]=0;wcscpy(d->dir,settings);wcscat(d->dir,L"Overlay68");
    wcscat(settings,L"police.vspd");police_open(settings);wcscpy(settings+1+(sep-settings),L"settings.ini");
    wcscpy(d->settings,settings);
    display_config(d);
}
static bool police_radio_on(const Display *d){
    return d->enabled && d->layout.radio_enabled && d->layout.radio_opacity && card_visible();
}
// The reader needs a live police packet even for radio-only captions.
static bool police_packet_on(const Display *d){
    return (d->police && card_visible()) || (police_radio_on(d) && dispatch.shown);
}
static DWORD police_style(const Layout *l){
    const Channel *c=l->channels+DISPATCHES;
    return ((l->radio_bg+1u)<<8) | (((c->enabled?c->opacity:0)+1u)<<16) |
           (((l->radio_enabled?l->radio_opacity:0)+1u)<<23);
}
#include "editor_bridge.h"
static void display_close(Display *d){
    if(d->p){InterlockedExchange(&d->p->stop,1);UnmapViewOfFile(d->p);}
    if(d->wake){SetEvent(d->wake);CloseHandle(d->wake);}
    if(d->mapping)CloseHandle(d->mapping);
    if(d->job)CloseHandle(d->job);
    if(d->process)CloseHandle(d->process);
    d->job=d->wake=d->mapping=d->process=NULL;d->p=NULL;
    d->last_route=d->child=d->last_track=0;d->health=(Health){0};
}
static bool display_start(Display *d){
    DWORD begin=GetTickCount();
    wchar_t name[128],wake[150],exe[1100],cmd[2400];
    DWORD pid=GetCurrentProcessId();
    swprintf(name,128,L"Local\\ViceWave_%lu_%llu",pid,GetTickCount64());
    swprintf(wake,150,L"%ls_wake",name);
    swprintf(exe,1100,L"%ls\\runtime\\ViceWave.exe",d->dir);
    swprintf(cmd,2400,L"\"%ls\" -I -B \"%ls\\overlay15_4.py\" \"%ls\" %lu --spectrum1",exe,d->dir,name,pid);
    d->mapping=CreateFileMappingW(INVALID_HANDLE_VALUE,NULL,PAGE_READWRITE,0,sizeof(QtPacket),name);
    if(!d->mapping||GetLastError()==ERROR_ALREADY_EXISTS)return false;
    d->p=MapViewOfFile(d->mapping,FILE_MAP_WRITE,0,0,sizeof(QtPacket));
    if(!d->p)return false;
    d->p->pid=pid;
    d->wake=CreateEventW(NULL,FALSE,FALSE,wake);
    if(!d->wake||GetLastError()==ERROR_ALREADY_EXISTS)return false;
    d->job=CreateJobObjectW(NULL,NULL);
    JOBOBJECT_EXTENDED_LIMIT_INFORMATION lim={0};
    lim.BasicLimitInformation.LimitFlags=JOB_OBJECT_LIMIT_KILL_ON_JOB_CLOSE;
    if(!d->job||!SetInformationJobObject(d->job,JobObjectExtendedLimitInformation,&lim,sizeof lim))return false;
    PROCESS_INFORMATION pi={0};STARTUPINFOW si={.cb=sizeof si};
    if(!CreateProcessW(exe,cmd,NULL,NULL,FALSE,CREATE_SUSPENDED|CREATE_NO_WINDOW,NULL,d->dir,&si,&pi))return false;
    d->process=pi.hProcess;d->child=pi.dwProcessId;
    if(!AssignProcessToJobObject(d->job,d->process)||ResumeThread(pi.hThread)==(DWORD)-1){
        DWORD e=GetLastError();TerminateProcess(pi.hProcess,1);CloseHandle(pi.hThread);SetLastError(e);return false;
    }
    CloseHandle(pi.hThread);d->error=0;d->stable=GetTickCount64();
    d->launch_ms=GetTickCount()-begin;
    d->first_publish=d->first_ack=d->last_heartbeat=0;
    d->last_beat=d->stable;d->beat_gap=0;
    return true;
}
static void display_retry(Display *d,DWORD error){
    display_close(d);d->error=error;d->attempts++;d->retry=GetTickCount64()+2000ULL*d->attempts;
}
static void fill_song(Display *d,Library *lib,U id,U ms){
    QtPacket *p=d->p;const Channel *c=&d->layout.channels[SONG];
    DWORD values[]={c->horizontal,c->vertical,c->size,c->language,c->opacity,c->color};
    memcpy(p->channels[1],values,sizeof values);
    p->x=50;p->y=82;p->size=27;p->color=0xffffff;p->opacity=100;
    p->bindings[3]=(d->layout.subtitle_tw<<1)|(d->layout.interface_tw<<2);
    p->spectrum=d->layout.spectrum;
    if(d->last_track!=id){
        d->last_track=id;memset(p->keys,0,sizeof p->keys);p->keys[0]=id;
        U addr=catalog_track(&lib->catalog,id);
        if(addr!=UINT32_MAX)for(U i=0,k=1;i<lib->catalog.track_count&&k<9;i++){
            const Entry *e=&lib->catalog.tracks[i];
            if(e->address==addr&&e->key!=id)p->keys[k++]=e->key;
        }
    }
    Recording *rec=&lib->recording;
    Frame frame={0};
    if(lib->track==id&&rec->kind==MUSIC&&rec->count)
        playback_segment(&frame,rec,ms,BILINGUAL);
    memset(p->present,0,sizeof p->present);
    for(int i=1;i<=3;i++){
        const Caption *line=&frame.lines[PREVIOUS+i-1];
        if(line->alpha<=0)continue;
        p->present[i]=1;
        memcpy(p->media[2*i],line->zh,MAX_TEXT);memcpy(p->media[2*i+1],line->original,MAX_TEXT);
    }
    p->cue_lo=(DWORD)frame.lyrics_budget.cue_id;p->cue_hi=(DWORD)(frame.lyrics_budget.cue_id>>32);
    p->remaining=frame.lyrics_budget.remaining_ms>0?(DWORD)frame.lyrics_budget.remaining_ms:0;
    memcpy(p->timing,frame.song_time,sizeof p->timing);
    if(!p->present[2]){
        p->present[2]=2;p->timing[0]=UINT32_MAX;p->timing[3]=ms;
        p->timing[5]=lib->track==id&&rec->count?rec->address:UINT32_MAX;
    }
}
static void publish(Display *d,HWND target,Library *lib,U id,U ms){
    QtPacket *p=d->p;DWORD route=!target?0:edit.view.open?2:(id||bc.visible||probe.visible||police_packet_on(d)||d->show_hint)?1:0;
    bool changed=d->last_route!=route;
    if(changed)InterlockedExchange(&p->ack,0);
    InterlockedIncrement(&p->seq);
    p->hwnd_lo=(DWORD)(uintptr_t)target;p->hwnd_hi=(DWORD)((uintptr_t)target>>32);
    p->stamp=GetTickCount();p->route=route;
    p->hint=route==1&&d->show_hint;
    p->bindings[0]=d->layout.binds[0];p->bindings[1]=d->layout.binds[1];p->bindings[2]=0;
    p->bindings[3]=(d->layout.subtitle_tw<<1)|(d->layout.interface_tw<<2);
    p->ms=p->preview=0;
    if(route==1&&id)fill_song(d,lib,id,ms);
    else {memset(p->present,0,sizeof p->present);d->last_track=0;memset(p->keys,0,sizeof p->keys);}
    bc_packet(p,&d->layout,route==1);
    fill_card(p,&d->layout,route==1&&police_packet_on(d));
    calls_packet(p,route==1&&police_radio_on(d));
    speech_packet(p,&d->layout,route==1);
    p->bindings[3]|=police_style(&d->layout);
    if(route==2)editor_packet(p,target);
    InterlockedIncrement(&p->seq);
    if(changed&&d->wake)SetEvent(d->wake);
    d->last_route=route;
}
// Give the existing Qt helper an idle foreground target for hidden placement.
// Preload only once. A failed preload is retried only upon actual demand.
static bool warm_eligible(const Display *d,bool focus,bool catalog,Clock c){
    return d->enabled&&focus&&catalog&&!d->p&&!d->attempts&&!d->preloaded&&
        c.ms>=8000&&c.frames>=120;
}
static void display_step(Display *d,Library *lib,U id,int ms,bool other,Clock c,P base,U station){
    probe=(Probe){0};
    if(!d->enabled){calls_begin(false);bc_poll(0,NULL,0,0,0);return;}
    if(other){calls_begin(false);bc_poll(0,NULL,0,0,0);edit.view.open=false;speech_finish(c.ms,0);if(d->p)display_close(d);return;}
    ULONGLONG now=GetTickCount64();
    if(d->process&&WaitForSingleObject(d->process,0)!=WAIT_TIMEOUT)display_retry(d,ERROR_PROCESS_ABORTED);
    HWND w=GetForegroundWindow();DWORD owner=0;
    if(w)GetWindowThreadProcessId(w,&owner);
    bool focus=w&&owner==GetCurrentProcessId()&&!IsIconic(w);
    Channel *cast=d->layout.channels+BROADCAST;
    calls_begin(focus&&!edit.view.open&&police_radio_on(d));
    bc_poll(base,lib?&lib->catalog:NULL,focus&&cast->enabled&&cast->opacity&&!edit.view.open?station:0,now,d->delay);
    calls_finish(now);
    if(d->ambient&&focus&&lib&&lib->catalog.view)
        nearby(base,&lib->catalog,c.ms,d->layout.dialogue_meters,d->voices);
    speech_finish(c.ms,d->delay);
    bool ready=d->song&&focus&&lib&&lib->catalog.view&&ms>=0&&id;
    if(!ready||id!=d->prev_id){d->last_change=0;d->prev_id=ready?id:0;}
    else if((U)ms>d->prev_ms)d->last_change=now;
    d->prev_ms=ms>=0?(U)ms:0;
    bool song=ready&&d->last_change&&now-d->last_change<650;
    if(!focus)edit.view.open=false;
    d->show_hint=hint_step(&d->hint,(DWORD)now,focus&&d->player_ready&&c.ms>=8000&&c.frames>=120,
        d->p&&d->p->ack==1&&d->p->hint&&(DWORD)now-(DWORD)d->p->heartbeat<250,edit.view.open);
    bool show=(focus&&edit.view.open)||d->show_hint||song||bc.visible||probe.visible||(focus&&police_packet_on(d));
    bool preload=!show&&warm_eligible(d,focus,lib&&lib->catalog.view,c);
    if(!d->p&&(show||preload)&&d->attempts<=2&&now>=d->retry){
        d->preloaded=preload;
        if(!display_start(d)){display_retry(d,GetLastError());return;}
    }
    if(!d->p)return;
    // No artificial wait for first music. No demo frame during warmup.
    if(show&&!d->first_publish)d->first_publish=GetTickCount();
    publish(d,focus?w:NULL,lib,song?id:0,song?(U)ms:0);
    DWORD tick=GetTickCount();
    DWORD beat=(DWORD)d->p->heartbeat;
    bool healthy=d->last_route&&d->p->ack==(LONG)d->last_route&&tick-beat<500;
    if(healthy&&show&&!d->first_ack)d->first_ack=tick;
    if(beat!=d->last_heartbeat){
        if(show&&d->last_heartbeat&&now>=d->last_beat&&now-d->last_beat>d->beat_gap)
            d->beat_gap=now-d->last_beat;
        d->last_beat=GetTickCount64();d->last_heartbeat=beat;
    }
    if(!show)d->last_beat=GetTickCount64();
    if(healthy&&now-d->stable>30000)d->attempts=0;
    if(now-d->stable>3000&&stalled(&d->health,tick,d->last_route,healthy))
        display_retry(d,WAIT_TIMEOUT);
}
