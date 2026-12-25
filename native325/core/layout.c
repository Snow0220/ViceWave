#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <math.h>
#include <stdio.h>
#include <string.h>
#include "editor.h"
#include "hotkeys.h"

const uint32_t palette[] = {0xffffff, 0xffd580, 0xff91bc, 0xd9b1ff, 0x9bbeff, 0x73f2d0};
const Layout defaults = {.dialogue_meters=8,.spectrum={0,0,100,100,0xffffff},.card_bg=60,.radio_bg=93,.radio_enabled=1,.radio_opacity=100,.binds={112,113},.radio_x=2,.radio_y=58,.radio_size=27,.radio_color=0xffffff,.channels = {
    {50, 95, 27, 100, BILINGUAL, 1, 0xffffff},
    {6, 15, 27, 100, BILINGUAL, 1, 0xffffff},
    {52, 4, 28, 100, BILINGUAL, 1, 0xffffff},
    {100, 49, 27, 100, BILINGUAL, 1, 0xffffff}
}};
static const wchar_t *sections[] = {L"Dialogue", L"Dispatch", L"Radio", L"Lyrics"};

const Box controls[] = {
    [GRIP] = {12, 12, 36, 44},
    [TAB_DIALOGUE] = {54, 12, 104, 44}, [TAB_DISPATCH] = {162, 12, 104, 44},
    [TAB_RADIO] = {270, 12, 104, 44}, [TAB_LYRICS] = {378, 12, 104, 44},
    [UNDO] = {494, 12, 64, 44}, [REDO] = {562, 12, 64, 44}, [CENTER_PANEL] = {630, 12, 68, 44},
    [TOGGLE] = {14, 81, 62, 44}, [SMALLER] = {84, 81, 32, 44}, [LARGER] = {154, 81, 32, 44},
    [LANGUAGE] = {194, 81, 66, 44},
    {268, 81, 34, 44}, {302, 81, 34, 44}, {336, 81, 34, 44},
    {370, 81, 34, 44}, {404, 81, 34, 44}, {438, 81, 34, 44},
    [CARD_BG]={200,157,124,39},
    [OPACITY] = {548, 81, 90, 44},
    [RESET] = {342, 155, 128, 42},
    [CANCEL] = {500, 155, 92, 42}, [SAVE] = {600, 155, 98, 42},
    [LYRICS_LEFT] = {200, 155, 64, 42}, [LYRICS_RIGHT] = {269, 155, 64, 42},
    [BIND_EDITOR]={14,206,260,36},[BIND_GUIDE]={282,206,260,36},[BIND_RESET]={550,206,148,36}
};

static int clamp(int value, int low, int high)
{
    return value < low ? low : value > high ? high : value;
}

static int read_int(const wchar_t *path, const wchar_t *section, const wchar_t *key,
                    int fallback, int low, int high)
{
    int value = (int)GetPrivateProfileIntW(section, key, fallback, path);
    return value < low || value > high ? fallback : value;
}

// Strict decimal parsing keeps invalid inputs distinct from zero (= off).
static uint8_t spectrum_number(const wchar_t *path,const wchar_t *key,uint8_t fallback,unsigned limit)
{
    wchar_t text[16];
    DWORD n=GetPrivateProfileStringW(L"Lyrics",key,L"",text,16,path);
    if(!n || n>3 || wcsspn(text,L"0123456789")!=n) return fallback;
    unsigned long value=wcstoul(text,NULL,10);
    return value<=limit?(uint8_t)value:fallback;
}
static bool save_spectrum(const Spectrum *s,const wchar_t *path)
{
    const wchar_t *names[]={L"SpectrumStyle",L"SpectrumColor",L"SpectrumOpacity",L"SpectrumBrightness"};
    unsigned values[]={s->style,s->color,s->opacity,s->brightness};
    wchar_t value[16];
    for(unsigned i=0;i<4;i++){
        swprintf(value,16,L"%u",values[i]);
        if(!WritePrivateProfileStringW(L"Lyrics",names[i],value,path)) return false;
    }
    swprintf(value,16,L"%06X",(unsigned)(s->rgb&0xffffff));
    return WritePrivateProfileStringW(L"Lyrics",L"SpectrumRGB",value,path)!=0;
}

