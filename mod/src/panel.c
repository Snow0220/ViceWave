#define WIN32_LEAN_AND_MEAN
#include <math.h>
#include <stdio.h>
#include "panel.h"

/* Visual tokens from the GameSubOverlay HUD layout editor (upstream/hud/hud-layout-editor.html :root).
   Colors mirror its CSS variables so the in-game editor reads as the same design language. */
static const COLORREF surface = RGB(0x20, 0x21, 0x2c), line = RGB(0x38, 0x39, 0x47);
static const COLORREF ink = RGB(0xf2, 0xf2, 0xf5), muted = RGB(0xb8, 0xb9, 0xc6);
static const COLORREF accent = RGB(0xf3, 0x8d, 0xbd), select_ring = RGB(0xf7, 0xda, 0xfa);
static const COLORREF button_face = RGB(0x28, 0x29, 0x36), button_hover = RGB(0x36, 0x37, 0x44);
static const COLORREF button_line = RGB(0x4a, 0x4b, 0x5b), pressed_face = RGB(0x41, 0x40, 0x53);
static const COLORREF primary_face = RGB(0xf2, 0xd8, 0xec), primary_hover = RGB(0xff, 0xf0, 0xfb);
static const COLORREF primary_ink = RGB(0x25, 0x17, 0x25), field_bg = RGB(0x19, 0x1a, 0x23);
static const COLORREF disabled_face = RGB(36, 37, 50), disabled_line = RGB(55, 56, 70);
static const COLORREF disabled_ink = RGB(147, 148, 154);

static void fill(HDC context, Box box, COLORREF color, int radius)
{
    SetDCBrushColor(context, color);
    RoundRect(context, (int)box.left, (int)box.top, (int)(box.left + box.width),
              (int)(box.top + box.height), radius * 2, radius * 2);
}

/* 1px border + face, like the editor's `border:1px solid #4a4b5b; border-radius:2px` controls. */
static void framed(HDC context, Box box, COLORREF face, COLORREF border, int radius)
{
    fill(context, box, border, radius);
    fill(context, (Box){box.left + 1, box.top + 1, box.width - 2, box.height - 2}, face,
         radius > 0 ? radius - 1 : 0);
}

/* Horizontal ramp for the pressed module-list item (`linear-gradient(90deg,#414053,transparent)`). */
static void ramp(HDC context, Box box, COLORREF from, COLORREF to)
{
    int steps = (int)box.width / 4 + 1;
    for (int step = 0; step < steps; ++step) {
        float t = steps > 1 ? (float)step / (steps - 1) : 0;
        int left = (int)box.left + step * (int)box.width / steps;
        int right = (int)box.left + (step + 1) * (int)box.width / steps;
        fill(context, (Box){left, box.top, right - left, box.height},
             RGB((int)(GetRValue(from) + (GetRValue(to) - GetRValue(from)) * t + 0.5f),
                 (int)(GetGValue(from) + (GetGValue(to) - GetGValue(from)) * t + 0.5f),
                 (int)(GetBValue(from) + (GetBValue(to) - GetBValue(from)) * t + 0.5f)), 0);
    }
}

static void text(HDC context, Box box, const wchar_t *value, COLORREF color)
{
    RECT rect = {(int)box.left, (int)box.top, (int)(box.left + box.width), (int)(box.top + box.height)};
    SetTextColor(context, color);
    DrawTextW(context, value, -1, &rect, DT_CENTER | DT_VCENTER | DT_SINGLELINE | DT_NOPREFIX);
}

