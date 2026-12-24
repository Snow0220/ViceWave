#pragma once
#include "hotkeys.h"
static Editor edit;
static bool guide_open;
static void editor_action(Display *d,unsigned key,unsigned mods){
    unsigned chord=key|((mods&7u)<<8);
    if(!edit.view.open){
        if(chord!=d->layout.binds[0])return;
        Frame empty={0};
        editor_begin(&edit,&d->layout,&empty);
        d->hint.done=true;d->show_hint=false;guide_open=true;
        return;
    }
    if(edit.view.binding){editor_key(&edit,key,mods&7u);return;}
    if(chord==edit.draft.binds[1]){guide_open=!guide_open;return;}
    int result=chord==edit.draft.binds[0]?COMMIT_EDIT:editor_key(&edit,key,mods);
    if(result==KEEP_EDITING)return;
    if(result==COMMIT_EDIT&&memcmp(&edit.draft,&d->layout,sizeof(Layout))){
        if(!layout_save(&edit.draft,d->settings)){edit.view.failed=true;return;}
        display_config(d);
    }
    edit.view.open=false;
}
static bool down_key(unsigned k){return (GetAsyncKeyState((int)k)&0x8000)!=0;}
static bool poll_editor(Display *d){
    static bool held[256],prior_focus;
    static ULONGLONG next[256];
    DWORD pid=0;HWND w=GetForegroundWindow();
    if(w)GetWindowThreadProcessId(w,&pid);
    if(!w||pid!=GetCurrentProcessId()||IsIconic(w)){
        prior_focus=false;
        if(edit.view.open){edit.view.open=false;return true;}
        return false;
    }
    bool opened=edit.view.open,binding=opened&&edit.view.binding;
    unsigned open=(opened?edit.draft.binds[0]:d->layout.binds[0])&255;
    unsigned help=edit.draft.binds[1]&255;
    ULONGLONG now=GetTickCount64();
    bool changed=false;
    for(unsigned k=1;k<=VK_F12;k++){
        bool arrow=k>=VK_LEFT&&k<=VK_DOWN;
        if(k!=open&&!(opened&&(k==help||arrow||k==VK_RETURN||k==VK_ESCAPE||k==VK_TAB||
            (binding&&bind_base(k)))))continue;
        bool pressed=down_key(k);
        bool repeat=pressed&&held[k]&&arrow&&!binding&&now>=next[k];
        bool edge=pressed&&!held[k];
        held[k]=pressed;
        if(!pressed||!prior_focus||(!edge&&!repeat))continue;
        unsigned mods=(down_key(VK_SHIFT)?1:0)|(down_key(VK_CONTROL)?2:0)|(down_key(VK_MENU)?4:0);
        if(!opened&&(k|(mods<<8))!=d->layout.binds[0])continue;
        next[k]=now+(repeat?85:390);
        editor_action(d,k,mods|(repeat?8:0));changed=true;
        if(opened!=edit.view.open||binding!=!!edit.view.binding)break;
    }
    prior_focus=true;return changed;
}
// Check the configured toggle between normal worker ticks. Never speed up game reads while idle.
static void wait_controls(Display *d,DWORD delay,bool duplicate){
    if(!d->enabled||duplicate){Sleep(delay);return;}
    ULONGLONG until=GetTickCount64()+delay;
    for(;;){
        if(poll_editor(d))return;
        ULONGLONG now=GetTickCount64();if(now>=until)return;
        DWORD left=(DWORD)(until-now);
        Sleep(left<16?left:16);
    }
}
static void editor_packet(QtPacket *p,HWND target){
    const Layout *l=&edit.draft;
    const EditorView *e=&edit.view;
    const Channel *dc=l->channels+DISPATCHES,*c=l->channels+DIALOGUE;
    RECT r={0};GetClientRect(target,&r);
    Geometry g={.width=r.right>0?(float)r.right:1920.f,.height=r.bottom>0?(float)r.bottom:1080.f};
    Box b=editor_panel(e,&g);
    bool radio=e->group==DISPATCHES&&e->police_radio;
    Channel ch=l->channels[e->group];
    if(radio){ch.enabled=l->radio_enabled;ch.opacity=l->radio_opacity;}
    DWORD values[]={guide_open,e->row,e->moving,e->tab,e->failed,ch.enabled,
        radio?l->radio_size:ch.size,ch.language,radio?l->radio_color:ch.color,ch.opacity,
        radio?l->radio_x:ch.horizontal,radio?l->radio_y:ch.vertical};
    float rect[]={b.left/g.width,b.top/g.height,b.width/g.width,b.height/g.height,
        values[10]/100.f,values[11]/100.f};
    memcpy(p->panel,values,sizeof values);memcpy(p->panel_rect,rect,sizeof rect);
    p->ms=(e->panel_y<.5f?8u:0u)|(radio?4u:(DWORD)e->group);
    p->bindings[0]=l->binds[0];p->bindings[1]=l->binds[1];p->bindings[2]=e->binding;
    p->bindings[3]=(e->bind_error?1u:0u)|(l->subtitle_tw<<1)|(l->interface_tw<<2)|
        ((l->dialogue_meters&31u)<<3)|((l->radio_bg+1)<<8)|
        (((dc->enabled?dc->opacity:0)+1)<<16)|(((l->radio_enabled?l->radio_opacity:0)+1)<<23);
    p->spectrum=l->spectrum;p->card_bg=l->card_bg;p->card_ink=dc->color;p->voice_ink=l->radio_color;
    p->radio_x=l->radio_x;p->radio_y=l->radio_y;p->voice_size=l->radio_size;
    DWORD cfg[]={dc->horizontal,dc->vertical,dc->size,dc->language,dc->opacity,0};
    memcpy(p->police,cfg,sizeof cfg);
    p->x=c->horizontal;p->y=c->vertical;p->size=c->size;p->language=c->language;p->color=c->color;p->opacity=c->opacity;
    p->preview=e->tab==4?2:0;p->podcast=0;
    memset(p->box,0,sizeof p->box);
    for(int i=0;i<2;i++){
        const Channel *a=l->channels+(i?SONG:BROADCAST);
        DWORD row[]={a->horizontal,a->vertical,a->size,a->language,a->opacity,a->color};
        memcpy(p->channels[i],row,sizeof row);
        const Caption *cap=edit.frozen.lines+i;
        p->alpha[i]=e->tab==0?(DWORD)(cap->alpha*1000):0;p->kind[i]=cap->kind;p->speaker[i]=cap->speaker;
        memcpy(p->text[i*2],cap->zh,MAX_TEXT);memcpy(p->text[i*2+1],cap->original,MAX_TEXT);
    }
    for(int i=0;i<4;i++){
        const Caption *line=edit.frozen.lines+(i?PREVIOUS+i-1:PROGRAM);
        p->present[i]=e->tab==(i?4:3)&&line->alpha>0;
        memcpy(p->media[i*2],line->zh,MAX_TEXT);memcpy(p->media[i*2+1],line->original,MAX_TEXT);
    }
    DWORD frozen[]={1,3000,6000,4200,6000,0};memcpy(p->timing,frozen,sizeof frozen);
}
