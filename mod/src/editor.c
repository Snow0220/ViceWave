#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <math.h>
#include <stdio.h>
#include <string.h>
#include "editor.h"
#include "hotkeys.h"

const uint32_t palette[] = {0xffffff, 0xffd580, 0xff91bc, 0xd9b1ff, 0x9bbeff, 0x73f2d0};
const Layout defaults = {.card_bg=60,.binds={112,113},.radio_x=2,.radio_y=58,.radio_size=27,.radio_color=0xffffff,.channels = {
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

void layout_read(Layout *layout, const wchar_t *path)
{
    *layout = defaults;
    layout->card_bg=read_int(path,L"Dispatch",L"BackgroundOpacity",60,0,100);
    layout->radio_x=read_int(path,L"PoliceRadio",L"X",defaults.radio_x,0,100);
    layout->radio_y=read_int(path,L"PoliceRadio",L"Y",defaults.radio_y,0,100);
    for (int group = 0; group < GROUP_COUNT; ++group) {
        const wchar_t *section = sections[group];
        Channel *item = layout->channels + group;
        item->horizontal = read_int(path, section, L"X", item->horizontal, 0, 100);
        item->vertical = read_int(path, section, L"Y", item->vertical, 0, 100);
        item->size = read_int(path, section, L"Size", item->size, 14, 48);
        item->opacity = read_int(path, section, L"Opacity", item->opacity, 0, 100);
        item->language = read_int(path, section, L"Language", item->language, BILINGUAL, ORIGINAL);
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
    if (!ok || !WritePrivateProfileStringW(L"PoliceRadio",L"Y",pos,stage)) {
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

void editor_begin(Editor *editor, const Layout *layout, const Frame *frame)
{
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
    case TOGGLE: style->enabled = !style->enabled; break;
    case SMALLER: *size = clamp(*size - 1, 14, 48); break;
    case LARGER: *size = clamp(*size + 1, 14, 48); break;
    case LANGUAGE: style->language = (style->language + 1) % 3; break;
    case LYRICS_LEFT: case LYRICS_RIGHT:
        if (view->group == SONG)
            style->horizontal = button == LYRICS_LEFT ? 0 : 100;
        break;
    case RESET:
        if(view->group==DISPATCHES && !view->police_radio)editor->draft.card_bg=defaults.card_bg;
        if(view->group==DISPATCHES && view->police_radio) {
            editor->draft.radio_color=defaults.radio_color;
            editor->draft.radio_x=defaults.radio_x;
            editor->draft.radio_y=defaults.radio_y;
            editor->draft.radio_size=defaults.radio_size;
        } else *style = defaults.channels[view->group];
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
    bool control = (modifiers & 2u) != 0;
    bool shift = (modifiers & 1u) != 0;
    if (code == VK_ESCAPE && editor->drag) {
        if (editor->drag == MOVE_PANEL) {
            view->panel_x = editor->panel_x;
            view->panel_y = editor->panel_y;
        }
        editor->draft = editor->history[editor->index];
        editor->drag = IDLE;
        return KEEP_EDITING;
    }
    if (code == VK_RETURN)
        return COMMIT_EDIT;
    if (editor->drag)
        return KEEP_EDITING;
    if (code == VK_ESCAPE)
        return DISCARD_EDIT;
    if (control && (code == 'Z' || code == 'Y'))
        return choose(editor, code == 'Z' ? UNDO : REDO);
    if (code >= '1' && code <= '4')
        return choose(editor, TAB_DIALOGUE + (int)code - '1');
    if (code == VK_TAB)
        return choose(editor, TAB_DIALOGUE + (view->group + 1) % GROUP_COUNT);
    if (code == VK_OEM_PLUS || code == VK_OEM_MINUS)
        return choose(editor, code == VK_OEM_PLUS ? LARGER : SMALLER);
    if (code == 'T')
        return choose(editor, TOGGLE);
    if (code == 'L')
        return choose(editor, LANGUAGE);
    if (code == 'R')
        return choose(editor, RESET);
    if (code == 'C')
        return choose(editor, CENTER_PANEL);
    if (code == '[' || code == ']') {
        Channel *style = &editor->draft.channels[view->group];
        int step = code == ']' ? (shift ? 10 : 5) : -(shift ? 10 : 5);
        style->opacity = clamp(style->opacity + step, 0, 100);
        checkpoint(editor);
        return KEEP_EDITING;
    }
    if (code >= VK_LEFT && code <= VK_DOWN) {
        int dx = (code == VK_RIGHT) - (code == VK_LEFT);
        int dy = (code == VK_DOWN) - (code == VK_UP);
        if (control) {
            float step = shift ? 0.02f : 0.005f;
            view->panel_x = fmaxf(0, fminf(1, view->panel_x + dx * step));
            view->panel_y = fmaxf(0, fminf(1, view->panel_y + dy * step));
        } else {
            Channel *style = &editor->draft.channels[view->group];
            int step = shift ? 5 : 1;
            if(view->group==DISPATCHES && view->police_radio){
                editor->draft.radio_x=clamp(editor->draft.radio_x+dx*step,0,100);
                editor->draft.radio_y=clamp(editor->draft.radio_y+dy*step,0,100);
                checkpoint(editor);
                return KEEP_EDITING;
            }
            style->horizontal = clamp(style->horizontal + dx * step, 0, 100);
            style->vertical = clamp(style->vertical + dy * step, 0, 100);
            checkpoint(editor);
        }
        return KEEP_EDITING;
    }
    return KEEP_EDITING;
}

static bool contains(Box box, float horizontal, float vertical)
{
    return horizontal >= box.left && vertical >= box.top &&
        horizontal < box.left + box.width && vertical < box.top + box.height;
}

static void begin_drag(Editor *editor, const Geometry *geometry)
{
    EditorView *view = &editor->view;
    for (int order = -1; order <= GROUP_COUNT; ++order) {
        bool radio=order==GROUP_COUNT || (order<0 && (contains(geometry->police_radio,view->mouse_x,view->mouse_y) || (view->group==DISPATCHES && view->police_radio)));
        int group = radio ? DISPATCHES : order < 0 ? view->group : order;
        Box area = radio ? geometry->police_radio : geometry->groups[group];
        if (area.width <= 0)
            continue;
        float horizontal = view->mouse_x - area.left, vertical = view->mouse_y - area.top;
        float radius = fmaxf(10, geometry->height / 90);
        if (horizontal < -radius || horizontal > area.width + radius ||
            vertical < -radius || vertical > area.height + radius)
            continue;
        bool corner = (horizontal < radius || horizontal > area.width - radius) &&
            (vertical < radius || vertical > area.height - radius);
        editor->corner_x = horizontal < area.width / 2 ? -1 : 1;
        editor->corner_y = vertical < area.height / 2 ? -1 : 1;
        editor->initial = area;
        editor->drag = corner && group == view->group && radio==view->police_radio ? RESIZE_TEXT : MOVE_TEXT;
        view->police_radio=radio;
        view->group = group;
        return;
    }
}

int editor_pointer(Editor *editor, const Geometry *geometry, float horizontal, float vertical, bool pressed)
{
    if (geometry->width < 1 || geometry->height < 1)
        return KEEP_EDITING;
    EditorView *view = &editor->view;
    view->mouse_x = horizontal;
    view->mouse_y = vertical;
    bool clicked = pressed && !editor->pressed;
    editor->pressed = pressed;
    Box panel = editor_panel(view, geometry);
    float scale = panel.width / PANEL_WIDTH;
    float local_x = (horizontal - panel.left) / scale, local_y = (vertical - panel.top) / scale;
    view->hover = -1;
    for (int index = 0; index < CONTROL_COUNT; ++index)
        if ((index!=CARD_BG || (view->group==DISPATCHES && !view->police_radio)) && (index < LYRICS_LEFT || index>=BIND_EDITOR || view->group == SONG) && contains(controls[index], local_x, local_y))
            view->hover = index;
    if (clicked) {
        view->binding=view->bind_error=0;
        editor->start_x = horizontal;
        editor->start_y = vertical;
        if (view->hover == GRIP) {
            editor->drag = MOVE_PANEL;
            editor->panel_x = view->panel_x;
            editor->panel_y = view->panel_y;
        } else if (view->hover == CARD_BG) {
            editor->drag=SLIDE_BG;
        } else if (view->hover == OPACITY) {
            editor->drag = SLIDE;
        } else if (view->hover >= 0) {
            return choose(editor, view->hover);
        } else if (!contains(panel, horizontal, vertical)) {
            begin_drag(editor, geometry);
        }
    }
    if (!editor->drag)
        return KEEP_EDITING;
    float delta_x = horizontal - editor->start_x, delta_y = vertical - editor->start_y;
    Channel *style = &editor->draft.channels[view->group];
    Channel start = editor->history[editor->index].channels[view->group];
    if (editor->drag==MOVE_TEXT) {
        bool radio=view->group==DISPATCHES && view->police_radio;
        int *x=radio?&editor->draft.radio_x:&style->horizontal;
        int *y=radio?&editor->draft.radio_y:&style->vertical;
        Box box=editor->initial;
        float w=geometry->width, h=geometry->height;
        float origin=view->group==DISPATCHES?0:.5f;
        float left=box.left+delta_x, top=box.top+delta_y;
        float px=view->group==SONG?left/fmaxf(1,w-box.width):(left+origin*box.width)/w;
        float py=(top+origin*box.height)/h;
        *x=delta_x==0?(radio?editor->history[editor->index].radio_x:start.horizontal):
            left<=0?0:left+box.width>=w?100:clamp((int)roundf(px*100),0,100);
        *y=delta_y==0?(radio?editor->history[editor->index].radio_y:start.vertical):
            top<=0?0:top+box.height>=h?100:clamp((int)roundf(py*100),0,100);
    } else if (editor->drag == RESIZE_TEXT) {
        float width = editor->initial.width, height = editor->initial.height;
        float projection = (delta_x * editor->corner_x * width + delta_y * editor->corner_y * height);
        bool voice=view->group==DISPATCHES && view->police_radio;
        int *out=voice?&editor->draft.radio_size:&style->size;
        int base=voice?editor->history[editor->index].radio_size:start.size;
        *out=clamp((int)roundf(base*(1+2*projection/(width*width+height*height))),14,48);
    } else if (editor->drag == MOVE_PANEL) {
        view->panel_x = fmaxf(0, fminf(1, editor->panel_x + delta_x / geometry->width));
        view->panel_y = fmaxf(0, fminf(1, editor->panel_y + delta_y / geometry->height));
    } else if (editor->drag == SLIDE_BG) {
        editor->draft.card_bg=clamp((int)roundf((local_x-controls[CARD_BG].left)*100/controls[CARD_BG].width),0,100);
    } else if (editor->drag == SLIDE) {
        style->opacity = clamp((int)roundf((local_x - controls[OPACITY].left) * 100 / controls[OPACITY].width), 0, 100);
    }
    if (!pressed) {
        checkpoint(editor);
        editor->drag = IDLE;
    }
    return KEEP_EDITING;
}