#include "hotkeys.h"
void panel_render(HDC context, HFONT normal, HFONT strong, const EditorView *view, const Channel *style)
{
    static const wchar_t *tabs[] = {L"人物对白", L"警用调度", L"电台节目", L"双语歌词"};
    static const wchar_t *languages[] = {L"双语", L"简中", L"原文"};
    int saved = SaveDC(context);
    SelectObject(context, GetStockObject(DC_BRUSH));
    SelectObject(context, GetStockObject(NULL_PEN));
    SelectObject(context, normal);
    /* aside panel: 1px --line border, --panel fill, 2px radius. */
    fill(context, (Box){0, 0, PANEL_WIDTH, PANEL_HEIGHT}, line, 2);
    fill(context, (Box){1, 1, PANEL_WIDTH - 2, PANEL_HEIGHT - 2}, surface, 1);
    fill(context, (Box){15, 67, PANEL_WIDTH - 30, 1}, line, 0);
    fill(context, (Box){15, 138, PANEL_WIDTH - 30, 1}, line, 0);
    for (int index = 0; index < CONTROL_COUNT; ++index) {
        if (index==CARD_BG)continue;
        if (index >= COLOR_FIRST && index <= OPACITY)
            continue;
        Box box = controls[index];
        bool hovered = index == view->hover;
        if (index >= TAB_DIALOGUE && index <= TAB_LYRICS) {
            /* module-list: transparent; pressed = #414053 -> transparent gradient + 2px --select left bar;
               hover picks up #363744. */
            if (index == TAB_DIALOGUE + view->group) {
                ramp(context, box, pressed_face, surface);
                fill(context, (Box){box.left, box.top + 5, 2, box.height - 10}, select_ring, 1);
            } else if (hovered)
                fill(context, box, button_hover, 2);
            continue;
        }
        if (index == LYRICS_LEFT || index == LYRICS_RIGHT) {
            if (view->group != SONG)
                continue;
            bool selected = index == LYRICS_LEFT ? style->horizontal < 38 : style->horizontal > 62;
            framed(context, box, selected ? pressed_face : hovered ? button_hover : button_face,
                   selected ? select_ring : button_line, 2);
            text(context, box, index == LYRICS_LEFT ? L"靠左" : L"靠右", selected ? select_ring : ink);
            continue;
        }
        if (index == SAVE) {
            fill(context, box, hovered ? primary_hover : primary_face, 2);
            continue;
        }
        bool disabled = (index == UNDO && !view->undo) || (index == REDO && !view->redo);
        framed(context, box, disabled ? disabled_face : hovered ? button_hover : button_face,
               disabled ? disabled_line : button_line, 2);
    }
    for (int row = 0; row < 3; ++row)
        for (int col = 0; col < 2; ++col)
            fill(context, (Box){24 + col * 8, 24 + row * 8, 4, 4}, muted, 2);
    for (int group = 0; group < GROUP_COUNT; ++group) {
        /* module-list: only aria-pressed=true carries font-weight 650; others stay regular --text. */
        bool active = view->group == group;
        SelectObject(context, active ? strong : normal);
        text(context, controls[TAB_DIALOGUE + group], tabs[group], active ? RGB(255, 255, 255) : ink);
    }
    SelectObject(context, strong);
    text(context, controls[SAVE], L"完成", primary_ink);
    SelectObject(context, normal);
    for(int i=0;i<2;i++){
        wchar_t key[32],label[64];
        bind_name(view->shown_keys[i],key);
        swprintf(label,64,L"%ls  %ls",i?L"键位提示":L"HUD 设置",key);
        text(context,controls[BIND_EDITOR+i],view->binding==i+1?(view->bind_error?L"按键不可用，请重试":L"按新键 · Esc 取消"):label,ink);
    }
    text(context,controls[BIND_RESET],L"恢复默认键位",muted);
    text(context, controls[UNDO], L"撤销", view->undo ? ink : disabled_ink);
    text(context, controls[REDO], L"重做", view->redo ? ink : disabled_ink);
    text(context, controls[CENTER_PANEL], L"居中", muted);
    text(context, controls[TOGGLE], style->enabled ? L"显示" : L"隐藏", style->enabled ? ink : muted);
    text(context, controls[SMALLER], L"−", ink);
    text(context, controls[LARGER], L"+", ink);
    wchar_t buffer[96];
    swprintf(buffer, 96, L"%d", style->size);
    text(context, (Box){116, 81, 38, 44}, buffer, ink);
    text(context, controls[LANGUAGE], languages[style->language], ink);
    for (int index = COLOR_FIRST; index <= COLOR_LAST; ++index) {
        uint32_t rgb = palette[index - COLOR_FIRST];
        float left = controls[index].left + 5;
        if (style->color == rgb || index == view->hover) {
            fill(context, (Box){left - 4, 87, 32, 32}, style->color == rgb ? select_ring : muted, 16);
            fill(context, (Box){left - 2, 89, 28, 28}, surface, 14);
        }
        fill(context, (Box){left, 91, 24, 24}, RGB(rgb >> 16, rgb >> 8, rgb), 12);
    }
    text(context, (Box){470, 81, 72, 44}, L"可见度", muted);
    Box slider = controls[OPACITY];
    float progress = slider.width * style->opacity / 100;
    fill(context, (Box){slider.left, 100, slider.width, 6}, field_bg, 3);
    if (progress > 0)
        fill(context, (Box){slider.left, 100, progress, 6}, accent, 3);
    fill(context, (Box){slider.left + progress - 8, 95, 16, 16}, select_ring, 8);
    swprintf(buffer, 96, L"%d%%", style->opacity);
    text(context, (Box){645, 81, 64, 44}, buffer, ink);
    swprintf(buffer, 96, L"X  %d%%    Y  %d%%", style->horizontal, style->vertical);
    text(context, (Box){6, 155, 194, 42}, view->failed ? L"保存失败" : buffer, view->failed ? accent : muted);
    text(context, controls[RESET], L"重置本频道", ink);
    text(context, controls[CANCEL], L"取消", ink);
    if(view->group==DISPATCHES && !view->police_radio){
        swprintf(buffer,32,L"卡片背景 %d%%",view->card_bg);
        text(context,(Box){200,150,124,26},buffer,muted);
        fill(context,(Box){200,181,124,5},line,2);
        fill(context,(Box){200,181,124*view->card_bg/100.0f,5},accent,2);
    }else if (view->group != SONG)
        text(context, (Box){206, 155, 134, 42}, L"方向键移动", muted);
    RestoreDC(context, saved);
}

