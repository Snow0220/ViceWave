#pragma once
/* Tick thread only. Header: sequence, shutdown, child heartbeat, active route.
   Body is little-endian uint32 fields followed by 12 bounded UTF-8 strings. */
typedef struct {
    volatile LONG seq,stop,heartbeat,ack;
    DWORD pid, hwnd_lo, hwnd_hi, stamp, route, ms, x,y,size,language,color,opacity,speakers;
    DWORD alpha[2], speaker[2];
    char text[4][MAX_TEXT];
    float box[4];
    DWORD kind[2],partner[2],podcast,channels[2][6],keys[9],cue_lo,cue_hi,remaining,present[4],preview;
    char media[8][MAX_TEXT];
    DWORD timing[6], police[6];
    struct {DWORD lo,hi,kind,role; char zh[MAX_TEXT], en[MAX_TEXT], intel[INTEL_TEXT];} calls[3];
    DWORD radio_x,radio_y,hint,voice_size;
    DWORD panel[12];
    float panel_rect[6]; DWORD bindings[4], card_bg, card_ink, voice_ink;
} QtPacket;
_Static_assert(offsetof(QtPacket,text)==84 && offsetof(QtPacket,media)==8428 && offsetof(QtPacket,calls)==24860 && offsetof(QtPacket,panel)==38172 && offsetof(QtPacket,bindings)==38244 && offsetof(QtPacket,card_bg)==38260 && offsetof(QtPacket,card_ink)==38264 && offsetof(QtPacket,voice_ink)==38268 && sizeof(QtPacket)==38272 && MAX_TEXT==2048,"Qt protocol");
#include "startup_hint.h"
static StartupHint qt_hint;
static bool qt_guide=true;
static QtPacket *qt_packet;
static HANDLE qt_map,qt_process;
static bool qt_started,qt_enabled,qt_hide;
static DWORD qt_last_route;
static void qt_close(void)
{
    if (qt_packet) {
        InterlockedExchange(&qt_packet->stop,1);
        UnmapViewOfFile(qt_packet);
    }
    if (qt_map) CloseHandle(qt_map);
    if (qt_process) CloseHandle(qt_process);
    qt_packet=NULL; qt_process=qt_map=NULL;
    qt_started=qt_enabled=qt_hide=false;
    qt_last_route=0;
}
static bool qt_start(void)
{
    wchar_t dir[1100],exe[1200],cmd[1600],name[128];
    swprintf(dir,1100,L"%ls\\plugins\\ViceWave\\Overlay68",root);
    swprintf(exe,1200,L"%ls\\runtime\\ViceWave.exe",dir);
    if (GetFileAttributesW(exe)==INVALID_FILE_ATTRIBUTES) return false;
    swprintf(name,128,L"Local\\ViceWave_%lu_%llu",GetCurrentProcessId(),(unsigned long long)GetTickCount64());
    qt_map=CreateFileMappingW(INVALID_HANDLE_VALUE,NULL,PAGE_READWRITE,0,sizeof(QtPacket),name);
    if (!qt_map || GetLastError()==ERROR_ALREADY_EXISTS) return false;
    qt_packet=MapViewOfFile(qt_map,FILE_MAP_WRITE,0,0,sizeof(QtPacket));
    if (!qt_packet) return false;
    qt_packet->pid=GetCurrentProcessId();
    swprintf(cmd,1600,L"\"%ls\" -I -B \"%ls\\overlay.py\" \"%ls\" %lu",exe,dir,name,GetCurrentProcessId());
    STARTUPINFOW si={.cb=sizeof si};
    PROCESS_INFORMATION pi={0};
    if (!CreateProcessW(exe,cmd,NULL,NULL,FALSE,0,NULL,dir,&si,&pi)) return false;
    CloseHandle(pi.hThread);
    qt_process=pi.hProcess;
    log_message("[ViceWave] Qt preview PID=%lu",pi.dwProcessId);
    return true;
}
static void qt_publish(Scene *s, HWND hwnd)
{
    if (!qt_started && qt_enabled) {
        qt_started=true;
        if (!qt_start()) {
            log_message("[ViceWave] Qt unavailable; native HUD (error %lu)",GetLastError());
            qt_close(); qt_started=true;
        }
    }
    if (qt_hide && !s->edit.open) {
        memset(&s->frame,0,sizeof s->frame);
        s->preview=0;
        s->hide_hud=true;
    }
    QtPacket *p=qt_packet;
    if (!p || !qt_process || WaitForSingleObject(qt_process,0)!=WAIT_TIMEOUT) return;
    const Channel *c=&s->layout.channels[DIALOGUE];
    const Channel *bc=&s->layout.channels[BROADCAST], *sc=&s->layout.channels[SONG];
    Caption *a=s->frame.lines;
    bool talk=c->enabled && c->opacity && (a[PRIMARY].alpha>0 || a[SECONDARY].alpha>0);
    bool cast=bc->enabled && bc->opacity && a[PROGRAM].alpha>0;
    bool music=sc->enabled && sc->opacity && a[ACTIVE].alpha>0;
    DWORD route=0, now=GetTickCount();
    static DWORD last_live,enter,last_call,probe_time;
    static bool player_ready;
    bool eligible=!qt_hint.done && visible && qt_enabled && hwnd && !qt_hide && !s->preview && !s->edit.open;
    if (!eligible) player_ready=false;
    else if (now-probe_time>=200) {
        int32_t menu=0;
        probe_time=now;
        player_ready=world_player_ready(&host) &&
            (!host.is_menu_open || host.is_menu_open(host.ctx,&menu)!=VISE_OK || !menu);
    }
    bool hint=hint_step(&qt_hint,now,eligible && player_ready,
        p->ack==1 && now-(DWORD)p->heartbeat<250,s->edit.open);
    static bool retained;
    const Channel *dc=&s->layout.channels[DISPATCHES];
    bool police=!s->preview && visible && dc->enabled && dc->opacity && !s->edit.open && qt_enabled && !qt_hide;
    if (!police || now-last_call>31500) retained=false;
    for (unsigned i=0;police && i<3;i++)
        if (a[DISPATCH+i].alpha>0) {retained=true;last_call=now;}
    if (qt_enabled && hwnd && !qt_hide && !s->edit.open) {
        if (s->preview==3) route=3;
        else if (talk || cast || music || retained || hint) {route=1;last_live=now;}
        else if (qt_last_route==1 && now-last_live<350) route=1;
    }
    if (s->edit.open && qt_enabled && hwnd) route=2;
    if (route!=qt_last_route) enter=now;
    if (route!=qt_last_route) InterlockedExchange(&p->ack,0);
    qt_last_route=route;
    InterlockedIncrement(&p->seq);
    p->hint=hint;
    p->bindings[0]=s->layout.binds[0];p->bindings[1]=s->layout.binds[1];
    p->bindings[2]=s->edit.binding;p->bindings[3]=s->edit.bind_error;
    p->voice_size=s->layout.radio_size;
    p->card_bg=s->layout.card_bg;
    p->card_ink=dc->color;
    p->voice_ink=s->layout.radio_color;
    if(route==2){
        Geometry g=hud_geometry();
        if(g.width>0 && g.height>0){
            EditorView e=s->edit;
            Box b=editor_panel(&e,&g);
            bool radio=e.group==DISPATCHES && e.police_radio;
            Channel ch=s->layout.channels[e.group];
            DWORD values[]={qt_guide,e.hover+1,e.undo,e.redo,e.failed,ch.enabled,
                radio?s->layout.radio_size:ch.size,ch.language,radio?s->layout.radio_color:ch.color,ch.opacity,
                radio?s->layout.radio_x:ch.horizontal,radio?s->layout.radio_y:ch.vertical};
            float rect[]={b.left/g.width,b.top/g.height,b.width/g.width,b.height/g.height,
                e.cursor?e.mouse_x/g.width:-1,e.cursor?e.mouse_y/g.height:-1};
            memcpy(p->panel,values,sizeof values);
            memcpy(p->panel_rect,rect,sizeof rect);
        }
    }
    p->stamp=now; p->route=route; p->ms=route==2?((s->edit.panel_y<.5f?8u:0u) |
        (s->edit.group==DISPATCHES && s->edit.police_radio?4u:(DWORD)s->edit.group)):s->preview_ms;
    p->hwnd_lo=(DWORD)(uintptr_t)hwnd; p->hwnd_hi=(DWORD)((uintptr_t)hwnd>>32);
    memset(p->box,0,sizeof p->box);
    if (s->preview==4) {
        unsigned t=s->preview_ms;
        if ((t>=2000 && t<5000) || (t>=7000 && t<10000)) {
            p->box[0]=t>=7000?0.f:.35f; p->box[1]=.8f;
            p->box[2]=t>=7000?1.f:.2f; p->box[3]=.2f;
        }
    } else if (!s->preview && s->frame.obstacle.valid) {
        Geometry g=hud_geometry();
        TopObstacle o=s->frame.obstacle;
        if (g.width>0 && g.height>0) {
            p->box[0]=o.left/g.width; p->box[1]=o.top/g.height;
            p->box[2]=o.width/g.width; p->box[3]=o.height/g.height;
        }
    }
    p->x=c->horizontal; p->y=c->vertical; p->size=c->size;
    p->language=c->language; p->color=c->color; p->opacity=c->opacity; p->speakers=s->show_speakers;
    for (int i=0;i<2;i++) {
        const Caption *cap=&s->frame.lines[i];
        p->alpha[i]=route==1 && talk?(DWORD)(cap->alpha*1000+0.5f):0;
        p->kind[i]=cap->kind;
        p->partner[i]=(unsigned char)cap->partner;
        p->speaker[i]=(unsigned char)cap->speaker;
        if (p->alpha[i]) {
            memcpy(p->text[i*2],cap->zh,MAX_TEXT);
            memcpy(p->text[i*2+1],cap->original,MAX_TEXT);
        }
    }
    p->preview=s->preview;
    p->podcast=!s->preview && radio_state.podcast;
    for (int i=0;i<2;i++) {
        const Channel *ch=i?sc:bc;
        DWORD row[]={ch->horizontal,ch->vertical,ch->size,ch->language,ch->opacity,ch->color};
        memcpy(p->channels[i],row,sizeof row);
    }
    p->keys[0]=s->song_key;
    memcpy(p->keys+1,s->song_alias,sizeof s->song_alias);
    p->cue_lo=(DWORD)s->frame.lyrics_budget.cue_id;
    p->cue_hi=(DWORD)(s->frame.lyrics_budget.cue_id>>32);
    p->remaining=s->frame.lyrics_budget.remaining_ms>0?s->frame.lyrics_budget.remaining_ms:0;
    for (int i=0;i<4;i++) {
        Caption *line=a+(i?PREVIOUS+i-1:PROGRAM);
        p->present[i]=route==1 && (i?music:cast) && line->alpha>0;
        if (p->present[i]) {
            memcpy(p->media[i*2],line->zh,MAX_TEXT);
            memcpy(p->media[i*2+1],line->original,MAX_TEXT);
        }
    }
    memcpy(p->timing,s->frame.song_time,sizeof p->timing);
    DWORD cfg[]={dc->horizontal,dc->vertical,dc->size,dc->language,dc->opacity,police && retained && route==1};
    memcpy(p->police,cfg,sizeof cfg);
    p->radio_x=s->layout.radio_x; p->radio_y=s->layout.radio_y;
    for (unsigned i=0;i<3;i++) {
        const Caption *line=a+DISPATCH+i;
        uint64_t id=cfg[5] && line->alpha>0?s->frame.dispatch_ids[i]:0;
        p->calls[i].lo=(DWORD)id; p->calls[i].hi=(DWORD)(id>>32);
        if (!id) continue;
        p->calls[i].kind=line->kind;
        p->calls[i].role=line->role;
        memcpy(p->calls[i].zh,line->zh,MAX_TEXT);
        memcpy(p->calls[i].en,line->original,MAX_TEXT);
        memcpy(p->calls[i].intel,line->intel,INTEL_TEXT);
    }
    InterlockedIncrement(&p->seq);
    s->qt_panel=route==2 && p->ack==2 && now-(DWORD)p->heartbeat<500;
    s->qt_police=route==1 && ((p->ack==1 && now-(DWORD)p->heartbeat<500) ||
        (now-enter<95 && p->heartbeat && now-(DWORD)p->heartbeat<180));
    if (route==1 && now-enter<95 && p->heartbeat && now-(DWORD)p->heartbeat<180)
        a[PRIMARY].alpha=a[SECONDARY].alpha=a[PROGRAM].alpha=a[ACTIVE].alpha=0;
    if (route && (DWORD)p->ack==route && now-(DWORD)p->heartbeat<500) {
        if (route==3) s->hide_hud=true;
        else if(route==1) a[PRIMARY].alpha=a[SECONDARY].alpha=a[PROGRAM].alpha=a[ACTIVE].alpha=0;
    }
}