// Keep legacy user values between presets until the player selects another range.
static unsigned dialogue_range(const wchar_t *path)
{
    wchar_t text[32];
    DWORD n=GetPrivateProfileStringW(L"Subtitles",L"DialogueMeters",L"",text,32,path);
    if (!n || n>=31 || wcsspn(text,L"0123456789")!=n) return defaults.dialogue_meters;
    unsigned long meters=wcstoul(text,NULL,10);
    // Beta 1 shipped 60, outside the supported interval. Treat it as unset.
    return meters>=1 && meters<=30 ? (unsigned)meters : defaults.dialogue_meters;
}

static unsigned next_range(unsigned meters,int direction)
{
    static const unsigned levels[]={5,8,12,20};
    const int n=sizeof levels/sizeof *levels;
    if (direction>0) {
        for(int i=0;i<n;i++) if(levels[i]>meters) return levels[i];
        return levels[0];
    }
    for(int i=n-1;i>=0;i--) if(levels[i]<meters) return levels[i];
    return levels[n-1];
}

void layout_read(Layout *layout, const wchar_t *path)
{
    *layout = defaults;
    layout->dialogue_meters = dialogue_range(path);
    Spectrum *sp=&layout->spectrum;
    sp->style=spectrum_number(path,L"SpectrumStyle",sp->style,SPECTRUM_STYLES-1);
    sp->color=spectrum_number(path,L"SpectrumColor",sp->color,SPECTRUM_COLORS-1);
    sp->opacity=spectrum_number(path,L"SpectrumOpacity",sp->opacity,100);
    sp->brightness=spectrum_number(path,L"SpectrumBrightness",sp->brightness,150);
    wchar_t rgb[16];
    if(GetPrivateProfileStringW(L"Lyrics",L"SpectrumRGB",L"",rgb,16,path)==6 &&
       wcsspn(rgb,L"0123456789abcdefABCDEF")==6) sp->rgb=(uint32_t)wcstoul(rgb,NULL,16);
    layout->subtitle_tw=read_int(path,L"Locale",L"SubtitleHant",0,0,1);
    layout->interface_tw=read_int(path,L"Locale",L"InterfaceHant",0,0,1);
    layout->card_bg=read_int(path,L"Dispatch",L"BackgroundOpacity",60,0,100);
    layout->radio_bg=read_int(path,L"PoliceRadio",L"BackgroundOpacity",93,0,100);
    int language=read_int(path,L"Locale",L"Language",read_int(path,L"Dialogue",L"Language",BILINGUAL,BILINGUAL,ORIGINAL),BILINGUAL,ORIGINAL);
    layout->radio_x=read_int(path,L"PoliceRadio",L"X",defaults.radio_x,0,100);
    layout->radio_y=read_int(path,L"PoliceRadio",L"Y",defaults.radio_y,0,100);
    for (int group = 0; group < GROUP_COUNT; ++group) {
        const wchar_t *section = sections[group];
        Channel *item = layout->channels + group;
        item->horizontal = read_int(path, section, L"X", item->horizontal, 0, 100);
        item->vertical = read_int(path, section, L"Y", item->vertical, 0, 100);
        item->size = read_int(path, section, L"Size", item->size, 14, 48);
        item->opacity = read_int(path, section, L"Opacity", item->opacity, 0, 100);
        item->language = language;
        item->enabled = read_int(path, section, L"Enabled", item->enabled, 0, 1);
        wchar_t hex[16];
        if (GetPrivateProfileStringW(section, L"Color", L"", hex, 16, path) == 6 &&
            wcsspn(hex, L"0123456789abcdefABCDEF") == 6)
            item->color = (uint32_t)wcstoul(hex, NULL, 16);
    }
    wchar_t keybuf[32];
    for(int i=0;i<2;i++){
        GetPrivateProfileStringW(L"Hotkeys",i?L"Guide":L"Editor",i?L"F2":L"F1",keybuf,32,path);
        layout->binds[i]=bind_parse(keybuf);
    }
    if(!layout->binds[0]||!layout->binds[1]||layout->binds[0]==layout->binds[1])
        memcpy(layout->binds,defaults.binds,sizeof defaults.binds);
    wchar_t voice[16]; if(GetPrivateProfileStringW(L"PoliceRadio",L"Color",L"",voice,16,path)==6 && wcsspn(voice,L"0123456789abcdefABCDEF")==6)layout->radio_color=(uint32_t)wcstoul(voice,NULL,16);
    layout->radio_enabled=read_int(path,L"PoliceRadio",L"Enabled",layout->channels[DISPATCHES].enabled,0,1);
    layout->radio_opacity=read_int(path,L"PoliceRadio",L"Opacity",layout->channels[DISPATCHES].opacity,0,100);
    layout->radio_size=read_int(path,L"PoliceRadio",L"Size",layout->channels[DISPATCHES].size,14,48);
}