void panel_trace(HDC context, HFONT normal, HFONT strong, const TraceView *view)
{
    static const wchar_t *const labels[] = {L"", L"声源", L"匹配", L"节目流", L"警情", L"无线电", L"最近音频", L""};
    int saved = SaveDC(context);
    SelectObject(context, GetStockObject(DC_BRUSH));
    SelectObject(context, GetStockObject(NULL_PEN));
    fill(context, (Box){0, 0, TRACE_WIDTH, TRACE_HEIGHT}, line, 2);
    fill(context, (Box){1, 1, TRACE_WIDTH - 2, TRACE_HEIGHT - 2}, surface, 1);
    fill(context, (Box){16, 40, TRACE_WIDTH - 32, 1}, line, 0);
    fill(context, (Box){16, 218, TRACE_WIDTH - 32, 1}, line, 0);
    COLORREF highlight = view->warning ? accent : RGB(0x73, 0xf2, 0xd0);
    fill(context, (Box){18, 16, 10, 10}, highlight, 5);
    for (unsigned row = 0; row < TRACE_ROWS; ++row) {
        int top = row == 0 ? 6 : row == 7 ? 222 : 43 + ((int)row - 1) * 29;
        RECT box = {row == 0 ? 40 : 18, top, TRACE_WIDTH - 14, top + 29};
        UINT flags = DT_LEFT | DT_VCENTER | DT_SINGLELINE | DT_NOPREFIX | DT_END_ELLIPSIS;
        SelectObject(context, row ? normal : strong);
        if (*labels[row]) {
            SetTextColor(context, row == 4 || row == 5 ? RGB(0xff, 0xd5, 0x80) : RGB(0x9b, 0xbe, 0xff));
            DrawTextW(context, labels[row], -1, &box, flags);
            box.left = 112;
        }
        SetTextColor(context, !row ? highlight : row == 7 ? muted : ink);
        DrawTextW(context, view->rows[row], -1, &box, flags);
    }
    RestoreDC(context, saved);
}

/* .module (unselected): 1px dashed #edecf3 at alpha 0x8c. draw_rect_outline has no dash pattern, so the
   edges are stroked as short segments. */