bool layout_save(const Layout *layout, const wchar_t *path)
{
    wchar_t stage[1100];
    if (swprintf(stage, 1100, L"%ls.%lu.tmp", path, GetCurrentProcessId()) < 0)
        return false;
    if (!CopyFileW(path, stage, FALSE) && GetLastError() != ERROR_FILE_NOT_FOUND)
        return false;
    for (int group = 0; group < GROUP_COUNT; ++group) {
        const Channel *item = layout->channels + group;
        wchar_t fields[256];
        int length = swprintf(fields, 256,
            L"X=%d|Y=%d|Size=%d|Opacity=%d|Language=%d|Enabled=%d|Color=%06X|",
            item->horizontal, item->vertical, item->size, item->opacity, item->language,
            item->enabled, item->color);
        for (int index = 0; index < length; ++index)
            if (fields[index] == L'|')
                fields[index] = 0;
        if (length <= 0 || !WritePrivateProfileSectionW(sections[group], fields, stage)) {
            DeleteFileW(stage);
            return false;
        }
    }
    wchar_t pos[16];
    swprintf(pos,16,L"%d",layout->radio_x);
    bool ok=WritePrivateProfileStringW(L"PoliceRadio",L"X",pos,stage)!=0;
    ok=ok && WritePrivateProfileStringW(L"Locale",L"SubtitleHant",layout->subtitle_tw?L"1":L"0",stage);
    ok=ok && WritePrivateProfileStringW(L"Locale",L"InterfaceHant",layout->interface_tw?L"1":L"0",stage);
    swprintf(pos,16,L"%d",layout->channels[DIALOGUE].language);
    ok=ok && WritePrivateProfileStringW(L"Locale",L"Language",pos,stage);
    ok=ok && WritePrivateProfileStringW(L"PoliceRadio",L"Enabled",layout->radio_enabled?L"1":L"0",stage);
    swprintf(pos,16,L"%d",layout->radio_opacity);
    ok=ok && WritePrivateProfileStringW(L"PoliceRadio",L"Opacity",pos,stage);
    swprintf(pos,16,L"%d",layout->radio_bg);
    ok=ok && WritePrivateProfileStringW(L"PoliceRadio",L"BackgroundOpacity",pos,stage);
    swprintf(pos,16,L"%d",layout->card_bg);
    ok=ok && WritePrivateProfileStringW(L"Dispatch",L"BackgroundOpacity",pos,stage);
    swprintf(pos,16,L"%d",layout->radio_size);
    ok=ok && WritePrivateProfileStringW(L"PoliceRadio",L"Size",pos,stage);
    swprintf(pos,16,L"%06X",(unsigned)layout->radio_color); ok=ok && WritePrivateProfileStringW(L"PoliceRadio",L"Color",pos,stage);
    swprintf(pos,16,L"%d",layout->radio_y);
    wchar_t keybuf[32];
    for(int i=0;i<2;i++){
        bind_name(layout->binds[i],keybuf);
        ok=ok && WritePrivateProfileStringW(L"Hotkeys",i?L"Guide":L"Editor",keybuf,stage);
    }
    wchar_t meters[16];
    swprintf(meters,16,L"%u",layout->dialogue_meters);
    ok=ok && WritePrivateProfileStringW(L"Subtitles",L"DialogueMeters",meters,stage);
    if (!ok || !save_spectrum(&layout->spectrum,stage) || !WritePrivateProfileStringW(L"PoliceRadio",L"Y",pos,stage)) {
        DeleteFileW(stage);
        return false;
    }
    if (MoveFileExW(stage, path, MOVEFILE_REPLACE_EXISTING | MOVEFILE_WRITE_THROUGH))
        return true;
    DeleteFileW(stage);
    return false;
}

Box editor_panel(const EditorView *view, const Geometry *geometry)
{
    float scale = fminf(geometry->width / 1500, fmaxf(0.82f, geometry->height / 1080));
    float width = PANEL_WIDTH * scale, height = PANEL_HEIGHT * scale;
    float left = geometry->width * view->panel_x - width / 2;
    float top = geometry->height * view->panel_y - height / 2;
    return (Box){fmaxf(0, fminf(left, geometry->width - width)),
                 fmaxf(0, fminf(top, geometry->height - height)), width, height};
}

static const Caption placeholders[LANE_COUNT] = {
        [PRIMARY] = {.kind = NPC, .speaker = 'A', .alpha = 1,
            .zh = "咱们从海边那条路走吧。", .original = "Let's take the road by the beach."},
        [DISPATCH] = {.kind = CENTRAL, .role = 1, .alpha = 1,
            .zh = "各单位注意，嫌犯徒步向海边逃窜，空中单位正在赶来。",
            .original = "All units, the suspect is fleeing on foot toward the beach, air support is en route.",
            .intel = "V|失去目视\nW|追捕中\nS|搜寻中\nM|载具|高速行驶\nL|已知位置|车辆后方\n"
                "T|可能携带武器\nA|嫌犯|白人男性，中等身高和体型\nD||空中单位在途\nD||路障待部署"},
        [PROGRAM] = {.kind = RADIO, .alpha = 1,
            .zh = "你正在收听午夜电台。", .original = "You're tuned in to Midnight Radio."},
        [PREVIOUS] = {.kind = MUSIC, .alpha = 1, .zh = "晚风吹过长街", .original = "An evening breeze along the avenue"},
        [ACTIVE] = {.kind = MUSIC, .alpha = 1, .zh = "让霓虹带我回家", .original = "Let the neon lead me home"},
        [UPCOMING] = {.kind = MUSIC, .alpha = 1, .zh = "沿海岸一路向南", .original = "Follow the coast down south"}
    };
void editor_begin(Editor *editor, const Layout *layout, const Frame *frame)
{
    memset(editor, 0, sizeof *editor);
    editor->view = (EditorView){.open = true, .panel_x = 0.5f, .panel_y = 0.5f, .hover = -1};
    editor->draft = editor->history[0] = *layout;
    editor->frozen = *frame;
    /* Live obstacle and lyric budget never reach the editor preview. */
    editor->frozen.obstacle = (TopObstacle){0};
    editor->frozen.lyrics_budget = (CueBudget){0};
    const int lanes[] = {PRIMARY, DISPATCH, PROGRAM, ACTIVE};
    if (!editor->frozen.lines[PRIMARY].alpha && editor->frozen.lines[SECONDARY].alpha)
        editor->frozen.lines[PRIMARY] = editor->frozen.lines[SECONDARY];
    editor->frozen.lines[SECONDARY] = (Caption){0};
    for (int lane = DISPATCH + 1; lane < PROGRAM; ++lane) {
        if (!editor->frozen.lines[DISPATCH].alpha && editor->frozen.lines[lane].alpha)
            editor->frozen.lines[DISPATCH] = editor->frozen.lines[lane];
        editor->frozen.lines[lane] = (Caption){0};
    }
    if (!editor->frozen.lines[DISPATCH].intel[0])
        memcpy(editor->frozen.lines[DISPATCH].intel,placeholders[DISPATCH].intel,INTEL_TEXT);
    editor->frozen.shift = 0;
    for (int group = 0; group < GROUP_COUNT; ++group) {
        int lane = lanes[group];
        if (!editor->frozen.lines[lane].alpha) {
            if (group == SONG) {
                for (int row = PREVIOUS; row <= UPCOMING; ++row)
                    editor->frozen.lines[row] = placeholders[row];
            } else {
                editor->frozen.lines[lane] = placeholders[lane];
            }
        }
        editor->frozen.lines[lane].alpha = 1;
    }
}

static void checkpoint(Editor *editor)
{
    if (memcmp(&editor->history[editor->index], &editor->draft, sizeof editor->draft)) {
        if (editor->index == HISTORY_LIMIT - 1) {
            memmove(editor->history, editor->history + 1, sizeof(Layout) * (HISTORY_LIMIT - 1));
            --editor->index;
        }
        editor->history[++editor->index] = editor->draft;
        editor->last = editor->index;
    }
    editor->view.undo = editor->index > 0;
    editor->view.redo = editor->index < editor->last;
    editor->view.failed = false;
}