static void dashed_edge(const vise_draw_api_v1 *draw, float x1, float y1, float x2, float y2,
                        float dash, float gap, float thickness)
{
    float length = fabsf(x2 - x1) + fabsf(y2 - y1);
    float dx = x2 != x1 ? (x2 > x1 ? 1 : -1) : 0, dy = y2 != y1 ? (y2 > y1 ? 1 : -1) : 0;
    for (float at = 0; at < length; at += dash + gap) {
        float end = at + dash < length ? at + dash : length;
        draw->draw_line(draw->ctx, x1 + dx * at, y1 + dy * at, x1 + dx * end, y1 + dy * end,
                        0xed / 255.0f, 0xec / 255.0f, 0xf3 / 255.0f, 0.55f, thickness);
    }
}

void panel_selection(const vise_draw_api_v1 *draw, const Geometry *geometry, const EditorView *view)
{
    if (!draw->draw_rect_outline || !draw->draw_rect)
        return;
    float size = fmaxf(1, geometry->height / 1080);
    float dash = 6 * size, gap = 4 * size, thin = 1 * size, rounding = 4 * size;
    for (int group = 0; group <= GROUP_COUNT; ++group) {
        Box box = group==GROUP_COUNT ? geometry->police_radio : geometry->groups[group];
        if (box.width <= 0)
            continue;
        if (group != (view->group==DISPATCHES && view->police_radio ? GROUP_COUNT : view->group)) {
            if (!draw->draw_line)
                continue;
            dashed_edge(draw, box.left, box.top, box.left + box.width, box.top, dash, gap, thin);
            dashed_edge(draw, box.left + box.width, box.top, box.left + box.width, box.top + box.height, dash, gap, thin);
            dashed_edge(draw, box.left + box.width, box.top + box.height, box.left, box.top + box.height, dash, gap, thin);
            dashed_edge(draw, box.left, box.top + box.height, box.left, box.top, dash, gap, thin);
            continue;
        }
        /* .module[aria-selected=true]: 1px solid --select with a 1px #24232f halo. */
        draw->draw_rect_outline(draw->ctx, box.left - size, box.top - size, box.width + 2 * size,
                                box.height + 2 * size, 0x24 / 255.0f, 0x23 / 255.0f, 0x2f / 255.0f, 1,
                                rounding + size, thin);
        draw->draw_rect_outline(draw->ctx, box.left, box.top, box.width, box.height,
                                0xf7 / 255.0f, 0xda / 255.0f, 0xfa / 255.0f, 1, rounding, thin);
        /* Scale handle: #f7dafa square inside a #333141 edge, echoing the editor's resize handle. */
        for (int corner = 0; corner < 4; ++corner) {
            float left = box.left + ((corner & 1) ? box.width : 0);
            float top = box.top + ((corner & 2) ? box.height : 0);
            draw->draw_rect(draw->ctx, left - 6 * size, top - 6 * size, 12 * size, 12 * size,
                            0x33 / 255.0f, 0x31 / 255.0f, 0x41 / 255.0f, 1, 3 * size);
            draw->draw_rect(draw->ctx, left - 4.5f * size, top - 4.5f * size, 9 * size, 9 * size,
                            0xf7 / 255.0f, 0xda / 255.0f, 0xfa / 255.0f, 1, 1.5f * size);
        }
    }
}

void panel_cursor(const vise_draw_api_v1 *draw, const EditorView *view)
{
    if (!view->cursor || !draw->draw_line)
        return;
    float horizontal = view->mouse_x, vertical = view->mouse_y;
    for (int pass = 0; pass < 2; ++pass) {
        float ink_value = pass ? 1 : 0;
        float width = pass ? 2 : 4;
        draw->draw_line(draw->ctx, horizontal - 8, vertical, horizontal + 8, vertical,
                        ink_value, ink_value, ink_value, 1, width);
        draw->draw_line(draw->ctx, horizontal, vertical - 8, horizontal, vertical + 8,
                        ink_value, ink_value, ink_value, 1, width);
    }
}