static int choose(Editor *editor, int button)
{
    EditorView *view = &editor->view;
    Channel *style = &editor->draft.channels[view->group];
    int *size=view->group==DISPATCHES && view->police_radio ? &editor->draft.radio_size : &style->size;
    if (button >= TAB_DIALOGUE && button <= TAB_LYRICS)
    {
        if (button==TAB_DISPATCH && view->group==DISPATCHES) view->police_radio=!view->police_radio;
        else view->police_radio=false;
        view->group = button - TAB_DIALOGUE;
    }
    else if (button >= COLOR_FIRST && button <= COLOR_LAST)
        *(view->group==DISPATCHES && view->police_radio ? &editor->draft.radio_color : &style->color) = palette[button - COLOR_FIRST];
    switch (button) {
    case UNDO:
        if (editor->index > 0)
            editor->draft = editor->history[--editor->index];
        break;
    case REDO:
        if (editor->index < editor->last)
            editor->draft = editor->history[++editor->index];
        break;
    case CENTER_PANEL: view->panel_x = view->panel_y = 0.5f; break;
    case TOGGLE:
        if(view->police_radio)editor->draft.radio_enabled=!editor->draft.radio_enabled;
        else style->enabled=!style->enabled;
        break;
    case SMALLER: *size = clamp(*size - 1, 14, 48); break;
    case LARGER: *size = clamp(*size + 1, 14, 48); break;
    case LANGUAGE: break;
    case LYRICS_LEFT: case LYRICS_RIGHT:
        if (view->group == SONG)
            style->horizontal = button == LYRICS_LEFT ? 0 : 100;
        break;
    case RESET:
        if(view->tab==0)editor->draft.dialogue_meters=defaults.dialogue_meters;
        if(view->group==SONG){editor->draft.spectrum=defaults.spectrum;view->row=10;}
        if(view->group==DISPATCHES && !view->police_radio)editor->draft.card_bg=defaults.card_bg;
        if(view->group==DISPATCHES && view->police_radio) {
            editor->draft.radio_enabled=defaults.radio_enabled;
            editor->draft.radio_opacity=defaults.radio_opacity;
            editor->draft.radio_bg=defaults.radio_bg; editor->draft.radio_color=defaults.radio_color;
            editor->draft.radio_x=defaults.radio_x;
            editor->draft.radio_y=defaults.radio_y;
            editor->draft.radio_size=defaults.radio_size;
        } else { int lang=style->language; *style = defaults.channels[view->group]; style->language=lang; }
        break;
    case BIND_EDITOR: case BIND_GUIDE:
        view->binding=button-BIND_EDITOR+1;return KEEP_EDITING;
    case BIND_RESET: memcpy(editor->draft.binds,defaults.binds,sizeof defaults.binds);break;
    case CANCEL: return DISCARD_EDIT;
    case SAVE: return COMMIT_EDIT;
    }
    checkpoint(editor);
    return KEEP_EDITING;
}

int editor_key(Editor *editor, unsigned code, unsigned modifiers)
{
    EditorView *view = &editor->view;
    if(view->binding){
        int i=view->binding-1;
        unsigned b=code|(modifiers<<8);
        if(code!=VK_ESCAPE){
            if(!bind_base(code)||!bind_allowed(b)||editor->draft.binds[1-i]==b){
                view->bind_error=1;return KEEP_EDITING;
            }
            editor->draft.binds[i]=b;
            checkpoint(editor);
        }
        view->binding=view->bind_error=0;
        return KEEP_EDITING;
    }
    static const int groups[]={DIALOGUE,DISPATCHES,DISPATCHES,BROADCAST,SONG,DIALOGUE};
    int dx=(code==VK_RIGHT)-(code==VK_LEFT),dy=(code==VK_DOWN)-(code==VK_UP);
    int step=(modifiers&8)?3:1;
    Layout *d=&editor->draft;
    Channel *s=&d->channels[view->group];
    if(view->moving){
        if(code==VK_ESCAPE || code==VK_RETURN){
            if(code==VK_ESCAPE)*d=editor->before_move;
            else checkpoint(editor);
            view->moving=false;
        }else{
            int *x=view->police_radio?&d->radio_x:&s->horizontal;
            int *y=view->police_radio?&d->radio_y:&s->vertical;
            *x=clamp(*x+dx*step,0,100);*y=clamp(*y+dy*step,0,100);
        }
        return KEEP_EDITING;
    }
    if(code==VK_ESCAPE)return COMMIT_EDIT;
    if(code==VK_TAB){
        view->tab=(view->tab+((modifiers&1)?5:1))%6;
        view->group=groups[view->tab];view->police_radio=view->tab==2;
        view->row=0;return KEEP_EDITING;
    }
    int count=view->tab==5?5:view->tab==4?(d->spectrum.color==SPECTRUM_CUSTOM?14:11):
              view->tab==3?6:7;
    if(dy){view->row=(view->row+dy+count)%count;if(view->tab==1 && view->row==3)view->row+=dy;return KEEP_EDITING;}
    bool enter=code==VK_RETURN;
    int row=view->row;
    if(view->tab==5){
        if(row==2 || row==3){
            if(!dx && !enter)return KEEP_EDITING;
            if(row==3)d->interface_tw=!d->interface_tw;
            else {
                int lang=d->channels[DIALOGUE].language;
                int mode=lang==ORIGINAL?4:lang*2+d->subtitle_tw;
                mode=(mode+5+(dx<0?-1:1))%5;
                if(mode!=4 && d->subtitle_tw!=mode%2){
                    // Frozen live captions only carry one translation. On script
                    // change use paired demo lines until the editor closes.
                    d->subtitle_tw=mode%2;
                    const int demo[]={PRIMARY,PROGRAM,PREVIOUS,ACTIVE,UPCOMING};
                    for(unsigned j=0;j<sizeof demo/sizeof *demo;j++)
                        editor->frozen.lines[demo[j]]=placeholders[demo[j]];
                    editor->frozen.lines[SECONDARY]=(Caption){0};
                }
                for(int i=0;i<GROUP_COUNT;i++)d->channels[i].language=mode/2;
            }
            checkpoint(editor);
            return KEEP_EDITING;
        }
        return enter?choose(editor,row==4?BIND_RESET:BIND_EDITOR+row):KEEP_EDITING;
    }
    if(row==1 && enter){editor->before_move=*d;view->moving=true;return KEEP_EDITING;}
    if(row==count-1)return enter?choose(editor,RESET):KEEP_EDITING;
    if(!dx && !enter)return KEEP_EDITING;
    if(!dx)dx=1;
    if(view->tab==4 && row>=6){
        Spectrum *sp=&d->spectrum;
        if(row==6)sp->style=(sp->style+SPECTRUM_STYLES+dx)%SPECTRUM_STYLES;
        else if(row==7)sp->color=(sp->color+SPECTRUM_COLORS+dx)%SPECTRUM_COLORS;
        else if(row==8)sp->opacity=(uint8_t)clamp(sp->opacity+dx*step,0,100);
        else if(row==9)sp->brightness=(uint8_t)clamp(sp->brightness+dx*step,0,150);
        else if(row<=12 && sp->color==SPECTRUM_CUSTOM){
            unsigned shift=8*(12-row);
            int component=(int)((sp->rgb>>shift)&255u);
            component=clamp(component+dx*step,0,255);
            sp->rgb=(sp->rgb&~(255u<<shift))|((uint32_t)component<<shift);
        }
        checkpoint(editor);
        return KEEP_EDITING;
    }
    if(row==0)return choose(editor,TOGGLE);
    if(row==2)return choose(editor,dx>0?LARGER:SMALLER);
    if(row==3){
        if(view->tab==1)return KEEP_EDITING;
        uint32_t ink=view->police_radio?d->radio_color:s->color;
        int i=0;while(i<6&&palette[i]!=ink)i++;
        return choose(editor,COLOR_FIRST+(i==6?0:(i+6+dx)%6));
    }
    if(row==4){
        int *opacity=view->police_radio?&d->radio_opacity:&s->opacity;
        *opacity=clamp(*opacity+dx*step,0,100);
    }
    if(row==5){
        if(view->tab==0)d->dialogue_meters=next_range(d->dialogue_meters,dx);
        else if(view->tab==1)d->card_bg=clamp(d->card_bg+dx*step,0,100);
        else if(view->tab==2)d->radio_bg=clamp(d->radio_bg+dx*step,0,100);
    }
    if(row==5 && view->tab==4){
        static const int xs[]={0,50,100,50},ys[]={50,0,50,100};
        int preset=s->horizontal<38?0:s->horizontal>62?2:s->vertical<50?1:3;
        preset=(preset+4+dx)%4;
        s->horizontal=xs[preset];s->vertical=ys[preset];
    }
    checkpoint(editor);
    return KEEP_EDITING;
}
