#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <wchar.h>
#include "panel.h"
#include "police_dw.h"
#include "police_filter.h"
#include "police_unit.h"
#include "police_density.h"

typedef struct {
    uint32_t size;
    void *ctx;
    void (*widget_functions[20])(void);
    uint32_t (VISE_CALL *create)(void *, uint32_t, uint32_t);
    int (VISE_CALL *update)(void *, uint32_t, const uint8_t *, size_t, uint32_t);
    int (VISE_CALL *draw)(void *, uint32_t, float, float, float, float, float, float, float, float);
    void (VISE_CALL *destroy)(void *, uint32_t);
} CanvasBridge;

typedef int (VISE_CALL *GetBridge)(void *, uint32_t);
_Static_assert(offsetof(CanvasBridge, create) == 176 && sizeof(CanvasBridge) == 208,
               "Unexpected VISE x64 canvas bridge layout");

static CanvasBridge bridge;
/* ReadingBand metrics of one wrapped lyric block, measured during rasterisation. */
typedef struct {
    int top, block_h, line_h, lines;
} LyricBand;

typedef struct {
    uint32_t canvas;
    uint32_t color;
    bool speakers;
    Caption rendered;
    int width, height;
    float raster;
    LyricBand bands[2];
    int band_count;
    bool right_aligned;
} Layer;

static Layer layers[LANE_COUNT];
typedef struct {
    float value, velocity, target;
    uint64_t updated;
    bool ready;
} Spring;
typedef struct {
    uint64_t id, entered, last_seen, moved, exit_at;
    float alpha, offset, origin, target, progress, exit_progress, exit_alpha;
    int swap; /* 0 idle, 1 bodyOut 60 ms, 2 bodyIn 120/140 ms OutCubic */
    uint64_t swap_at;
    float swap_level, swap_dx, swap_dx0;
    int enter_ms;
    bool pending_role;
    bool exiting;
    Spring spring;
} DispatchRow;

static DispatchRow rows[DISPATCH_ROWS];
typedef struct {
    HDC dc;
    HBITMAP bmp;
    HGDIOBJ old;
    uint32_t *mask;
    uint8_t *rgba;
    int w, h;
    uint32_t canvas;
    char key[MAX_TEXT];
    uint64_t start;
} Ticker;
static Ticker tickers[DISPATCH_ROWS];
static void ticker_release(Ticker *ticker);
static float ease_out_cubic(float t);
static float ease_out_quad(float t);
static float spring_step(Spring *spring, float target, uint64_t now);
typedef struct {
    bool seeded;
    uint64_t changed;
} FactCue;
static bool was_animated;
static SRWLOCK lifecycle = SRWLOCK_INIT;
static bool hud_ready;
static SRWLOCK guard = SRWLOCK_INIT;
static Scene current;
static Geometry viewport;
static uint32_t toolbox;
static uint32_t monitor;
static TraceView last_trace;
static PaintTrace receipt;
static unsigned painted;
static EditorView last_view;
static Channel last_channel;
static Style style;
static HDC context;
static HBITMAP bitmap;
static HGDIOBJ old_bitmap, old_font;
static HFONT fonts[9], lyric_cjk[9], lyric_latin[9], lyric_italic[9];
enum { P_HEAD, P_BODY, P_META, P_CAPTION, P_SOURCE, P_BADGE, P_FONT_COUNT };
static const int police_presets[2][P_FONT_COUNT] = {{17,14,12,16,14,11},{18,15,14,17,15,13}};
static const int *police_sizes = police_presets[0];
static unsigned police_mode;
static bool dw_tried, dw_ready, dw_fallback;
static wchar_t dw_paths[2][MAX_PATH];
static int reduce_by = 1;
static HFONT police_cjk[P_FONT_COUNT], police_latin[P_FONT_COUNT];
static HFONT meta_title_font, meta_artist_font, meta_title_latin, meta_artist_latin;
enum { POLICE_W = 512, POLICE_H = 520, POLICE_MAX_SS = 2, POLICE_BW = POLICE_W * POLICE_MAX_SS,
    POLICE_BH = POLICE_H * POLICE_MAX_SS, FACT_COUNT = 14 };
static float police_ss = POLICE_MAX_SS;
static int police_px(int v) { return (int)roundf(v * police_ss); }
static int police_cw = POLICE_BW, police_ch = POLICE_BH;
typedef struct {
    char key, label[48], value[220];
    /* Optional explicit certainty from intel lines `K|label|value|certainty` (e.g. "confirmed").
       Empty when the producer does not supply one; never guessed from display text. */
    char certainty[16];
    uint64_t updated;
    bool valid;
} PoliceFact;
static PoliceFact facts[FACT_COUNT];
static FactCue fact_cues[FACT_COUNT];
/* Deployment chip LayoutShift (unitX / unitY DampedScalar) and arrivalGlow start time. */
static uint64_t chip_glow_at[FACT_COUNT];
static Spring chip_x_motion[FACT_COUNT], chip_y_motion[FACT_COUNT];
/* Deployment FactPresence (PoliceChannelOverlay.qml): 35 ms enter delay, 140 ms OutCubic fade/lift-in,
   90 ms OutQuad fade-out with lift -> -2. An exiting chip keeps its last label and position for the fade. */
typedef struct {
    bool active, shown;
    uint64_t changed;
    float level, lift, from_level, from_lift, exit_level, exit_lift;
    char label[220];
} ChipPresence;
static ChipPresence chip_presence[FACT_COUNT];
static bool status_shown;
static uint64_t status_last_ms;
static HDC pdc;
static HBITMAP pbitmap;
static HGDIOBJ pold_bitmap;
static uint32_t *pmask;
static uint8_t police_rgba[POLICE_BW * POLICE_BH * 4];
static uint32_t status_canvas;
static int status_width, status_height;
static uint32_t status_signature;
static uint64_t status_built_second;
static bool lyric_face, lyric_right;
static const int font_sizes[] = {32, 26, 21, 27, 22, 21, 22, 16, 19};
static uint32_t *mask;
static uint8_t rgba[CANVAS_HEIGHT * CANVAS_WIDTH * 4];
static int mask_top, mask_bottom = CANVAS_HEIGHT;
static int rgba_top, rgba_bottom = CANVAS_HEIGHT;
/* Bands measured by the last hud_rasterize() call; prepare() copies them into its Layer. */
static LyricBand lyric_bands[2];
static int lyric_band_count;
static int content_width, content_height;
static int wrap_width;
static uint32_t foreground = 0xffffff;

static HFONT make_font(const wchar_t *family, int size, bool italic)
{
    return CreateFontW(-size, 0, 0, 0, FW_NORMAL, (BYTE)(italic ? 1 : 0), FALSE, FALSE, DEFAULT_CHARSET,
        OUT_TT_PRECIS, CLIP_DEFAULT_PRECIS, ANTIALIASED_QUALITY, DEFAULT_PITCH, family);
}

static void load_fonts(void)
{
    static bool loaded;
    if (loaded)
        return;
    HMODULE self = NULL;
    if (!GetModuleHandleExW(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS |
            GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT, (LPCWSTR)(const void *)&hud_init, &self))
        return;
    wchar_t path[MAX_PATH];
    DWORD length = GetModuleFileNameW(self, path, MAX_PATH);
    if (!length || length >= MAX_PATH - 64)
        return;
    wchar_t *slash = wcsrchr(path, L'\\');
    if (!slash)
        return;
    slash[1] = 0;
    static const wchar_t *files[] = {
        L"SourceHanSansSC-Regular.otf", L"SourceHanSansSC-Medium.otf",
        L"RobotoCondensed-Regular.ttf", L"RobotoCondensed-Italic.ttf",
        L"RobotoCondensed-Medium.ttf",
    };
    /* Fonts live next to the plugin: <plugins>\ViceWave\fonts\, or <module dir>\fonts\. */
    wchar_t folders[2][MAX_PATH];
    wcscpy(folders[0], path);
    wcscat(folders[0], L"ViceWave\\fonts\\");
    wcscpy(folders[1], path);
    wcscat(folders[1], L"fonts\\");
    for (unsigned folder = 0; folder < 2; ++folder) {
        for (unsigned index = 0; index < sizeof files / sizeof *files; ++index) {
            if (wcslen(folders[folder]) + wcslen(files[index]) >= MAX_PATH)
                continue;
            wchar_t full[MAX_PATH];
            wcscpy(full, folders[folder]);
            wcscat(full, files[index]);
            if (GetFileAttributesW(full) != INVALID_FILE_ATTRIBUTES) {
                AddFontResourceExW(full, FR_PRIVATE, 0);
                if ((index == 1 || index == 4) && !dw_paths[index == 4][0])
                    wcscpy(dw_paths[index == 4], full);
            }
        }
    }
    loaded = true;
}

static void police_create_fonts(float ss);
static void create_fonts(void)
{
    for (unsigned index = 0; index < 9; ++index) {
        fonts[index] = make_font(L"Microsoft YaHei UI", font_sizes[index], false);
        lyric_cjk[index] = make_font(L"思源黑体", font_sizes[index], false);
        lyric_latin[index] = make_font(L"Roboto Condensed", font_sizes[index], false);
        lyric_italic[index] = make_font(L"Roboto Condensed", font_sizes[index], true);
    }
    if (!meta_title_font)
        meta_title_font = make_font(L"思源黑体 Medium", 23, false);
    if (!meta_artist_font)
        meta_artist_font = make_font(L"思源黑体", 17, false);
    /* RadioLyricsOverlay.qml: songTitle uses the Medium face, songArtist the lyric face; both switch to
       Roboto Condensed when the text has no Han characters. */
    if (!meta_title_latin)
        meta_title_latin = make_font(L"Roboto Condensed Medium", 23, false);
    if (!meta_artist_latin)
        meta_artist_latin = make_font(L"Roboto Condensed", 17, false);
    police_create_fonts(police_ss);
}

static void police_create_fonts(float ss)
{
    for (unsigned index = 0; index < P_FONT_COUNT; ++index) {
        if (police_cjk[index])
            DeleteObject(police_cjk[index]);
        if (police_latin[index])
            DeleteObject(police_latin[index]);
        police_cjk[index] = make_font(L"思源黑体 Medium", (int)roundf(police_sizes[index] * ss), false);
        police_latin[index] = make_font(L"Roboto Condensed Medium", (int)roundf(police_sizes[index] * ss), false);
    }
}

static bool has_cjk(const wchar_t *text)
{
    for (; *text; ++text)
        if (*text >= 0x2E80)
            return true;
    return false;
}

static void simplify_wide(wchar_t *text)
{
    wchar_t buffer[MAX_TEXT + 64];
    int length = (int)wcslen(text);
    if (!length || length >= (int)(sizeof buffer / sizeof *buffer))
        return;
    int mapped = LCMapStringEx(L"zh-CN", LCMAP_SIMPLIFIED_CHINESE, text, length, buffer, length, NULL, NULL, 0);
    if (mapped == length) {
        memcpy(text, buffer, (size_t)length * sizeof *buffer);
        text[length] = 0;
    }
}

/* Subtitles are rasterized at the exact on-screen pixel size (device px) instead of rendering at the
   design size (32 px) and letting the GPU scale the canvas, which was the source of the blur. */
static float text_px_scale = 1.0f;
static HFONT sub_yahei[9], sub_cjk[9], sub_latin[9], sub_italic[9];
static float sub_font_scale = -1.0f;

static void ensure_sub_fonts(void)
{
    if (fabsf(sub_font_scale - text_px_scale) < 0.001f)
        return;
    for (unsigned index = 0; index < 9; ++index) {
        if (sub_yahei[index])
            DeleteObject(sub_yahei[index]);
        if (sub_cjk[index])
            DeleteObject(sub_cjk[index]);
        if (sub_latin[index])
            DeleteObject(sub_latin[index]);
        if (sub_italic[index])
            DeleteObject(sub_italic[index]);
        int size = (int)lroundf(font_sizes[index] * text_px_scale);
        if (size < 6)
            size = 6;
        sub_yahei[index] = make_font(L"Microsoft YaHei UI", size, false);
        sub_cjk[index] = make_font(L"思源黑体", size, false);
        sub_latin[index] = make_font(L"Roboto Condensed", size, false);
        sub_italic[index] = make_font(L"Roboto Condensed", size, true);
    }
    sub_font_scale = text_px_scale;
}

static HFONT draw_font(const wchar_t *text, unsigned font, bool secondary)
{
    ensure_sub_fonts();
    if (!lyric_face)
        return sub_yahei[font];
    if (!has_cjk(text))
        return secondary ? sub_italic[font] : sub_latin[font];
    return sub_cjk[font];
}

static bool create_surface(void)
{
    if (context)
        return true;
    load_fonts();
    BITMAPINFO info = {.bmiHeader = {.biSize = sizeof(BITMAPINFOHEADER), .biWidth = CANVAS_WIDTH,
        .biHeight = -CANVAS_HEIGHT, .biPlanes = 1, .biBitCount = 32, .biCompression = BI_RGB}};
    context = CreateCompatibleDC(NULL);
    if (!context)
        return false;
    bitmap = CreateDIBSection(context, &info, DIB_RGB_COLORS, (void **)&mask, NULL, 0);
    if (!bitmap) {
        DeleteDC(context);
        context = NULL;
        return false;
    }
    old_bitmap = SelectObject(context, bitmap);
    old_font = GetCurrentObject(context, OBJ_FONT);
    SetBkMode(context, TRANSPARENT);
    SetTextColor(context, RGB(255, 255, 255));
    create_fonts();
    return true;
}

/* Wrap a lyric block with the same font and flags draw_line uses and report its line count and line
   height, so ReadingBand never guesses line metrics from pixels. */
static void lyric_metrics(const char *text, unsigned font, bool secondary, int *lines, int *line_h)
{
    *lines = 1;
    *line_h = 0;
    wchar_t wide[MAX_TEXT + 64];
    if (!text[0] || !MultiByteToWideChar(CP_UTF8, MB_ERR_INVALID_CHARS, text, -1, wide, MAX_TEXT + 64))
        return;
    simplify_wide(wide);
    SelectObject(context, draw_font(wide, font, secondary));
    RECT single = {18, 0, wrap_width - 18, 0};
    DrawTextW(context, L"字Ag", -1, &single, DT_CALCRECT | DT_SINGLELINE | DT_NOPREFIX);
    *line_h = single.bottom - single.top;
    if (*line_h <= 0)
        return;
    RECT block = {18, 0, wrap_width - 18, 0};
    UINT flags = (wrap_width == CANVAS_WIDTH ? DT_CENTER : DT_LEFT) | DT_WORDBREAK | DT_NOPREFIX | DT_EDITCONTROL;
    DrawTextW(context, wide, -1, &block, flags | DT_CALCRECT);
    int height = block.bottom - block.top;
    *lines = height > 0 ? (height + *line_h / 2) / *line_h : 1;
    if (*lines < 1)
        *lines = 1;
}

static int draw_line(const char *text, unsigned font, int bottom, int *width, bool measure, bool secondary)
{
    wchar_t line[MAX_TEXT + 64];
    if (!text[0] ||
        !MultiByteToWideChar(CP_UTF8, MB_ERR_INVALID_CHARS, text, -1, line, MAX_TEXT + 64))
        return bottom;
    simplify_wide(line);
    SelectObject(context, draw_font(line, font, secondary));
    UINT flags = (wrap_width == CANVAS_WIDTH ? DT_CENTER : DT_LEFT) | DT_WORDBREAK | DT_NOPREFIX | DT_EDITCONTROL;
    RECT box = {18, 0, wrap_width - 18, 0};
    DrawTextW(context, line, -1, &box, flags | DT_CALCRECT);
    int measured = box.right - box.left;
    if (measured > *width)
        *width = min(measured, wrap_width - 36);
    int top = bottom - box.bottom;
    if (measure)
        return top;
    if (top < 5)
        top = 5;
    box = (RECT){18, top, wrap_width - 18, bottom};
    if (lyric_face && lyric_right && wrap_width == 512)
        flags |= DT_RIGHT;
    DrawTextW(context, line, -1, &box, flags | DT_END_ELLIPSIS);
    return top;
}

static void composite(int top, int bottom, SIZE prefix, int secondary_start, int intel_start,
                      enum Category kind, unsigned char role)
{
    const uint8_t npc_label[] = {247, 230, 165}, police_label[] = {143, 184, 255};
    const uint8_t dispatch_label[] = {255, 232, 194}, air_label[] = {140, 227, 234};
    const uint8_t radio_label[] = {243, 141, 189}, intel_ink[] = {196, 196, 196};
    const uint8_t main[] = {(uint8_t)(foreground >> 16), (uint8_t)(foreground >> 8), (uint8_t)foreground};
    const uint8_t muted[] = {229, 229, 229};
    const uint8_t *label = role == 1 ? dispatch_label : role == 2 ? police_label :
        role == 3 || role == 4 ? air_label :
        kind == NPC ? npc_label :
        kind == OFFICER || kind == OFFICER_RADIO ? police_label :
        kind == CENTRAL ? dispatch_label : kind == HELI || kind == AVIATION ? air_label :
        kind == RADIO ? radio_label : npc_label;
    GdiFlush();
    memset(rgba, 0, sizeof rgba);
    rgba_top = 0;
    rgba_bottom = CANVAS_HEIGHT;
    int row_start = max(4, top - 6);
    int row_end = min(CANVAS_HEIGHT - 2, bottom + 6);
    int col_start = 4, col_end = CANVAS_WIDTH - 4;
    if (content_width <= 0 || row_start >= row_end) {
        rgba_top = rgba_bottom = 0;
        return;
    }
    if (wrap_width == CANVAS_WIDTH) {
        int half = content_width / 2 + 24;
        col_start = max(4, CANVAS_WIDTH / 2 - half);
        col_end = min(CANVAS_WIDTH - 4, CANVAS_WIDTH / 2 + half);
    } else {
        col_end = min(CANVAS_WIDTH - 4, min(wrap_width, 18 + content_width + 24));
    }
    int label_end = min(top + prefix.cy, secondary_start);
    int label_left = CANVAS_WIDTH;
    for (int row = row_start; row < row_end; ++row) {
        int base = row * CANVAS_WIDTH;
        for (int col = col_start; col < col_end; ++col) {
            int pos = base + col;
            unsigned coverage = mask[pos] & 255;
            if (!coverage)
                continue;
            if (row >= top && row < label_end && col < label_left)
                label_left = col;
            /* Smooth two-ring black outline (inner ring stronger, outer ring faint) so the halo keeps
               the glyph's antialiasing instead of turning into a hard jagged silhouette. */
            for (int dy = -2; dy <= 2; ++dy) {
                for (int dx = -2; dx <= 2; ++dx) {
                    int distance = dx * dx + dy * dy;
                    if (!distance || distance > 8)
                        continue;
                    int target = pos + dy * CANVAS_WIDTH + dx;
                    int target_col = col + dx;
                    if (target < 0 || target >= CANVAS_WIDTH * CANVAS_HEIGHT ||
                        target_col < 4 || target_col >= CANVAS_WIDTH - 4)
                        continue;
                    uint8_t *alpha = &rgba[target * 4 + 3];
                    unsigned shadow = distance <= 2 ? coverage * 72 / 100 : coverage * 16 / 100;
                    if (*alpha < shadow)
                        *alpha = (uint8_t)shadow;
                }
            }
        }
    }
    for (int row = row_start; row < row_end; ++row) {
        int base = row * CANVAS_WIDTH;
        for (int col = col_start; col < col_end; ++col) {
            int pos = base + col;
            unsigned raw = mask[pos] & 255;
            if (!raw)
                continue;
            const uint8_t *tint = row >= intel_start ? intel_ink :
                row >= secondary_start ? muted :
                row >= top && row < label_end && col < label_left + prefix.cx - 2 ? label : main;
            /* Soft gamma instead of a hard threshold: the main (bright) line gets a fuller white core,
               secondary lines keep the gentle curve. Antialiasing gradient stays intact either way. */
            bool primary = tint == main || tint == label;
            unsigned coverage = primary
                ? (unsigned)(255.0f * powf((float)raw / 255.0f, 0.64f) * 1.05f + 0.5f)
                : (unsigned)(255.0f * powf((float)raw / 255.0f, 0.82f) + 0.5f);
            if (coverage > 255)
                coverage = 255;
            uint8_t *pixel = rgba + 4 * pos;
            unsigned alpha = coverage + (255 - coverage) * pixel[3] / 255;
            for (unsigned channel = 0; channel < 3; ++channel)
                pixel[channel] = (uint8_t)(tint[channel] * coverage / alpha);
            pixel[3] = (uint8_t)alpha;
        }
    }
}

/* ---------------------------------------------------------------------------
 * GameSub-style police HUD: status panel and caption plates.
 * Design units are 1080p pixels; the surface is rasterized with the same
 * Source Han Sans SC Medium / Roboto Condensed Medium faces GameSub uses.
 * ------------------------------------------------------------------------- */
static bool create_police_surface(void)
{
    if (pdc)
        return true;
    if (!create_surface())
        return false;
    BITMAPINFO info = {.bmiHeader = {.biSize = sizeof(BITMAPINFOHEADER), .biWidth = (LONG)police_cw,
        .biHeight = -(LONG)police_ch, .biPlanes = 1, .biBitCount = 32, .biCompression = BI_RGB}};
    pdc = CreateCompatibleDC(NULL);
    if (!pdc)
        return false;
    pbitmap = CreateDIBSection(pdc, &info, DIB_RGB_COLORS, (void **)&pmask, NULL, 0);
    if (!pbitmap) {
        DeleteDC(pdc);
        pdc = NULL;
        return false;
    }
    pold_bitmap = SelectObject(pdc, pbitmap);
    SetBkMode(pdc, TRANSPARENT);
    SetTextColor(pdc, RGB(255, 255, 255));
    return true;
}

/* Render the police surfaces at device pixels: scale 1 (1:1, crisp) on 1080p, 2 (supersampled) on
   larger resolutions where the panel is drawn bigger than its design size. */
static bool police_set_scale(float ss, unsigned requested, bool large)
{
    if (!create_surface()) return false;
    if (requested == 2 && !dw_tried) {
        dw_ready = police_dw_open(dw_paths[0], dw_paths[1]) != 0;
        dw_tried = true;
    }
    unsigned mode = requested == 2 && !dw_ready ? 0 : requested;

    /* A 2048x1152 HUD on a 1080p capture used to bypass the CPU filter.
       Keep 2x sampling but always upload a 512x520 police surface in this mode. */
    int reduction = mode == 1 ? 2 : 1;
    if (ss == police_ss && police_mode == mode && reduce_by == reduction &&
        police_sizes == police_presets[large] && pdc)
        return true;
    police_mode = mode;
    police_sizes = police_presets[large];
    reduce_by = reduction;
    police_ss = ss;
    police_cw = police_px(POLICE_W);
    police_ch = police_px(POLICE_H);
    if (pdc) {
        SelectObject(pdc, pold_bitmap);
        DeleteObject(pbitmap);
        DeleteDC(pdc);
        pdc = NULL;
        pbitmap = NULL;
    }
    for (unsigned slot=0;slot<DISPATCH_ROWS;++slot)
        ticker_release(tickers+slot);
    police_create_fonts(ss);
    if (status_canvas && bridge.destroy)
        bridge.destroy(bridge.ctx, status_canvas);
    status_canvas = 0;
    status_signature = 0;
    for (unsigned slot = 0; slot < DISPATCH_ROWS; ++slot) {
        Layer *layer = layers + DISPATCH + slot;
        if (layer->canvas && bridge.destroy)
            bridge.destroy(bridge.ctx, layer->canvas);
        *layer = (Layer){0};
    }
    return create_police_surface();
}

static bool has_cjk_utf8(const char *text)
{
    for (const unsigned char *p = (const unsigned char *)text; *p; ++p)
        if (*p >= 0xE0)
            return true;
    return false;
}

static int police_clip_w, police_clip_h;

static void police_begin(void)
{
    memset(pmask, 0, (size_t)police_cw * police_ch * sizeof *pmask);
    memset(police_rgba, 0, sizeof police_rgba);
    police_clip_w = police_clip_h = 0;
}

/* statusCard.clip: content is clipped to the animated card frame (PoliceChannelOverlay.qml),
   never scaled. Bounds are in design pixels; 0 disables that axis. */
static bool police_clipped(int col, int row)
{
    return (police_clip_w > 0 && col >= police_clip_w * police_ss) ||
           (police_clip_h > 0 && row >= police_clip_h * police_ss);
}

static HFONT police_face(const wchar_t *text, unsigned kind)
{
    return has_cjk(text) ? police_cjk[kind] : police_latin[kind];
}

static bool police_run(const wchar_t *text, unsigned kind, SIZE *size, uint32_t *dst,
                       int width, int height, int x, int y)
{
    if (police_mode != 2) return false;
    if (police_dw_run(text, has_cjk(text), police_px(police_sizes[kind]), size,
                      dst, width, height, x, y)) return true;
    if (!has_cjk(text) && text[0] >= 0x2000 &&
        police_dw_run(text, 1, police_px(police_sizes[kind]), size,
                      dst,width,height,x,y)) return true;
    dw_fallback = true;
    return false;
}

static int police_measure(const char *utf8, unsigned kind, int *height)
{
    wchar_t text[512];
    if (height)
        *height = 0;
    if (!utf8 || !utf8[0] || !pdc || !MultiByteToWideChar(CP_UTF8, 0, utf8, -1, text, 512))
        return 0;
    simplify_wide(text);
    SIZE size = {0};
    /* plate_split probes repeated prefixes every tick. Cache the measured
       extent, never borrowed text pointers or face handles. */
    typedef struct { wchar_t key[512]; unsigned kind, mode, px; SIZE size; } Measure;
    static Measure cache[256];
    unsigned hash = kind, px = (unsigned)police_px(police_sizes[kind]);
    for (const wchar_t *p=text; *p; ++p) hash = (hash ^ *p) * 16777619u;
    Measure *m = cache + (hash & 255);
    if (m->mode == police_mode && m->kind == kind && m->px == px && !wcscmp(m->key,text)) {
        size = m->size;
    } else {
        if (!police_run(text, kind, &size, NULL, 0,0,0,0)) {
            SelectObject(pdc, police_face(text, kind));
            GetTextExtentPoint32W(pdc, text, (int)wcslen(text), &size);
        }
        if (size.cx > 0) {
            wcscpy(m->key,text);
            m->kind=kind;
            m->mode=police_mode;
            m->px=px;
            m->size=size;
        }
    }
    if (height)
        *height = (size.cy + police_ss / 2) / police_ss;
    return (size.cx + police_ss / 2) / police_ss;
}

static uint32_t card_text_tint=0xffffff;
static void police_text(int x, int y, const char *utf8, unsigned kind, const uint8_t *rgb)
{
    uint8_t tinted[3];
    if(card_text_tint!=0xffffff && rgb[0]==rgb[1] && rgb[1]==rgb[2]){
        for(int k=0;k<3;k++)tinted[k]=(uint8_t)((rgb[k]*((card_text_tint>>(16-k*8))&255)+127)/255);
        rgb=tinted;
    }
    wchar_t text[512];
    if (!utf8 || !utf8[0] || !MultiByteToWideChar(CP_UTF8, 0, utf8, -1, text, 512))
        return;
    simplify_wide(text);
    SIZE size = {0};
    int px = police_px(x), py = police_px(y);
    int pad = police_px(1);
    if (px < 0)
        px = 0;
    if (py < 0)
        py = 0;
    bool direct = police_run(text, kind, &size, pmask, police_cw, police_ch, px, py);
    if (!direct) {
        SelectObject(pdc, police_face(text, kind));
        GetTextExtentPoint32W(pdc, text, (int)wcslen(text), &size);
    }
    if (size.cx > police_cw - px - pad)
        size.cx = police_cw - px - pad;
    if (size.cx <= 0 || py >= police_ch - pad)
        return;
    if (size.cy > police_ch - pad - py)
        size.cy = police_ch - pad - py;
    RECT box = {px, py, px + size.cx + pad, py + size.cy + pad};
    if (!direct) {
        DrawTextW(pdc, text, -1, &box, DT_LEFT | DT_TOP | DT_SINGLELINE | DT_NOPREFIX);
        GdiFlush();
    }
    for (int row = py; row < py + size.cy + pad && row < police_ch; ++row) {
        for (int col = px; col < px + size.cx + pad && col < police_cw; ++col) {
            int pos = row * police_cw + col;
            unsigned coverage = pmask[pos] & 255;
            if (direct && coverage)
                coverage += (coverage * (255 - coverage) + 255) / 510;
            pmask[pos] = 0;
            if (!coverage || police_clipped(col, row))
                continue;
            int offset = pos * 4;
            if (coverage >= police_rgba[offset + 3]) {
                police_rgba[offset] = rgb[0];
                police_rgba[offset + 1] = rgb[1];
                police_rgba[offset + 2] = rgb[2];
                police_rgba[offset + 3] = (uint8_t)coverage;
            }
        }
    }
}

static void police_fill(int x, int y, int width, int height, const uint8_t *rgb, float alpha)
{
    width = police_px(x + width) - police_px(x);
    height = police_px(y + height) - police_px(y);
    x = police_px(x);
    y = police_px(y);
    if (x < 0) {
        width += x;
        x = 0;
    }
    if (y < 0) {
        height += y;
        y = 0;
    }
    if (x + width > police_cw)
        width = police_cw - x;
    if (y + height > police_ch)
        height = police_ch - y;
    if (width <= 0 || height <= 0)
        return;
    unsigned source = (unsigned)(alpha * 255);
    for (int row = y; row < y + height; ++row) {
        for (int col = x; col < x + width; ++col) {
            if ((police_clip_w > 0 || police_clip_h > 0) && police_clipped(col, row))
                continue;
            uint8_t *pixel = police_rgba + (row * police_cw + col) * 4;
            unsigned under = pixel[3];
            unsigned over = source + under * (255 - source) / 255;
            if (!over)
                continue;
            pixel[0] = (uint8_t)((rgb[0] * source + pixel[0] * under * (255 - source) / 255) / over);
            pixel[1] = (uint8_t)((rgb[1] * source + pixel[1] * under * (255 - source) / 255) / over);
            pixel[2] = (uint8_t)((rgb[2] * source + pixel[2] * under * (255 - source) / 255) / over);
            pixel[3] = (uint8_t)over;
        }
    }
}

typedef struct {
    int width, height;
    int badge_x, badge_y, badge_w, badge_h;
    int primary_x, primary_y;
    int source_x, source_y;
    bool has_source;
    unsigned role;
    char label[24];
    char primary[MAX_TEXT], source[MAX_TEXT];
    int primary_lines, source_lines;
    char primary_lines_text[4][MAX_TEXT], source_lines_text[2][MAX_TEXT];
    bool ticker; /* DispatchTicker: primary is one clipped line that scrolls when it overflows. */
    int ticker_overflow, ticker_box;
    uint8_t ink[3];
    uint32_t text_rgb;
} PlateLayout;

typedef struct {
    char primary[MAX_TEXT], source[MAX_TEXT], label[24];
    bool has_source;
    unsigned role, language;
} PlateKey;

static PlateLayout plate_saved[DISPATCH_ROWS];
static PlateKey plate_keys[DISPATCH_ROWS];
static PlateLayout plate_pending[DISPATCH_ROWS];

static void plate_render_upload(unsigned lane, const PlateLayout *plate);

static void commit_plate(unsigned slot, const PlateLayout *plate, unsigned language, unsigned lane)
{
    PlateKey *key = plate_keys + slot;
    plate_saved[slot] = *plate;
    plate_render_upload(lane, plate);
    snprintf(key->primary, sizeof key->primary, "%s", plate->primary);
    snprintf(key->source, sizeof key->source, "%s", plate->source);
    snprintf(key->label, sizeof key->label, "%s", plate->label);
    key->has_source = plate->has_source;
    key->role = plate->role;
    key->language = language;
}

static unsigned police_role(unsigned char role, enum Category kind)
{
    if (role >= 1 && role <= 4)
        return role;
    if (kind == CENTRAL)
        return 1;
    if (kind == OFFICER || kind == OFFICER_RADIO)
        return 2;
    if (kind == HELI)
        return 5;
    if (kind == AVIATION)
        return 3;
    return 0;
}

static const char *police_role_name(unsigned role, bool english)
{
    static const char *names[] = {"警员", "调度中心", "警员", "空中支援", "军方", "空中支援"};
    static const char *names_en[] = {"Officer", "Dispatch", "Officer", "Air Support", "Military", "Air Support"};
    if (role > 5)
        role = 0;
    return english ? names_en[role] : names[role];
}

static void police_role_ink(unsigned role, uint8_t *rgb)
{
    static const uint8_t inks[6][3] = {
        {190, 196, 202}, {233, 224, 198}, {145, 182, 223},
        {127, 199, 208}, {175, 196, 155}, {150, 206, 219}};
    if (role > 5)
        role = 0;
    rgb[0] = inks[role][0];
    rgb[1] = inks[role][1];
    rgb[2] = inks[role][2];
}

static int plate_split(const char *text, unsigned kind, int limit, char lines[][MAX_TEXT], int max_lines)
{
    int count = 0;
    const char *cursor = text;
    while (*cursor && count < max_lines) {
        const char *begin = cursor;
        int used = 0;
        while (*cursor) {
            int length = 1;
            unsigned char lead = (unsigned char)*cursor;
            if (lead >= 0xF0)
                length = 4;
            else if (lead >= 0xE0)
                length = 3;
            else if (lead >= 0xC0)
                length = 2;
            if (used + length >= MAX_TEXT - 1)
                break;
            char probe[MAX_TEXT];
            memcpy(probe, begin, (size_t)(used + length));
            probe[used + length] = 0;
            if (used > 0 && police_measure(probe, kind, NULL) > limit)
                break;
            used += length;
            cursor += length;
        }
        if (!used)
            break;
        memcpy(lines[count], begin, (size_t)used);
        lines[count][used] = 0;
        ++count;
    }
    return count;
}

/* DispatchTicker.singleLine: collapse CR/LF into spaces so one clipped line never grows new rows. */
static void ticker_single_line(char *dst, size_t size, const char *src)
{
    size_t used = 0;
    if (!size)
        return;
    for (const char *p = src; p && *p && used + 1 < size; ++p)
        dst[used++] = (*p == '\r' || *p == '\n') ? ' ' : *p;
    dst[used] = 0;
}

static bool plate_layout(Caption *caption, const Channel *channel, PlateLayout *out)
{
    const char *main = caption->language == ORIGINAL || !caption->zh[0] ? caption->original : caption->zh;
    if (!main[0])
        main = caption->zh;
    if (!main[0])
        return false;
    memset(out, 0, sizeof *out);
    snprintf(out->primary, sizeof out->primary, "%s", main);
    out->role = police_role(caption->role, caption->kind);
    bool english = !has_cjk_utf8(main);
    snprintf(out->label, sizeof out->label, "%s", police_role_name(out->role, english));
    police_role_ink(out->role, out->ink);
    if (channel->language == BILINGUAL && caption->zh[0] && caption->original[0] &&
        strcmp(caption->zh, caption->original) != 0 && strcmp(main, caption->original) != 0)
        snprintf(out->source, sizeof out->source, "%s", caption->original);
    out->has_source = out->source[0] != 0;
    int primary_h = 0, source_h = 0;
    police_measure("国", P_CAPTION, &primary_h);
    police_measure("国", P_SOURCE, &source_h);
    int badge_text_h = 0;
    int badge_text_w = police_measure(out->label, P_BADGE, &badge_text_h);
    /* 12px left padding + badge reserve + 9px gap + 13px right padding */
    int reserve = max(police_measure("调度中心", P_BADGE, NULL), police_measure("空中支援", P_BADGE, NULL)) + 24;
    if (reserve < 16 + badge_text_w + 8)
        reserve = 16 + badge_text_w + 8;
    out->badge_w = 16 + badge_text_w + 8;
    out->badge_h = max(12, badge_text_h) + 8;
    int max_text = 500 - reserve - 34;
    if (max_text < 140)
        max_text = 140;
    /* DispatchTicker (PoliceChannelOverlay.qml): the primary caption is a single clipped line;
       when it is wider than the text column it scrolls instead of wrapping. */
    out->ticker_box = max_text;
    char single[MAX_TEXT];
    ticker_single_line(single, sizeof single, out->primary);
    int full_primary_w = police_measure(single, P_CAPTION, NULL);
    out->ticker = full_primary_w > max_text;
    if (out->ticker) {
        out->ticker_overflow = full_primary_w - max_text;
        out->primary_lines = 1;
        snprintf(out->primary_lines_text[0], MAX_TEXT, "%s", single);
    } else
        out->primary_lines = plate_split(out->primary, P_CAPTION, max_text, out->primary_lines_text, 4);
    if (!out->primary_lines) {
        snprintf(out->primary_lines_text[0], MAX_TEXT, "%s", out->primary);
        out->primary_lines = 1;
    }
    out->source_lines = out->has_source ?
        plate_split(out->source, P_SOURCE, max_text, out->source_lines_text, 2) : 0;
    int text_w = 0;
    if (out->ticker)
        text_w = max_text;
    for (int index = 0; !out->ticker && index < out->primary_lines; ++index) {
        int width = police_measure(out->primary_lines_text[index], P_CAPTION, NULL);
        if (width > text_w)
            text_w = width;
    }
    for (int index = 0; index < out->source_lines; ++index) {
        int width = police_measure(out->source_lines_text[index], P_SOURCE, NULL);
        if (width > text_w)
            text_w = width;
    }
    int width = text_w + reserve + 34;
    if (width < 300)
        width = 300;
    if (width > 500)
        width = 500;
    if (width > POLICE_W - 4)
        width = POLICE_W - 4;
    out->width = width;
    int body_h = out->primary_lines * primary_h + (out->primary_lines - 1) * 2;
    if (out->has_source)
        body_h += 3 + out->source_lines * source_h + (out->source_lines - 1) * 1;
    int row_h = max(body_h, out->badge_h);
    out->height = row_h + 16;
    out->badge_x = 12 + (reserve - out->badge_w) / 2;
    out->badge_y = (out->height - out->badge_h) / 2;
    out->primary_x = 12 + reserve + 9;
    out->primary_y = 8 + (row_h - body_h) / 2;
    out->source_x = out->primary_x;
    out->source_y = out->primary_y + out->primary_lines * primary_h + (out->primary_lines - 1) * 2 + 3;
    return true;
}

static float glyph_segment(float px, float py, float ax, float ay, float bx, float by)
{
    float dx = bx - ax, dy = by - ay;
    float length = dx * dx + dy * dy;
    float t = length > 0 ? ((px - ax) * dx + (py - ay) * dy) / length : 0;
    t = fmaxf(0, fminf(1, t));
    float ex = ax + dx * t - px, ey = ay + dy * t - py;
    return sqrtf(ex * ex + ey * ey);
}

static bool glyph_stroke(float x, float y, const float *points, int count, bool closed, float half)
{
    int total = closed ? count : count - 1;
    for (int index = 0; index < total; ++index) {
        int a = index * 2, b = ((index + 1) % count) * 2;
        if (glyph_segment(x, y, points[a], points[a + 1], points[b], points[b + 1]) <= half)
            return true;
    }
    return false;
}

static bool glyph_solid(float x, float y, const float *points, int count)
{
    bool inside = false;
    for (int i = 0, j = count - 1; i < count; j = i++) {
        float xi = points[i * 2], yi = points[i * 2 + 1];
        float xj = points[j * 2], yj = points[j * 2 + 1];
        if (((yi > y) != (yj > y)) && (x < (xj - xi) * (y - yi) / (yj - yi) + xi))
            inside = !inside;
    }
    return inside;
}

static bool glyph_dot(float x, float y, float cx, float cy, float radius, bool filled, float half)
{
    float dx = x - cx, dy = y - cy;
    float distance = sqrtf(dx * dx + dy * dy);
    return filled ? distance <= radius : fabsf(distance - radius) <= half;
}

static bool glyph_arc(float x, float y, float cx, float cy, float radius, float from, float to, float half)
{
    float dx = x - cx, dy = y - cy;
    float distance = sqrtf(dx * dx + dy * dy);
    if (fabsf(distance - radius) > half)
        return false;
    float angle = atan2f(dy, dx);
    while (angle < from)
        angle += 6.2831853f;
    return angle <= to;
}

static bool glyph_curve(float x, float y, float x0, float y0, float x1, float y1, float x2, float y2, float half)
{
    float px = x0, py = y0;
    for (int index = 1; index <= 10; ++index) {
        float t = (float)index / 10.0f, rest = 1.0f - t;
        float nx = rest * rest * x0 + 2 * rest * t * x1 + t * t * x2;
        float ny = rest * rest * y0 + 2 * rest * t * y1 + t * t * y2;
        if (glyph_segment(x, y, px, py, nx, ny) <= half)
            return true;
        px = nx;
        py = ny;
    }
    return false;
}

enum {
    G_NONE = 0, G_EYE, G_EYE_LOST, G_SEARCH, G_REPORTED, G_SUSPECTED, G_BAR,
    G_CAR, G_FOOT, G_BOAT, G_AIRCRAFT, G_PIN, G_SHIRT,
    G_HEAD, G_BADGE, G_MAST, G_SHIELD, G_HELI, G_BARS, G_REGAINED
};

static void glyph_native(int glyph, int *width, int *height)
{
    switch (glyph) {
    case G_EYE: case G_EYE_LOST: case G_REGAINED: case G_SEARCH: case G_REPORTED: case G_SUSPECTED: case G_BAR:
        *width = 18;
        *height = 18;
        break;
    case G_SHIRT:
        *width = 18;
        *height = 14;
        break;
    case G_CAR: case G_FOOT: case G_BOAT: case G_AIRCRAFT: case G_PIN:
        *width = 14;
        *height = 14;
        break;
    default:
        *width = 12;
        *height = 12;
        break;
    }
}

static bool glyph_inside(int glyph, float x, float y)
{
    switch (glyph) {
    case G_EYE:
        return glyph_curve(x, y, 1.5f, 9.0f, 9.0f, 2.2f, 16.5f, 9.0f, 0.875f) ||
            glyph_curve(x, y, 16.5f, 9.0f, 9.0f, 15.8f, 1.5f, 9.0f, 0.875f) ||
            glyph_dot(x, y, 9.0f, 9.0f, 3.1f, true, 0);
    case G_EYE_LOST:
        return glyph_curve(x, y, 2.0f, 9.0f, 9.0f, 3.0f, 16.0f, 9.0f, 0.875f) ||
            glyph_curve(x, y, 16.0f, 9.0f, 9.0f, 15.0f, 2.0f, 9.0f, 0.875f) ||
            glyph_dot(x, y, 9.0f, 9.0f, 2.3f, false, 0.875f) ||
            glyph_segment(x, y, 2.5f, 15.5f, 15.5f, 2.5f) <= 1.0f;
    case G_REGAINED:
        /* visualIconState "regained": locked eye + 5.4 px ring, lineWidth 1.15. */
        return glyph_curve(x, y, 1.5f, 9.0f, 9.0f, 2.2f, 16.5f, 9.0f, 0.875f) ||
            glyph_curve(x, y, 16.5f, 9.0f, 9.0f, 15.8f, 1.5f, 9.0f, 0.875f) ||
            glyph_dot(x, y, 9.0f, 9.0f, 3.1f, true, 0) ||
            glyph_dot(x, y, 9.0f, 9.0f, 5.4f, false, 0.575f);
    case G_SEARCH:
        return glyph_arc(x, y, 9.0f, 9.0f, 6.2f, -2.356f, 1.414f, 0.875f) ||
            glyph_dot(x, y, 9.0f, 9.0f, 2.0f, true, 0);
    case G_REPORTED: {
        static const float frame[] = {2, 3, 16, 3, 16, 15, 2, 15};
        static const float first[] = {5, 6, 13, 6};
        static const float second[] = {5, 10, 11, 10};
        return glyph_stroke(x, y, frame, 4, true, 0.875f) || glyph_stroke(x, y, first, 2, false, 0.875f) ||
            glyph_stroke(x, y, second, 2, false, 0.875f);
    }
    case G_SUSPECTED: {
        static const float diamond[] = {9, 2, 16, 9, 9, 16, 2, 9};
        return glyph_stroke(x, y, diamond, 4, true, 0.875f) || glyph_dot(x, y, 9.0f, 9.0f, 1.8f, true, 0);
    }
    case G_BAR:
        return glyph_segment(x, y, 3.0f, 9.0f, 15.0f, 9.0f) <= 1.1f;
    case G_CAR: {
        static const float body[] = {2, 9.5f, 2, 7.2f, 4.2f, 4.4f, 9.8f, 4.4f, 12, 7.2f, 12, 9.5f};
        return glyph_stroke(x, y, body, 6, true, 0.675f) || glyph_dot(x, y, 4.3f, 10.6f, 1.3f, true, 0) ||
            glyph_dot(x, y, 9.7f, 10.6f, 1.3f, true, 0);
    }
    case G_FOOT: {
        static const float leg[] = {7, 5.4f, 6.2f, 9.5f, 4.2f, 12.6f};
        static const float shin[] = {6.5f, 9.2f, 9.5f, 12.6f};
        static const float arm[] = {4.5f, 7.2f, 9.5f, 7.6f};
        return glyph_dot(x, y, 7.0f, 3.2f, 1.8f, true, 0) || glyph_stroke(x, y, leg, 3, false, 0.675f) ||
            glyph_stroke(x, y, shin, 2, false, 0.675f) || glyph_stroke(x, y, arm, 2, false, 0.675f);
    }
    case G_BOAT: {
        static const float hull[] = {2, 9.5f, 12, 9.5f, 10.4f, 12, 3.6f, 12};
        static const float sail[] = {5, 9.5f, 6.5f, 5.5f, 9.5f, 9.5f};
        return glyph_stroke(x, y, hull, 4, true, 0.675f) || glyph_stroke(x, y, sail, 3, false, 0.675f);
    }
    case G_AIRCRAFT: {
        static const float plane[] = {7, 1.3f, 8.1f, 5.1f, 12.3f, 8.5f, 8.1f, 7.5f, 7.9f, 10.4f, 9.2f, 12,
            7, 11.4f, 4.8f, 12, 6.1f, 10.4f, 5.9f, 7.5f, 1.7f, 8.5f, 5.9f, 5.1f};
        return glyph_stroke(x, y, plane, 12, true, 0.675f);
    }
    case G_PIN: {
        static const float tail[] = {10.3f, 5.5f, 7, 12.2f, 3.7f, 5.5f};
        return glyph_arc(x, y, 7.0f, 5.5f, 3.3f, 3.14159265f, 6.2831853f, 0.675f) ||
            glyph_stroke(x, y, tail, 3, false, 0.675f) || glyph_dot(x, y, 7.0f, 5.5f, 1.15f, true, 0);
    }
    case G_SHIRT: {
        static const float shirt[] = {6, 2, 3, 5, 5, 7, 6, 6, 6, 12, 12, 12, 12, 6, 13, 7, 15, 5, 12, 2};
        return glyph_stroke(x, y, shirt, 10, false, 0.6f) || glyph_curve(x, y, 12, 2, 9, 5, 6, 2, 0.6f);
    }
    case G_HEAD: {
        static const float boom[] = {9.5f, 9.0f, 7.5f, 10.5f, 5.5f, 10.5f};
        static const float left_cup[] = {1.5f, 5.5f, 3.0f, 5.5f, 3.0f, 9.0f, 1.5f, 9.0f};
        static const float right_cup[] = {9.0f, 5.5f, 10.5f, 5.5f, 10.5f, 9.0f, 9.0f, 9.0f};
        float dx = x - 6.0f, dy = y - 5.5f;
        bool band = dy <= 0 && fabsf(sqrtf(dx * dx + dy * dy) - 4.0f) <= 0.75f;
        return band || glyph_stroke(x, y, left_cup, 4, true, 0.7f) || glyph_stroke(x, y, right_cup, 4, true, 0.7f) ||
            glyph_stroke(x, y, boom, 3, false, 0.7f);
    }
    case G_BADGE: {
        static const float frame[] = {3, 4.5f, 9, 4.5f, 9, 10.5f, 3, 10.5f};
        static const float clip[] = {4, 4.5f, 4, 1.5f};
        static const float stripe[] = {5, 6.5f, 7, 6.5f};
        return glyph_stroke(x, y, frame, 4, true, 0.7f) || glyph_stroke(x, y, clip, 2, false, 0.7f) ||
            glyph_stroke(x, y, stripe, 2, false, 0.7f) || (x >= 5 && x <= 7 && y >= 8.5f && y <= 9.5f);
    }
    case G_MAST: {
        static const float mast[] = {1.5f, 3.0f, 10.5f, 3.0f};
        static const float pole[] = {6.0f, 1.5f, 6.0f, 9.0f};
        static const float base[] = {2.0f, 10.5f, 6.0f, 8.5f, 10.0f, 10.5f};
        return glyph_stroke(x, y, mast, 2, false, 0.7f) || glyph_stroke(x, y, pole, 2, false, 0.7f) ||
            glyph_stroke(x, y, base, 3, false, 0.7f);
    }
    case G_SHIELD: {
        static const float shield[] = {1.8f, 2.4f, 10.2f, 2.4f, 10.2f, 6.3f, 6.0f, 10.6f, 1.8f, 6.3f};
        static const float chevron[] = {3.8f, 6.6f, 6.0f, 4.5f, 8.2f, 6.6f};
        return glyph_stroke(x, y, shield, 5, true, 0.7f) || glyph_stroke(x, y, chevron, 3, false, 0.7f);
    }
    case G_HELI: {
        static const float body[] = {6.0f, 1.0f, 7.1f, 4.2f, 10.9f, 7.4f, 10.9f, 8.6f, 7.0f, 7.1f,
            7.0f, 9.3f, 8.4f, 10.6f, 8.4f, 11.1f, 6.0f, 10.5f, 3.6f, 11.1f, 3.6f, 10.6f, 5.0f, 9.3f,
            5.0f, 7.1f, 1.1f, 8.6f, 1.1f, 7.4f, 4.9f, 4.2f};
        return glyph_solid(x, y, body, 16);
    }
    case G_BARS: {
        static const float bar_a[] = {2, 6, 3.5f, 6, 3.5f, 11, 2, 11};
        static const float bar_b[] = {5, 1, 6.5f, 1, 6.5f, 11, 5, 11};
        static const float bar_c[] = {8, 4, 9.5f, 4, 9.5f, 11, 8, 11};
        return glyph_solid(x, y, bar_a, 4) || glyph_solid(x, y, bar_b, 4) || glyph_solid(x, y, bar_c, 4);
    }
    default:
        return false;
    }
}

static void police_pixel(int index, const uint8_t *rgb, float alpha)
{
    if (alpha <= 0 || ((police_clip_w > 0 || police_clip_h > 0) && police_clipped(index % police_cw, index / police_cw)))
        return;
    uint8_t *pixel = police_rgba + index * 4;
    float under = pixel[3] / 255.0f;
    float over = alpha + under * (1 - alpha);
    if (over <= 0)
        return;
    pixel[0] = (uint8_t)((rgb[0] * alpha + pixel[0] * under * (1 - alpha)) / over);
    pixel[1] = (uint8_t)((rgb[1] * alpha + pixel[1] * under * (1 - alpha)) / over);
    pixel[2] = (uint8_t)((rgb[2] * alpha + pixel[2] * under * (1 - alpha)) / over);
    pixel[3] = (uint8_t)(over * 255 + 0.5f);
}

static void glyph_draw(int glyph, int x, int y, int width, int height, const uint8_t *rgb, float alpha)
{
    int native_w = 12, native_h = 12;
    if (glyph <= G_NONE || width <= 0 || height <= 0 || alpha <= 0)
        return;
    glyph_native(glyph, &native_w, &native_h);
    int gx = police_px(x), gy = police_px(y), gw = police_px(width), gh = police_px(height);
    for (int row = gy - 1; row < gy + gh + 1; ++row) {
        if (row < 0 || row >= police_ch)
            continue;
        for (int col = gx - 1; col < gx + gw + 1; ++col) {
            if (col < 0 || col >= police_cw)
                continue;
            float hits = 0;
            for (unsigned sy = 0; sy < 4; ++sy) {
                for (unsigned sx = 0; sx < 4; ++sx) {
                    float local_x = ((float)(col - gx) + (sx + 0.5f) / 4.0f) * native_w / gw;
                    float local_y = ((float)(row - gy) + (sy + 0.5f) / 4.0f) * native_h / gh;
                    if (glyph_inside(glyph, local_x, local_y))
                        hits += 1;
                    /* searching icon: second sweep arc at 0.45 alpha (QML L1798-1801). */
                    else if (glyph == G_SEARCH &&
                             glyph_arc(local_x, local_y, 9.0f, 9.0f, 6.2f, 2.042f, 3.456f, 0.875f))
                        hits += 0.45f;
                }
            }
            if (hits)
                police_pixel(row * police_cw + col, rgb, alpha * (float)hits / 16.0f);
        }
    }
}

static float rounded_box(float px, float py, float half_w, float half_h, float radius)
{
    float qx = fabsf(px) - (half_w - radius), qy = fabsf(py) - (half_h - radius);
    float ox = fmaxf(qx, 0), oy = fmaxf(qy, 0);
    return sqrtf(ox * ox + oy * oy) + fminf(fmaxf(qx, qy), 0) - radius;
}

static void police_box(int x, int y, int width, int height, float radius, const uint8_t *border_rgb, float border_alpha,
    const uint8_t *fill_rgb, float fill_alpha)
{
    if (width <= 0 || height <= 0)
        return;
    float half_w = width / 2.0f, half_h = height / 2.0f;
    int bx = police_px(x), by = police_px(y), bw = police_px(width), bh = police_px(height);
    for (int row = by - 1; row < by + bh + 1; ++row) {
        if (row < 0 || row >= police_ch)
            continue;
        for (int col = bx - 1; col < bx + bw + 1; ++col) {
            if (col < 0 || col >= police_cw)
                continue;
            unsigned border_hits = 0, fill_hits = 0;
            for (unsigned sy = 0; sy < 3; ++sy) {
                for (unsigned sx = 0; sx < 3; ++sx) {
                    float lx = ((float)(col - bx) + (sx + 0.5f) / 3.0f) / police_ss - half_w;
                    float ly = ((float)(row - by) + (sy + 0.5f) / 3.0f) / police_ss - half_h;
                    float distance = rounded_box(lx, ly, half_w, half_h, radius);
                    if (distance <= -1.0f)
                        ++fill_hits;
                    else if (distance <= 0.0f)
                        ++border_hits;
                }
            }
            int index = row * police_cw + col;
            if (fill_hits && fill_alpha > 0)
                police_pixel(index, fill_rgb, fill_alpha * (float)fill_hits / 9.0f);
            if (border_hits && border_alpha > 0)
                police_pixel(index, border_rgb, border_alpha * (float)border_hits / 9.0f);
        }
    }
}

static void police_icon(int x, int y, unsigned role, const uint8_t *rgb)
{
    static const int role_glyphs[] = {G_BARS, G_HEAD, G_BADGE, G_MAST, G_SHIELD, G_HELI};
    glyph_draw(role <= 5 ? role_glyphs[role] : G_BARS, x, y, 12, 12, rgb, 1.0f);
}

static void plate_render(const PlateLayout *plate)
{
    unsigned c=plate->text_rgb; uint8_t white[]={c>>16,c>>8,c},grey[]={white[0]*196/255,white[1]*196/255,white[2]*196/255};
    int badge_text_h = 0, primary_h = 0, source_h = 0;
    police_begin();
    police_measure(plate->label, P_BADGE, &badge_text_h);
    police_measure("国", P_CAPTION, &primary_h);
    police_measure("国", P_SOURCE, &source_h);
    police_icon(plate->badge_x + 4, plate->badge_y + (plate->badge_h - 12) / 2, plate->role, plate->ink);
    police_text(plate->badge_x + 20, plate->badge_y + (plate->badge_h - badge_text_h) / 2,
                plate->label, P_BADGE, plate->ink);
    int y = plate->primary_y;
    /* Scrolling primary text is drawn per frame by ticker_paint; the static canvas skips it. */
    for (int index = 0; !plate->ticker && index < plate->primary_lines; ++index) {
        police_text(plate->primary_x, y, plate->primary_lines_text[index], P_CAPTION, white);
        y += primary_h + 2;
    }
    if (plate->has_source) {
        y = plate->source_y;
        for (int index = 0; index < plate->source_lines; ++index) {
            police_text(plate->source_x, y, plate->source_lines_text[index], P_SOURCE, grey);
            y += source_h + 1;
        }
    }
}

static bool police_upload(uint32_t *canvas, uint8_t *pixels, int w, int h)
{
    if (reduce_by == 2) {
        police_reduce(pixels,w,h);
        w /= 2;
        h /= 2;
    }
    if (!*canvas)
        *canvas = bridge.create(bridge.ctx, (uint32_t)w, (uint32_t)h);
    if (!*canvas) return false;
    if (bridge.update(bridge.ctx,*canvas,pixels,(size_t)w*h*4,(uint32_t)w*4)) return true;
    bridge.destroy(bridge.ctx,*canvas);
    *canvas = 0;
    return false;
}

static void plate_render_upload(unsigned lane, const PlateLayout *plate)
{
    Layer *layer = layers + lane;
    plate_render(plate);
    if (!police_upload(&layer->canvas, police_rgba, police_cw, police_ch))
        return;
    layer->width = plate->width;
    layer->height = plate->height;
}

static void plate_paint(unsigned lane, Box area, float scale, float alpha)
{
    Layer *layer = layers + lane;
    if (alpha <= 0 || !layer->canvas)
        return;
    if (!bridge.draw(bridge.ctx, layer->canvas, area.left, area.top, (float)POLICE_W * scale,
                     (float)POLICE_H * scale, 1, 1, 1, alpha)) {
        bridge.destroy(bridge.ctx, layer->canvas);
        *layer = (Layer){0};
    } else
        painted |= 1u << lane;
}

static void plate_chrome(const vise_draw_api_v1 *draw, Box area, float scale, float alpha, const PlateLayout *plate)
{
    if (!draw->draw_rect || alpha <= 0)
        return;
    float edge = fmaxf(1.0f * scale, 0.5f);
    float radius = 2.0f * scale;
    draw->draw_rect(draw->ctx, area.left, area.top, area.width, area.height, 1, 1, 1, 0.22f * alpha, radius);
    draw->draw_rect(draw->ctx, area.left + edge, area.top + edge, area.width - 2 * edge, area.height - 2 * edge,
                    0.055f, 0.055f, 0.055f, 0.60f * alpha, radius);
    float red = plate->ink[0] / 255.0f, green = plate->ink[1] / 255.0f, blue = plate->ink[2] / 255.0f;
    float rail_width = fmaxf(1, roundf(3.0f * scale));
    float inset_y = fmaxf(1, roundf(2.0f * scale));
    float rail_height = area.height - 2 * inset_y;
    if (rail_height > 0)
        draw->draw_rect(draw->ctx, area.left, area.top + inset_y, rail_width, rail_height,
                        red, green, blue, 0.72f * alpha, fmaxf(scale, 0.5f));
    float badge_x = area.left + plate->badge_x * scale;
    float badge_y = area.top + plate->badge_y * scale;
    float badge_w = plate->badge_w * scale;
    float badge_h = plate->badge_h * scale;
    /* policeCaptionBadge: radius 1, fill tint(channelInk, .07), border 1 tint(channelInk, .30). */
    draw->draw_rect(draw->ctx, badge_x, badge_y, badge_w, badge_h, red, green, blue, 0.07f * alpha,
                    fmaxf(scale, 0.5f));
    if (draw->draw_rect_outline)
        draw->draw_rect_outline(draw->ctx, badge_x, badge_y, badge_w, badge_h, red, green, blue,
                                0.30f * alpha, fmaxf(scale, 0.5f), fmaxf(scale, 0.5f));
}

/* DispatchTicker (PoliceChannelOverlay.qml): one clipped line shared by radio captions and long
   place names. Start pause 1200 ms, linear scroll at max(42, overflow / readingWindow) px/s,
   end pause 1800 ms, then jump back to the start and loop. */
enum { TICKER_H = 40, TICKER_BOX_MAX = 500 };

static void ticker_release(Ticker *ticker)
{
    if (ticker->dc) {
        SelectObject(ticker->dc, ticker->old);
        DeleteObject(ticker->bmp);
        DeleteDC(ticker->dc);
    }
    free(ticker->rgba);
    if (ticker->canvas && bridge.destroy)
        bridge.destroy(bridge.ctx, ticker->canvas);
    *ticker = (Ticker){0};
}

static bool ticker_surface(Ticker *ticker, int width, int height)
{
    if (ticker->dc && ticker->w == width && ticker->h == height)
        return true;
    if (ticker->canvas) {
        bridge.destroy(bridge.ctx,ticker->canvas);
        ticker->canvas = 0;
    }
    if (ticker->dc) {
        SelectObject(ticker->dc, ticker->old);
        DeleteObject(ticker->bmp);
        DeleteDC(ticker->dc);
        free(ticker->rgba);
    }
    ticker->dc = NULL;
    ticker->bmp = NULL;
    ticker->mask = NULL;
    ticker->rgba = NULL;
    ticker->w = ticker->h = 0;
    BITMAPINFO info = {.bmiHeader = {.biSize = sizeof(BITMAPINFOHEADER), .biWidth = width,
        .biHeight = -height, .biPlanes = 1, .biBitCount = 32, .biCompression = BI_RGB}};
    ticker->dc = CreateCompatibleDC(NULL);
    if (!ticker->dc)
        return false;
    ticker->bmp = CreateDIBSection(ticker->dc, &info, DIB_RGB_COLORS, (void **)&ticker->mask, NULL, 0);
    if (!ticker->bmp) {
        DeleteDC(ticker->dc);
        ticker->dc = NULL;
        return false;
    }
    ticker->old = SelectObject(ticker->dc, ticker->bmp);
    SetBkMode(ticker->dc, TRANSPARENT);
    SetTextColor(ticker->dc, RGB(255, 255, 255));
    ticker->rgba = malloc((size_t)width * height * 4);
    if (!ticker->rgba) {
        SelectObject(ticker->dc, ticker->old);
        DeleteObject(ticker->bmp);
        DeleteDC(ticker->dc);
        ticker->dc = NULL;
        ticker->bmp = NULL;
        return false;
    }
    ticker->w = width;
    ticker->h = height;
    return true;
}

static int utf8_length(const char *text)
{
    int count = 0;
    for (const unsigned char *p = (const unsigned char *)text; *p; ++p)
        if ((*p & 0xC0) != 0x80)
            count++;
    return count;
}

static float ticker_offset(Ticker *ticker, const char *text, int overflow, uint64_t now, bool editing)
{
    if (strcmp(ticker->key, text)) {
        snprintf(ticker->key, sizeof ticker->key, "%s", text);
        ticker->start = now;
    }
    if (editing || overflow <= 0)
        return 0;
    float life = fminf(60.0f, fmaxf(4.0f, 2.5f + utf8_length(text) / 4.0f)) - 3.2f;
    if (life < 1)
        life = 1;
    float speed = fmaxf(42.0f, (float)overflow / life);
    float scroll = ceilf((float)overflow / speed * 1000.0f);
    if (scroll < 1)
        scroll = 1;
    uint64_t cycle = (uint64_t)(1200 + scroll + 1800);
    float t = (float)((now > ticker->start ? now - ticker->start : 0) % cycle);
    if (t <= 1200)
        return 0;
    if (t >= 1200 + scroll)
        return (float)overflow;
    return (float)overflow * (t - 1200) / scroll;
}

static void ticker_paint(unsigned slot, const PlateLayout *plate, Box full, float scale, float alpha,
    uint64_t now, bool editing)
{
    Ticker *ticker = tickers + slot;
    char key[MAX_TEXT];
    ticker_single_line(key, sizeof key, plate->primary);
    float offset = ticker_offset(ticker, key, plate->ticker_overflow, now, editing);
    if (alpha <= 0 || !bridge.draw || !plate->primary[0])
        return;
    int box = plate->ticker_box;
    if (box > TICKER_BOX_MAX)
        box = TICKER_BOX_MAX;
    int width = police_px(box), height = police_px(TICKER_H);
    if (width <= 0 || height <= 0 || !ticker_surface(ticker, width, height))
        return;
    wchar_t text[512];
    char single[MAX_TEXT];
    ticker_single_line(single, sizeof single, plate->primary);
    if (!MultiByteToWideChar(CP_UTF8, 0, single, -1, text, 512))
        return;
    simplify_wide(text);
    memset(ticker->mask, 0, (size_t)width * height * sizeof *ticker->mask);
    SelectObject(ticker->dc, police_face(text, P_CAPTION));
    int x = -(int)(offset * police_ss + 0.5f);
    RECT box_rect = {x, 0, width, height};
    SIZE extent = {0};
    if (!police_run(text,P_CAPTION,&extent,ticker->mask,width,height,x,0)) {
        DrawTextW(ticker->dc, text, -1, &box_rect, DT_LEFT | DT_TOP | DT_SINGLELINE | DT_NOPREFIX);
        GdiFlush();
    }
    size_t pixels = (size_t)width * height;
    for (size_t pos = 0; pos < pixels; ++pos) {
        unsigned coverage = ticker->mask[pos] & 255;
        ticker->rgba[pos * 4] = plate->text_rgb>>16;
        ticker->rgba[pos * 4 + 1] = plate->text_rgb>>8;
        ticker->rgba[pos * 4 + 2] = plate->text_rgb;
        ticker->rgba[pos * 4 + 3] = (uint8_t)coverage;
    }
    if (!police_upload(&ticker->canvas,ticker->rgba,width,height))
        return;
    bridge.draw(bridge.ctx, ticker->canvas, roundf(full.left + plate->primary_x * scale),
                roundf(full.top + plate->primary_y * scale),
                (float)box * scale, (float)TICKER_H * scale, 1, 1, 1, alpha);
}

static void status_clear(void)
{
    for (unsigned index = 0; index < FACT_COUNT; ++index)
        facts[index].valid = false;
    memset(fact_cues, 0, sizeof fact_cues);
    memset(chip_glow_at, 0, sizeof chip_glow_at);
    memset(chip_x_motion, 0, sizeof chip_x_motion);
    memset(chip_y_motion, 0, sizeof chip_y_motion);
    memset(chip_presence, 0, sizeof chip_presence);
    status_shown = false;
}

static PoliceFact *fact_find(char key)
{
    for (unsigned index = 0; index < FACT_COUNT; ++index)
        if (facts[index].valid && facts[index].key == key)
            return facts + index;
    return NULL;
}

static bool status_any_fact(void)
{
    for (unsigned index = 0; index < FACT_COUNT; ++index)
        if (facts[index].valid && (facts[index].value[0] || facts[index].label[0]))
            return true;
    return false;
}

static uint32_t status_signature_now(void)
{
    uint32_t hash = 2166136261u;
    for (unsigned index = 0; index < FACT_COUNT; ++index) {
        if (!facts[index].valid)
            continue;
        for (const char *p = facts[index].label; *p; ++p)
            hash = (hash ^ (unsigned char)*p) * 16777619u;
        for (const char *p = facts[index].value; *p; ++p)
            hash = (hash ^ (unsigned char)*p) * 16777619u;
        for (const char *p = facts[index].certainty; *p; ++p)
            hash = (hash ^ (unsigned char)*p) * 16777619u;
        hash = (hash ^ (unsigned char)facts[index].key) * 16777619u;
    }
    return hash;
}

static void fact_put_full(char key, const char *label, const char *value, const char *certainty, uint64_t now)
{
    PoliceFact *fact = NULL;
    if (key == 'D' && *value) {
        for (unsigned i=0;i<FACT_COUNT;i++) {
            PoliceFact *candidate = facts + i;
            if (candidate->valid && candidate->key == key && same_unit(candidate->value,value)) {
                fact = candidate;
                break;
            }
        }
    } else {
        fact = fact_find(key);
    }
    if (fact && fact->key == key && !strcmp(fact->label, label) && !strcmp(fact->value, value) &&
        !strcmp(fact->certainty, certainty))
        return;
    /* arrivalGlow only fires when a deployment actually becomes on_scene, not on every label edit. */
    bool was_on_scene = fact && fact->valid && (strstr(fact->value, "已到场") || strstr(fact->value, "已设置"));
    if (!fact) {
        for (unsigned index = 0; index < FACT_COUNT; ++index)
            if (!facts[index].valid) {
                fact = facts + index;
                break;
            }
    }
    if (!fact)
        return;
    memset(fact, 0, sizeof *fact);
    fact->valid = true;
    fact->key = key;
    snprintf(fact->label, sizeof fact->label, "%s", label);
    snprintf(fact->value, sizeof fact->value, "%s", value);
    snprintf(fact->certainty, sizeof fact->certainty, "%s", certainty ? certainty : "");
    fact->updated = now;
    /* FactMotion: remember when this fact changed so only the changed row animates. */
    fact_cues[fact - facts] = (FactCue){.seeded = true, .changed = now};
    /* Deployment chip arrivalGlow (PoliceChannelOverlay.qml): pulses on the transition to on_scene. */
    if (key == 'D' && !was_on_scene && (strstr(value, "已到场") || strstr(value, "已设置")))
        chip_glow_at[fact - facts] = now;
}

static void fact_put(char key, const char *label, const char *value, uint64_t now)
{
    fact_put_full(key, label, value, "", now);
}

static void fact_ingest(const char *intel, uint64_t now)
{
    if (!intel || !intel[0])
        return;
    char copy[INTEL_TEXT];
    snprintf(copy, sizeof copy, "%s", intel);
    char *line = copy;
    while (line && *line) {
        char *next = strchr(line, '\n');
        if (next)
            *next++ = 0;
        if (line[1] == '|' && line[0] >= 'A' && line[0] <= 'Z') {
            char *first = line + 2;
            char *bar = strchr(first, '|');
            if (bar) {
                *bar = 0;
                char *value = bar + 1;
                char *extra = strchr(value, '|');
                if (extra) {
                    /* `K|label|value|certainty`: optional fourth field, old three-field lines unchanged. */
                    *extra = 0;
                    fact_put_full(line[0], first, value, extra + 1, now);
                } else
                    fact_put_full(line[0], first, value, "", now);
            } else
                fact_put(line[0], "", first, now);
        }
        line = next;
    }
}

static uint8_t status_tone[3] = {255, 255, 255};
/* ToneTransition (PoliceChannelOverlay.qml): color changes ease linearly over 250 ms. */
static uint8_t tone_from[3] = {255, 255, 255}, tone_to[3] = {255, 255, 255}, tone_shown[3] = {255, 255, 255};
static uint64_t tone_changed;
static bool status_pulse;
static uint64_t status_built_ms;
static uint64_t status_anim_until;

static void tone_set_target(uint64_t now, const uint8_t target[3])
{
    if (target[0] == tone_to[0] && target[1] == tone_to[1] && target[2] == tone_to[2])
        return;
    tone_from[0] = tone_shown[0];
    tone_from[1] = tone_shown[1];
    tone_from[2] = tone_shown[2];
    tone_to[0] = target[0];
    tone_to[1] = target[1];
    tone_to[2] = target[2];
    tone_changed = now;
}

static void tone_sample(uint64_t now, uint8_t rgb[3])
{
    float t = now > tone_changed ? fminf(1.0f, (float)(now - tone_changed) / 250.0f) : 1.0f;
    for (int i = 0; i < 3; ++i) {
        float value = tone_from[i] + (tone_to[i] - tone_from[i]) * t;
        rgb[i] = (uint8_t)(value + 0.5f);
        tone_shown[i] = rgb[i];
    }
}
static bool status_dashed;

/* FactMotion (PoliceChannelOverlay.qml): a changed fact re-enters with level 0.45 -> 1 and lift 2 -> 0
   over 120 ms OutCubic, plus a white highlight 0.13 -> 0 over 700 ms OutCubic. */
static void fact_motion(const PoliceFact *fact, uint64_t now, float *level, float *lift, float *highlight)
{
    *level = 1;
    *lift = 0;
    *highlight = 0;
    if (!fact)
        return;
    unsigned index = (unsigned)(fact - facts);
    if (index >= FACT_COUNT || !fact_cues[index].seeded)
        return;
    uint64_t age = now > fact_cues[index].changed ? now - fact_cues[index].changed : 0;
    if (age >= 700)
        return;
    float shift = ease_out_cubic(fminf(1.0f, (float)age / 120.0f));
    *level = 0.45f + 0.55f * shift;
    *lift = 2.0f * (1 - shift);
    *highlight = 0.13f * (1 - ease_out_cubic(fminf(1.0f, (float)age / 700.0f)));
}

static bool fact_motion_active(uint64_t now)
{
    for (unsigned index = 0; index < FACT_COUNT; ++index)
        if (fact_cues[index].seeded && now < fact_cues[index].changed + 700)
            return true;
    return false;
}

/* LayoutShift (PoliceChannelOverlay.qml): row positions follow layout changes through DampedScalar
   (omega 28), so added or removed facts slide instead of jumping. */
enum { LS_LOOK, LS_MOBILITY, LS_LOCATION, LS_APPEARANCE, LS_CLOTHING, LS_CHIPS, LS_COUNT };
static Spring status_shifts[LS_COUNT];

static float layout_shift(unsigned slot, float natural, uint64_t now, bool active)
{
    Spring *spring = status_shifts + slot;
    if (!active) {
        *spring = (Spring){.value = natural, .target = natural, .updated = now, .ready = true};
        return natural;
    }
    return spring_step(spring, natural, now);
}

static bool layout_shift_active(void)
{
    for (unsigned index = 0; index < LS_COUNT; ++index)
        if (status_shifts[index].ready &&
            (fabsf(status_shifts[index].value - status_shifts[index].target) > 0.01f ||
             fabsf(status_shifts[index].velocity) > 0.1f))
            return true;
    return false;
}

/* DampedScalar cardWidth / cardHeight (PoliceChannelOverlay.qml, omega 28). */
static Spring card_width_motion, card_height_motion;
static bool card_fresh = true;

static bool card_motion_active(void)
{
    Spring *springs[2] = {&card_width_motion, &card_height_motion};
    for (unsigned index = 0; index < 2; ++index)
        if (springs[index]->ready && (fabsf(springs[index]->value - springs[index]->target) > 0.01f ||
                                      fabsf(springs[index]->velocity) > 0.1f))
            return true;
    return false;
}

static bool status_motion_pending(uint64_t now)
{
    if (fact_motion_active(now) || layout_shift_active() || card_motion_active())
        return true;
    for (unsigned index = 0; index < FACT_COUNT; ++index) {
        if (chip_glow_at[index] && now < chip_glow_at[index] + 220)
            return true;
        ChipPresence *presence = chip_presence + index;
        if (presence->shown && (!presence->active || now < presence->changed + 35 + 140))
            return true;
        Spring *springs[2] = {chip_x_motion + index, chip_y_motion + index};
        for (unsigned axis = 0; axis < 2; ++axis)
            if (springs[axis]->ready && (fabsf(springs[axis]->value - springs[axis]->target) > 0.01f ||
                                         fabsf(springs[axis]->velocity) > 0.1f))
                return true;
    }
    return false;
}

static unsigned fact_age_seconds(uint64_t now, uint64_t updated)
{
    return (unsigned)((now > updated ? now - updated : 0) / 1000);
}

static void status_age(char *buffer, size_t size, uint64_t now, uint64_t updated)
{
    unsigned seconds = fact_age_seconds(now, updated);
    if (seconds < 1)
        snprintf(buffer, size, "刚刚");
    else if (seconds < 60)
        snprintf(buffer, size, "%u秒前", seconds);
    else
        snprintf(buffer, size, "%u分钟前", seconds / 60);
}

static uint8_t age_level(uint64_t now, uint64_t updated)
{
    unsigned seconds = fact_age_seconds(now, updated);
    if (seconds <= 3)
        return 255;
    float fade = (float)(seconds - 3) / 27.0f;
    if (fade > 1)
        fade = 1;
    return (uint8_t)(255 - fade * 102 + 0.5f);
}

static uint8_t value_level(uint64_t now, uint64_t updated)
{
    unsigned seconds = fact_age_seconds(now, updated);
    if (seconds <= 3)
        return 255;
    /* factValueInk: fade = (a-3)/max(1, factExpireSec-3), factExpireSec = 45. */
    float fade = (float)(seconds - 3) / 42.0f;
    if (fade > 1)
        fade = 1;
    return (uint8_t)(255 - fade * 79 + 0.5f);
}

static bool contains_text(const char *text, const char *part)
{
    return text && part && strstr(text, part) != NULL;
}

static int status_headline_glyph(const char *visual, const char *wanted, const char *search)
{
    if (wanted && contains_text(wanted, "区域警戒"))
        return G_REPORTED;
    if (visual && visual[0]) {
        if (contains_text(visual, "失去"))
            return G_EYE_LOST;
        if (contains_text(visual, "恢复") || contains_text(visual, "重新目视"))
            return G_REGAINED;
        if (contains_text(visual, "疑似"))
            return G_SUSPECTED;
        if (contains_text(visual, "报案"))
            return G_REPORTED;
        return G_EYE;
    }
    if (wanted && wanted[0])
        return contains_text(wanted, "失去") ? G_EYE_LOST : G_REPORTED;
    if (search && search[0])
        return G_SEARCH;
    return G_BAR;
}

static int status_wrap(int x, int y, int width, const char *text, unsigned kind, const uint8_t *rgb)
{
    char line[256];
    int height = 0;
    const char *cursor = text;
    while (*cursor) {
        int used = 0;
        const char *start = cursor;
        while (*cursor) {
            int length = 1;
            unsigned char lead = (unsigned char)*cursor;
            if (lead >= 0xF0)
                length = 4;
            else if (lead >= 0xE0)
                length = 3;
            else if (lead >= 0xC0)
                length = 2;
            if (used + length >= (int)sizeof line)
                break;
            memcpy(line + used, cursor, (size_t)length);
            used += length;
            line[used] = 0;
            if (police_measure(line, kind, &height) > width && used > length) {
                used -= length;
                break;
            }
            cursor += length;
        }
        if (!used)
            break;
        line[used] = 0;
        if (!height)
            police_measure(line, kind, &height);
        police_text(x, y, line, kind, rgb);
        y += height + 3;
        cursor = start + used;
    }
    return y;
}

static int status_center_x(int left, int right, int text_w)
{
    int x = left + (right - left - text_w) / 2;
    return x < left ? left : x;
}

/* Deployment chip body (PoliceChannelOverlay.qml depChip): phase tone, glyph and arrivalGlow overlay.
   strength folds deploymentMotion.level (content) with deploymentPresence.level (whole chip); text_dy
   carries deploymentMotion.lift for the content row only, like depRow Translate. */
static void status_chip_paint(int chip_x, int chip_y, int cell_w, int chip_h, int meta_h, const char *label,
    float strength, float glow, uint8_t base_level, int text_dy)
{
    static const uint8_t white[] = {255, 255, 255}, secondary[] = {196, 196, 196};
    static const uint8_t alert_ink[] = {215, 99, 95}, danger_fill[] = {237, 41, 57};
    const char *glyph_text = "·";
    bool on_scene = contains_text(label, "已到场") || contains_text(label, "已设置");
    bool incoming = contains_text(label, "在途") || contains_text(label, "部署中") ||
        contains_text(label, "撤离中") || contains_text(label, "返航中");
    bool pending = contains_text(label, "等待") || contains_text(label, "待部署");
    if (pending)
        glyph_text = "◷";
    else if (incoming)
        glyph_text = "→";
    else if (on_scene)
        glyph_text = "▲";
    uint8_t border_ink[3] = {255, 255, 255};
    float border_alpha = 0.24f;
    if (on_scene) {
        border_ink[0] = alert_ink[0]; border_ink[1] = alert_ink[1]; border_ink[2] = alert_ink[2];
        border_alpha = 0.90f;
    } else if (incoming) {
        border_alpha = 0.36f;
    }
    const uint8_t *fill_ink = on_scene ? danger_fill : white;
    float fill_alpha = on_scene ? 0.18f : 0.06f;
    police_box(chip_x, chip_y, cell_w, chip_h, 1.0f, border_ink, border_alpha * strength, fill_ink, fill_alpha * strength);
    if (glow > 0.004f)
        police_box(chip_x, chip_y, cell_w, chip_h, 1.0f, alert_ink, 0.35f * glow * strength, alert_ink, 0.08f * glow * strength);
    if (pending && base_level < 212) base_level = 212;
    uint8_t level = (uint8_t)(base_level * strength + 0.5f);
    uint8_t text_ink[3] = {level, level, level};
    const uint8_t *glyph_ink = on_scene ? alert_ink : secondary;
    int glyph_w = police_measure(glyph_text, P_META, NULL);
    int label_w = police_measure(label, P_META, NULL);
    int total_w = 14 + 5 + label_w;
    int start_x = chip_x + (cell_w - total_w) / 2;
    int text_y = chip_y + text_dy + (chip_h - meta_h) / 2;
    police_text(start_x + (14 - glyph_w) / 2, text_y, glyph_text, P_META, glyph_ink);
    police_text(start_x + 19, text_y, label, P_META, text_ink);
}

static void status_render(uint64_t now, float clip_w, float clip_h)
{
    static const uint8_t white[] = {255, 255, 255};
    static const uint8_t muted[] = {181, 185, 192};
    static const uint8_t secondary[] = {196, 196, 196};
    static const uint8_t divider_ink[] = {255, 255, 255};
    static const int pad = 14, gap = 7;
    police_begin();
    police_clip_w = clip_w > 0 ? (int)(clip_w + 0.5f) : 0;
    police_clip_h = clip_h > 0 ? (int)(clip_h + 0.5f) : 0;
    status_height = 0;
    PoliceFact *visual = fact_find('V'), *wanted = fact_find('W'), *search = fact_find('S');
    PoliceFact *mobility = fact_find('M'), *location = fact_find('L');
    PoliceFact *threat = fact_find('T'), *appearance = fact_find('A'), *clothing = fact_find('C');
    int chip_count = 0;
    PoliceFact *chips[FACT_COUNT];
    for (unsigned index = 0; index < FACT_COUNT; ++index) {
        if (facts[index].valid && facts[index].key == 'D' && facts[index].value[0]) {
            chips[chip_count] = facts + index;
            ++chip_count;
        }
    }
    if (!visual && !wanted && !search && !mobility && !location && !threat && !appearance && !clothing && !chip_count) {
        status_height = 0;
        police_clip_w = police_clip_h = 0;
        memset(status_shifts, 0, sizeof status_shifts);
        memset(chip_presence, 0, sizeof chip_presence);
        return;
    }
    /* Deployment FactPresence (PoliceChannelOverlay.qml): track which units are active; removed units
       keep their last label and position until the 90 ms fade-out finishes. */
    for (unsigned index = 0; index < FACT_COUNT; ++index) {
        bool active = facts[index].valid && facts[index].key == 'D' && facts[index].value[0];
        ChipPresence *chip = chip_presence + index;
        if (active) {
            if (!chip->active) {
                if (!chip->shown) {
                    chip->shown = true;
                    chip->level = 0;
                    chip->lift = 4;
                }
                chip->active = true;
                chip->changed = now;
                chip->from_level = chip->level;
                chip->from_lift = chip->lift;
            }
            snprintf(chip->label, sizeof chip->label, "%s", facts[index].value);
        } else if (chip->active) {
            chip->active = false;
            chip->changed = now;
            chip->exit_level = chip->level;
            chip->exit_lift = chip->lift;
        }
    }
    const char *visual_text = visual && visual->value[0] ? visual->value : NULL;
    const char *wanted_text = wanted && wanted->value[0] ? wanted->value : NULL;
    const char *search_text = search && search->value[0] ? search->value : NULL;
    bool heat = wanted_text && contains_text(wanted_text, "区域警戒");
    bool standdown = wanted_text && contains_text(wanted_text, "未激活");
    bool lost = (visual_text && contains_text(visual_text, "失去")) ||
        (wanted_text && contains_text(wanted_text, "失去"));
    if (heat) {
        status_tone[0] = 237; status_tone[1] = 41; status_tone[2] = 57;
    } else if (standdown) {
        status_tone[0] = status_tone[1] = status_tone[2] = 59;
    } else if (lost) {
        /* wantedRailTone pulse: SequentialAnimation to 0 then to 1, 500 ms each (triangle 153..255). */
        float phase = (float)(now % 1000) / 1000.0f;
        float pulse = fabsf(2 * phase - 1);
        unsigned grey = (unsigned)(153 + 102 * pulse + 0.5f);
        status_tone[0] = status_tone[1] = status_tone[2] = (uint8_t)grey;
        tone_shown[0] = tone_shown[1] = tone_shown[2] = (uint8_t)grey;
        status_pulse = true;
    } else {
        status_pulse = false;
        status_tone[0] = status_tone[1] = status_tone[2] = 255;
    }
    /* ToneTransition: 250 ms linear interpolation between successive tones (pulse is sampled directly). */
    if (!lost)
        tone_set_target(now, status_tone);
    status_dashed = wanted_text && (contains_text(wanted_text, "接到报案") || contains_text(wanted_text, "区域警戒"));

    char headline[256] = {0};
    unsigned head_font = P_HEAD;
    const PoliceFact *head_fact = NULL;
    if (heat) {
        snprintf(headline, sizeof headline, "%s", wanted_text);
        head_fact = wanted;
    } else if (visual_text) {
        snprintf(headline, sizeof headline, "%s", visual_text);
        head_fact = visual;
        if (search_text) {
            strncat(headline, " · ", sizeof headline - strlen(headline) - 1);
            strncat(headline, search_text, sizeof headline - strlen(headline) - 1);
            head_font = P_BODY;
            if (search->updated > head_fact->updated)
                head_fact = search;
        }
    } else if (wanted_text) {
        snprintf(headline, sizeof headline, "%s", wanted_text);
        head_fact = wanted;
    } else if (search_text) {
        snprintf(headline, sizeof headline, "%s", search_text);
        head_fact = search;
    }
    char age[32] = {0};
    int head_w = 0, head_h = 0, age_w = 0, age_h = 0;
    if (headline[0]) {
        head_w = police_measure(headline, head_font, &head_h);
        if (head_fact) {
            status_age(age, sizeof age, now, head_fact->updated);
            age_w = police_measure(age, P_META, &age_h);
        }
    }
    int meta_h = 0, body_h = 0;
    police_measure("国", P_META, &meta_h);
    police_measure("国", P_BODY, &body_h);
    int chip_h = meta_h + 6;
    int head_edge = age_w > 18 ? age_w : 18;
    int head_row_h = head_h > 18 ? head_h : 18;
    if (head_row_h < age_h)
        head_row_h = age_h;
    int row_h = body_h > 14 ? body_h : 14;

    static const char heading_text[] = "警方掌握的外观";
    static const char mobility_label_car[] = "载具";
    static const char mobility_label_move[] = "移动";
    const char *mobility_label = mobility &&
        (contains_text(mobility->value, "徒步") || contains_text(mobility->value, "空中")) ?
        mobility_label_move : mobility_label_car;
    const char *location_label = location && location->label[0] ? location->label : "已知位置";
    const char *person_label[2];
    person_label[0] = appearance && appearance->label[0] ? appearance->label : "嫌犯";
    person_label[1] = clothing && clothing->label[0] ? clothing->label : "衣着";

    int heading_w = police_measure(heading_text, P_META, NULL);
    int threat_chip_w = threat && threat->value[0] ? police_measure(threat->value, P_META, NULL) + 12 : 0;
    int mobility_w = mobility ? police_measure(mobility->value, P_BODY, NULL) : 0;
    int location_w = location ? police_measure(location->value, P_BODY, NULL) : 0;
    int appearance_w = appearance ? police_measure(appearance->value, P_BODY, NULL) : 0;
    if (appearance) {
        int label_w = police_measure(person_label[0], P_META, NULL);
        if (label_w > appearance_w)
            appearance_w = label_w;
    }
    int clothing_w = clothing ? police_measure(clothing->value, P_BODY, NULL) : 0;
    if (clothing) {
        int label_w = police_measure(person_label[1], P_META, NULL);
        if (label_w > clothing_w)
            clothing_w = label_w;
    }
    int content_max = 0;
    if (headline[0]) {
        int need = head_edge + gap + head_w + gap + head_edge;
        if (need > content_max)
            content_max = need;
    }
    if (mobility) {
        int need = 60 + gap + 14 + gap + mobility_w;
        if (need > content_max)
            content_max = need;
    }
    if (location) {
        int need = 60 + gap + 14 + gap + location_w;
        if (need > content_max)
            content_max = need;
    }
    if (threat || appearance || clothing) {
        int need = 18 + gap + heading_w + gap + threat_chip_w;
        if (need > content_max)
            content_max = need;
        if (appearance_w > content_max)
            content_max = appearance_w;
        if (clothing_w > content_max)
            content_max = clothing_w;
    }
    if (chip_count) {
        int max_chip = 0;
        for (int index = 0; index < chip_count; ++index) {
            int label_w = police_measure(chips[index]->value, P_META, NULL);
            if (label_w > max_chip)
                max_chip = label_w;
        }
        int columns = chip_count > 1 ? 2 : 1;
        int need = columns * (14 + 5 + max_chip) + (columns - 1) * 6;
        if (need > content_max)
            content_max = need;
    }
    int panel_w = content_max + 2 * pad;
    if (panel_w < 260)
        panel_w = 260;
    if (panel_w > 300)
        panel_w = 300;
    if (headline[0]) {
        int need = 2 * (head_edge + gap) + head_w + 2 * pad;
        if (need > panel_w) {
            if (need > POLICE_W - 8)
                need = POLICE_W - 8;
            panel_w = need;
        }
    }
    int inner = panel_w - 2 * pad;

    int y = 9;
    if (headline[0]) {
        float head_motion = 1, head_lift = 0, head_highlight = 0;
        fact_motion(head_fact, now, &head_motion, &head_lift, &head_highlight);
        int head_y = y + (int)(head_lift + 0.5f);
        uint8_t icon_ink[3] = {status_tone[0], status_tone[1], status_tone[2]};
        int glyph = status_headline_glyph(visual_text, wanted_text, search_text);
        glyph_draw(glyph, pad, head_y + (head_row_h - 18) / 2, 18, 18, icon_ink, head_motion);
        uint8_t head_level = (uint8_t)((standdown ? 196 : 255) * head_motion + 0.5f);
        uint8_t head_ink[3] = {head_level, head_level, head_level};
        int head_avail = panel_w - 2 * pad - 2 * (head_edge + gap);
        if (head_w > head_avail) {
            char *dot = strstr(headline, " · ");
            if (dot) {
                *dot = 0;
                head_font = P_HEAD;
                head_w = police_measure(headline, head_font, &head_h);
            }
        }
        police_text(status_center_x(pad + head_edge + gap, panel_w - pad - head_edge - gap, head_w),
            head_y + (head_row_h - head_h) / 2, headline, head_font, head_ink);
        if (age[0]) {
            /* headerRow opacity (visualMotion.level) covers icon, headline and age alike. */
            uint8_t level = (uint8_t)(age_level(now, head_fact ? head_fact->updated : now) * head_motion + 0.5f);
            uint8_t age_ink[3] = {level, level, level};
            police_text(panel_w - pad - age_w, head_y + (head_row_h - age_h) / 2, age, P_META, age_ink);
        }
        y += head_row_h;
    }
    bool has_more = mobility || location || threat || appearance || clothing || chip_count;
    if (headline[0] && has_more) {
        y += gap;
        police_fill(pad, y, inner, 1, divider_ink, 0.13f);
        y += 1;
    }
    if (mobility || location) {
        y += gap;
        bool first = true;
        if (mobility) {
            /* FactMotion + LayoutShift (PoliceChannelOverlay.qml): the changed row fades/highlights in place
               while its slot eases through DampedScalar. */
            int natural = y;
            int draw_y = (int)(layout_shift(LS_MOBILITY, (float)natural, now, true) + 0.5f);
            float motion = 1, lift = 0, highlight = 0;
            fact_motion(mobility, now, &motion, &lift, &highlight);
            int label_w = police_measure(mobility_label, P_META, NULL);
            police_text(pad + (60 - label_w) / 2, draw_y + (row_h - meta_h) / 2, mobility_label, P_META, muted);
            int glyph = G_CAR;
            if (contains_text(mobility->value, "空中") || contains_text(mobility->value, "直升机"))
                glyph = G_AIRCRAFT;
            else if (contains_text(mobility->value, "徒步"))
                glyph = G_FOOT;
            else if (contains_text(mobility->value, "船") || contains_text(mobility->value, "游泳"))
                glyph = G_BOAT;
            glyph_draw(glyph, pad + 60 + gap, draw_y + (row_h - 14) / 2, 14, 14, secondary, 1.0f);
            int value_x = pad + 60 + gap + 14 + gap;
            int value_text_x = status_center_x(value_x, panel_w - pad, mobility_w);
            int value_text_y = draw_y + (row_h - body_h) / 2 + (int)(lift + 0.5f);
            if (highlight > 0.004f)
                police_fill(value_text_x, value_text_y, mobility_w, body_h, white, highlight);
            uint8_t level = (uint8_t)(value_level(now, mobility->updated) * motion + 0.5f);
            uint8_t value_ink[3] = {level, level, level};
            police_text(value_text_x, value_text_y, mobility->value, P_BODY, value_ink);
            y = natural + row_h;
            first = false;
        } else {
            layout_shift(LS_MOBILITY, (float)y, now, false);
        }
        if (location) {
            if (!first)
                y += 5;
            int natural = y;
            int draw_y = (int)(layout_shift(LS_LOCATION, (float)natural, now, true) + 0.5f);
            float motion = 1, lift = 0, highlight = 0;
            fact_motion(location, now, &motion, &lift, &highlight);
            int label_w = police_measure(location_label, P_META, NULL);
            police_text(pad + (60 - label_w) / 2, draw_y + (row_h - meta_h) / 2, location_label, P_META, muted);
            glyph_draw(G_PIN, pad + 60 + gap, draw_y + (row_h - 14) / 2, 14, 14, muted, 1.0f);
            int value_x = pad + 60 + gap + 14 + gap;
            int value_text_x = status_center_x(value_x, panel_w - pad, location_w);
            int value_text_y = draw_y + (row_h - body_h) / 2 + (int)(lift + 0.5f);
            if (highlight > 0.004f)
                police_fill(value_text_x, value_text_y, location_w, body_h, white, highlight);
            uint8_t level = (uint8_t)(value_level(now, location->updated) * motion + 0.5f);
            uint8_t value_ink[3] = {level, level, level};
            police_text(value_text_x, value_text_y, location->value, P_BODY, value_ink);
            y = natural + row_h;
        } else {
            layout_shift(LS_LOCATION, (float)y, now, false);
        }
    } else {
        layout_shift(LS_MOBILITY, (float)y, now, false);
        layout_shift(LS_LOCATION, (float)y, now, false);
    }
    if (threat || appearance || clothing) {
        y += gap;
        int natural = y;
        int draw_y = (int)(layout_shift(LS_LOOK, (float)natural, now, true) + 0.5f);
        int look_row_h = meta_h > 18 ? meta_h : 18;
        if (chip_h > look_row_h)
            look_row_h = chip_h;
        glyph_draw(G_SHIRT, pad, draw_y + (look_row_h - 14) / 2, 18, 14, muted, 1.0f);
        if (threat && threat->value[0]) {
            /* threatChip: opacity = threatPresence.level * threatMotion.level (no lift/highlight in QML). */
            float threat_motion = 1, threat_lift = 0, threat_highlight = 0;
            fact_motion(threat, now, &threat_motion, &threat_lift, &threat_highlight);
            int chip_x = panel_w - pad - threat_chip_w;
            int chip_y = draw_y + (look_row_h - chip_h) / 2;
            /* threatConfirmed (QML L2193-2194): only when the fact carries an explicit certainty. */
            bool threat_confirmed = !strcmp(threat->certainty, "confirmed");
            uint8_t plate_stroke[3] = {status_tone[0], status_tone[1], status_tone[2]};
            if (threat_confirmed) {
                static const uint8_t wanted_red[] = {237, 41, 57};
                police_box(chip_x, chip_y, threat_chip_w, chip_h, 1.0f, wanted_red, threat_motion,
                           wanted_red, 0.20f * threat_motion);
            } else
                police_box(chip_x, chip_y, threat_chip_w, chip_h, 1.0f, plate_stroke, 0.62f * threat_motion,
                           white, 0.06f * threat_motion);
            uint8_t level = (uint8_t)(value_level(now, threat->updated) * threat_motion + 0.5f);
            uint8_t text_ink[3] = {level, level, level};
            police_text(chip_x + 6, chip_y + (chip_h - meta_h) / 2, threat->value, P_META, text_ink);
        }
        int heading_left = pad + 18 + gap;
        int heading_right = panel_w - pad - (threat_chip_w ? threat_chip_w + gap : 0);
        police_text(status_center_x(heading_left, heading_right, heading_w), draw_y + (look_row_h - meta_h) / 2,
            heading_text, P_META, muted);
        y = natural + look_row_h;
        PoliceFact *people[2] = {appearance, clothing};
        for (unsigned index = 0; index < 2; ++index) {
            PoliceFact *fact = people[index];
            unsigned slot = index ? LS_CLOTHING : LS_APPEARANCE;
            if (!fact) {
                layout_shift(slot, (float)y, now, false);
                continue;
            }
            y += 4;
            int block = y;
            int draw_block = (int)(layout_shift(slot, (float)block, now, true) + 0.5f);
            float motion = 1, lift = 0, highlight = 0;
            fact_motion(fact, now, &motion, &lift, &highlight);
            int label_h = 0;
            int label_w = police_measure(person_label[index], P_META, &label_h);
            police_text(status_center_x(pad, panel_w - pad, label_w), draw_block, person_label[index], P_META, secondary);
            int value_natural = block + label_h + 2;
            int value_y = draw_block + label_h + 2 + (int)(lift + 0.5f);
            uint8_t level = (uint8_t)(value_level(now, fact->updated) * motion + 0.5f);
            uint8_t value_ink[3] = {level, level, level};
            int value_w = police_measure(fact->value, P_BODY, NULL);
            if (value_w <= inner) {
                int value_h = 0;
                police_measure(fact->value, P_BODY, &value_h);
                int value_x = status_center_x(pad, panel_w - pad, value_w);
                if (highlight > 0.004f)
                    police_fill(value_x, value_y, value_w, value_h, white, highlight);
                police_text(value_x, value_y, fact->value, P_BODY, value_ink);
                y = value_natural + value_h;
            } else
                y = status_wrap(pad, value_y, inner, fact->value, P_BODY, value_ink);
        }
    } else {
        layout_shift(LS_LOOK, (float)y, now, false);
        layout_shift(LS_APPEARANCE, (float)y, now, false);
        layout_shift(LS_CLOTHING, (float)y, now, false);
    }
    if (chip_count) {
        y += gap;
        int natural = y;
        int draw_y = (int)(layout_shift(LS_CHIPS, (float)natural, now, true) + 0.5f);
        int columns = chip_count > 1 ? 2 : 1;
        int spacing = 6;
        int cell_w = (inner - (columns - 1) * spacing) / columns;
        for (int index = 0; index < chip_count; ++index) {
            PoliceFact *fact = chips[index];
            unsigned chip_slot = (unsigned)(fact - facts);
            int column = index % columns;
            if (column == 0 && index)
                draw_y += chip_h + spacing;
            int cell_x = pad + column * (cell_w + spacing);
            const char *label = fact->value;
            /* Deployment FactPresence: 35 ms delay, then 140 ms OutCubic fade 0->1 and lift 4->0. */
            ChipPresence *presence = chip_presence + chip_slot;
            float presence_t = now > presence->changed ? (float)(now - presence->changed) : 0;
            float reveal = presence_t <= 35 ? 0 : ease_out_cubic(fminf(1.0f, (presence_t - 35) / 140.0f));
            presence->level = presence->from_level + (1 - presence->from_level) * reveal;
            presence->lift = presence->from_lift * (1 - reveal);
            /* FactMotion deploymentMotion: level/lift apply to the whole chip, no white highlight. */
            float motion = 1, lift = 0, highlight = 0;
            fact_motion(fact, now, &motion, &lift, &highlight);
            int chip_y = draw_y;
            /* unitX / unitY DampedScalar: chips slide to reordered grid slots. Translate.x = 6*(1-level),
               Translate.y = presence.lift on the chip, motion.lift on the content row. */
            int chip_x = (int)(spring_step(chip_x_motion + chip_slot, (float)cell_x, now) + 6.0f * (1 - presence->level) + 0.5f);
            chip_y = (int)(spring_step(chip_y_motion + chip_slot, (float)chip_y, now) + presence->lift + 0.5f);
            float glow = 0;
            if (chip_glow_at[chip_slot] && now >= chip_glow_at[chip_slot] && now < chip_glow_at[chip_slot] + 220)
                glow = 1 - ease_out_cubic((float)(now - chip_glow_at[chip_slot]) / 220.0f);
            status_chip_paint(chip_x, chip_y, cell_w, chip_h, meta_h, label, motion * presence->level, glow,
                              value_level(now, fact->updated), (int)(lift + 0.5f));
        }
        /* Chips no longer shown snap their position springs so a returning chip does not fly in. */
        for (unsigned index = 0; index < FACT_COUNT; ++index) {
            bool present = false;
            for (int chip = 0; chip < chip_count; ++chip)
                if (chips[chip] == facts + index)
                    present = true;
            if (!present && !chip_presence[index].shown) {
                chip_x_motion[index] = (Spring){0};
                chip_y_motion[index] = (Spring){0};
            }
        }
        int rows = (chip_count + columns - 1) / columns;
        y = natural + rows * chip_h + (rows - 1) * spacing;
    } else {
        layout_shift(LS_CHIPS, (float)y, now, false);
    }
    /* Retiring chips (FactPresence exit): 90 ms OutQuad fade-out, lift -> -2 OutCubic, frozen position. */
    for (unsigned index = 0; index < FACT_COUNT; ++index) {
        ChipPresence *presence = chip_presence + index;
        if (!presence->shown || presence->active)
            continue;
        float t = now > presence->changed ? (float)(now - presence->changed) : 0;
        float e = fminf(1.0f, t / 90.0f);
        presence->level = presence->exit_level * (1 - ease_out_quad(e));
        presence->lift = presence->exit_lift + (-2.0f - presence->exit_lift) * ease_out_cubic(e);
        if (e >= 1 || presence->level <= 0.004f) {
            presence->shown = false;
            presence->level = 0;
            chip_x_motion[index] = (Spring){0};
            chip_y_motion[index] = (Spring){0};
            continue;
        }
        int columns = chip_count > 1 ? 2 : 1;
        int spacing = 6;
        int cell_w = (inner - (columns - 1) * spacing) / columns;
        int chip_x = (int)(chip_x_motion[index].value + 6.0f * (1 - presence->level) + 0.5f);
        int chip_y = (int)(chip_y_motion[index].value + presence->lift + 0.5f);
        status_chip_paint(chip_x, chip_y, cell_w, chip_h, meta_h, presence->label, presence->level, 0, 255, 0);
    }
    int height = y + 10;
    if (height > POLICE_H)
        height = POLICE_H;
    police_clip_w = police_clip_h = 0;
    status_width = panel_w;
    status_height = height;
    police_upload(&status_canvas, police_rgba, police_cw, police_ch);
}

static void status_chrome(const vise_draw_api_v1 *draw, Box area, float scale, float alpha, uint64_t now,int card_bg)
{
    if (!draw->draw_rect || alpha <= 0)
        return;
    float edge = fmaxf(2.0f * scale, 1.0f);
    float radius = 16.0f * scale;
    uint8_t sampled[3];
    if (status_pulse) {
        sampled[0] = status_tone[0]; sampled[1] = status_tone[1]; sampled[2] = status_tone[2];
    } else {
        tone_sample(now, sampled);
    }
    float red = sampled[0] / 255.0f, green = sampled[1] / 255.0f, blue = sampled[2] / 255.0f;
    float fill = card_bg*0.01f * alpha;
    if (!status_dashed) {
        draw->draw_rect(draw->ctx, area.left, area.top, area.width, area.height, red, green, blue, fill, radius);
        draw->draw_rect(draw->ctx, area.left + edge, area.top + edge, area.width - 2 * edge, area.height - 2 * edge,
                        0.063f, 0.063f, 0.063f, fill, fmaxf(radius - edge, 1.0f));
        return;
    }
    draw->draw_rect(draw->ctx, area.left + edge, area.top + edge, area.width - 2 * edge, area.height - 2 * edge,
                    0.063f, 0.063f, 0.063f, fill, fmaxf(radius - edge, 1.0f));
    /* policeStatusOutline: rounded-rect path stroked with setLineDash([6, 4]), lineWidth = 2. */
    float inset = edge / 2;
    float left = area.left + inset, top = area.top + inset;
    float right = area.left + area.width - inset, bottom = area.top + area.height - inset;
    float inner = radius - inset;
    if (inner > (right - left) / 2) inner = (right - left) / 2;
    if (inner > (bottom - top) / 2) inner = (bottom - top) / 2;
    if (inner < 0.5f) inner = 0.5f;
    float straight_w = right - left - 2 * inner, straight_h = bottom - top - 2 * inner;
    if (straight_w < 0) straight_w = 0;
    if (straight_h < 0) straight_h = 0;
    float arc = 1.5707963f * inner;
    float total = 2 * straight_w + 2 * straight_h + 4 * arc;
    float dash = 6 * scale, space = 4 * scale;
    for (float base = 0; base < total; base += dash + space) {
        float end = fminf(base + dash, total);
        for (float at = base; at < end; at += edge) {
            float s = at, px, py;
            if (s < straight_w) {
                px = left + inner + s;
                py = top;
            } else if ((s -= straight_w) < arc) {
                float a = -1.5707963f + s / inner;
                px = right - inner + inner * cosf(a);
                py = top + inner + inner * sinf(a);
            } else if ((s -= arc) < straight_h) {
                px = right;
                py = top + inner + s;
            } else if ((s -= straight_h) < arc) {
                float a = s / inner;
                px = right - inner + inner * cosf(a);
                py = bottom - inner + inner * sinf(a);
            } else if ((s -= arc) < straight_w) {
                px = right - inner - s;
                py = bottom;
            } else if ((s -= straight_w) < arc) {
                float a = 1.5707963f + s / inner;
                px = left + inner + inner * cosf(a);
                py = bottom - inner + inner * sinf(a);
            } else if ((s -= arc) < straight_h) {
                px = left;
                py = bottom - inner - s;
            } else {
                s -= straight_h;
                float a = 3.14159265f + s / inner;
                px = left + inner + inner * cosf(a);
                py = top + inner + inner * sinf(a);
            }
            draw->draw_rect(draw->ctx, px - edge / 2, py - edge / 2, edge, edge, red, green, blue, fill, 0.5f);
        }
    }
}

const uint8_t *hud_rasterize(const Caption *caption, bool speakers)
{
    static const char *labels[] = {"路人", "警员", "调度中心", "空中调度", "航空无线电", "警员", "电台"};
    static const char *english[] = {"Pedestrian", "Officer", "Dispatch", "Air Support", "Aviation", "Officer", "Radio"};
    static const char *roles[] = {"", "调度中心", "警员", "空中支援", "军方"};
    static const char *roles_en[] = {"", "Dispatch", "Officer", "Air Support", "Military"};
    if (!create_surface())
        return NULL;
    wrap_width = caption->kind == MUSIC ? 512 :
        caption->kind >= CENTRAL && caption->kind <= OFFICER_RADIO ? 660 : CANVAS_WIDTH;
    if (mask_bottom > mask_top)
        memset(mask + mask_top * CANVAS_WIDTH, 0, (size_t)(mask_bottom - mask_top) * CANVAS_WIDTH * sizeof *mask);
    const char *main = caption->language == ORIGINAL || !caption->zh[0] ? caption->original : caption->zh;
    if (!main[0])
        main = caption->zh;
    char label[64] = {0};
    if (speakers && caption->role >= 1 && caption->role <= 4) {
        bool original = caption->language == ORIGINAL;
        snprintf(label, sizeof label, "%s%s", original ? roles_en[caption->role] : roles[caption->role],
                 original ? ": " : "：");
    } else if (speakers && (unsigned)caption->kind <= RADIO) {
        bool original = caption->language == ORIGINAL;
        const char *name = original ? english[caption->kind] : labels[caption->kind];
        char suffix[8] = {0};
        if ((caption->kind <= OFFICER || caption->kind == OFFICER_RADIO) && caption->speaker)
            snprintf(suffix, sizeof suffix, caption->partner ? "%c/%c" : "%c", caption->speaker, caption->partner);
        snprintf(label, sizeof label, "%s%s%s", name, suffix, original ? ": " : "：");
    }
    char combined[MAX_TEXT + 64];
    if (*label) {
        snprintf(combined, sizeof combined, "%s%s", label, main);
        main = combined;
    }
    bool both = caption->language == BILINGUAL && caption->zh[0] && caption->original[0]
        && strcmp(caption->zh, caption->original);
    int bottom = CANVAS_HEIGHT - 8;
    bool has_intel = caption->intel[0] != 0;
    int intel_height = 0;
    if (has_intel) {
        int width = 0;
        int probe = draw_line(caption->intel, 8, bottom, &width, true, true);
        intel_height = bottom - probe + 3;
    }
    unsigned font = 0;
    while (font < 6) {
        int width = 0;
        int floor = bottom - intel_height;
        int space = both ? draw_line(caption->original, font + 1, floor, &width, true, true) - 2 : floor;
        if (draw_line(main, font, space, &width, true, false) >= 8)
            break;
        font += 3;
    }
    content_width = 0;
    if (both) {
        int width = 0;
        if (draw_line(caption->original, font + 1, bottom - intel_height, &width, true, true) < 70)
            both = false;
    }
    int intel_start = CANVAS_HEIGHT;
    if (has_intel) {
        unsigned intel_font = font == 0 ? 7 : 8;
        intel_start = draw_line(caption->intel, intel_font, bottom, &content_width, false, true);
    }
    int floor = has_intel ? intel_start - 3 : bottom;
    int secondary = both ? draw_line(caption->original, font + 1, floor, &content_width, false, true) : CANVAS_HEIGHT;
    int top = draw_line(main, font, both ? secondary - 2 : floor, &content_width, false, false);
    /* Keep the same wrap width for both languages. Translate the right-aligned
       mask back to the tight layer bounds before composing the outline. */
    if (caption->kind == MUSIC && lyric_right && content_width > 0) {
        GdiFlush();
        int shift = wrap_width - 36 - content_width;
        if (shift > 0) {
            for (int y = max(0, top - 2); y < bottom; ++y) {
                uint32_t *row = mask + y * CANVAS_WIDTH;
                memmove(row, row + shift, (size_t)(wrap_width - shift) * sizeof *row);
                memset(row + wrap_width - shift, 0, (size_t)shift * sizeof *row);
            }
        }
    }
    lyric_band_count = 0;
    if (caption->kind == MUSIC) {
        /* mainBand / sourceBand (RadioLyricsOverlay.qml L461-473): two independent wrapped blocks. */
        LyricBand main_band = {.top = top, .block_h = (both ? secondary - 2 : floor) - top, .line_h = 0, .lines = 1};
        lyric_metrics(main, font, false, &main_band.lines, &main_band.line_h);
        lyric_bands[lyric_band_count++] = main_band;
        if (both) {
            LyricBand source_band = {.top = secondary, .block_h = floor - secondary, .line_h = 0, .lines = 1};
            lyric_metrics(caption->original, font + 1, true, &source_band.lines, &source_band.line_h);
            if (source_band.line_h > 0 && source_band.block_h > 0)
                lyric_bands[lyric_band_count++] = source_band;
        }
    }
    SIZE prefix = {0};
    if (*label) {
        wchar_t name[64];
        int length = MultiByteToWideChar(CP_UTF8, MB_ERR_INVALID_CHARS, label, -1, name, 64);
        if (length > 1)
            GetTextExtentPoint32W(context, name, length - 1, &prefix);
    }
    content_height = bottom - top;
    mask_top = max(0, top - 8);
    mask_bottom = min(CANVAS_HEIGHT, bottom + 8);
    composite(top, bottom, prefix, secondary, intel_start, caption->kind, caption->role);
    return rgba;
}

bool hud_init(Style options)
{
    AcquireSRWLockExclusive(&lifecycle);
    style = options;
    bridge = (CanvasBridge){0};
    memset(rows, 0, sizeof rows);
    memset(facts, 0, sizeof facts);
    memset(plate_keys, 0, sizeof plate_keys);
    status_shown = false;
    status_canvas = 0;
    status_signature = 0;
    status_built_second = 0;
    was_animated = false;
    last_view = (EditorView){0};
    last_channel = (Channel){0};
    mask_top = rgba_top = 0;
    mask_bottom = rgba_bottom = CANVAS_HEIGHT;
    AcquireSRWLockExclusive(&guard);
    current = (Scene){0};
    viewport = (Geometry){0};
    ReleaseSRWLockExclusive(&guard);
    HMODULE core = GetModuleHandleW(L"vise_core.dll");
    bool ok = false;
    if (core) {
        GetBridge get = (GetBridge)(void *)GetProcAddress(core, "vise_core_get_ui_bridge");
        CanvasBridge candidate = {0};
        ok = get && get(&candidate, sizeof candidate) && candidate.size >= sizeof candidate &&
            candidate.create && candidate.update && candidate.draw && candidate.destroy;
        if (ok)
            bridge = candidate;
    }
    hud_ready = ok;
    ReleaseSRWLockExclusive(&lifecycle);
    return ok;
}

void hud_publish(const Scene *scene)
{
    AcquireSRWLockExclusive(&guard);
    current = *scene;
    ReleaseSRWLockExclusive(&guard);
}

Geometry hud_geometry(void)
{
    AcquireSRWLockShared(&guard);
    Geometry result = viewport;
    ReleaseSRWLockShared(&guard);
    return result;
}

PaintTrace hud_paint_trace(void)
{
    AcquireSRWLockShared(&guard);
    PaintTrace result = receipt;
    ReleaseSRWLockShared(&guard);
    return result;
}

static bool prepare(Layer *layer, Caption *caption, const Channel *channel, bool speakers)
{
    if (caption->alpha <= 0)
        return false;
    caption->language = channel->language;
    if (!layer->canvas)
        layer->canvas = bridge.create(bridge.ctx, CANVAS_WIDTH, CANVAS_HEIGHT);
    if (!layer->canvas)
        return false;
    Caption *last = &layer->rendered;
    bool right = caption->kind == MUSIC && channel->horizontal > 62;
    if (layer->right_aligned != right || layer->speakers != speakers || layer->color != channel->color || layer->raster != text_px_scale ||
        caption->kind != last->kind || caption->language != last->language ||
        (speakers && (caption->speaker != last->speaker || caption->partner != last->partner)) ||
        caption->role != last->role || strcmp(caption->intel, last->intel) ||
        strcmp(caption->zh, last->zh) || strcmp(caption->original, last->original)) {
        /* GameSubCaption.qml primary line colour is #FAFAFA for the default white swatch. */
    foreground = channel->color == 0xffffff ? 0xFAFAFA : channel->color;
        lyric_face = caption->kind == MUSIC;
        lyric_right = right;
        const uint8_t *pixels = hud_rasterize(caption, speakers);
        if (!pixels || !bridge.update(bridge.ctx, layer->canvas, pixels, sizeof rgba, CANVAS_WIDTH * 4))
            return false;
        *last = *caption;
        layer->color = channel->color;
        layer->speakers = speakers;
        layer->width = content_width;
        layer->height = content_height;
        layer->raster = text_px_scale;
        layer->right_aligned = right;
        layer->band_count = lyric_band_count;
        memcpy(layer->bands, lyric_bands, sizeof lyric_bands);
    }
    return true;
}

static void paint(const vise_draw_api_v1 *draw, unsigned lane, Box area, float scale, float alpha)
{
    Layer *layer = layers + lane;
    if (alpha <= 0)
        return;
    float width = scale * CANVAS_WIDTH, height = scale * CANVAS_HEIGHT;
    float left = (lane >= DISPATCH && lane < PROGRAM) || lane >= LEAVING ? area.left : area.left + (area.width - width) / 2;
    float bottom = area.top + area.height;
    if (style.backdrop > 0 && draw->draw_rect && !(lane >= DISPATCH && lane < PROGRAM)) {
        draw->draw_rect(draw->ctx, area.left, area.top, area.width, area.height,
                        0.025f, 0.029f, 0.038f, style.backdrop * alpha, 3 * scale);
    }
    if (!bridge.draw(bridge.ctx, layer->canvas, roundf(left), roundf(bottom - height), width, height,
                     1, 1, 1, alpha)) {
        bridge.destroy(bridge.ctx, layer->canvas);
        *layer = (Layer){0};
    } else
        painted |= 1u << lane;
}

static float edge_position(float pos,float length,float total)
{
    return fmaxf(0,fminf(pos,total-length));
}

static float inside(float position, float length, float total)
{
    float margin = total * 0.025f;
    return fmaxf(margin, fminf(position, total - margin - length));
}

static bool intersects(Box first, Box second)
{
    return first.width && second.width && first.left < second.left + second.width &&
        second.left < first.left + first.width && first.top < second.top + second.height &&
        second.top < first.top + first.height;
}

static bool available(const Geometry *geometry, Box area, float margin)
{
    if (area.left < margin || area.top < geometry->height * 0.025f ||
        area.left + area.width > geometry->width - margin + 0.01f ||
        area.top + area.height > geometry->height * 0.975f + 0.01f)
        return false;
    for (unsigned lane = PRIMARY; lane <= PROGRAM; ++lane)
        if (intersects(area, geometry->occupied[lane]))
            return false;
    return true;
}

static bool place(const Geometry *geometry, Box *area, float margin)
{
    if (available(geometry, *area, margin))
        return true;
    float gap = 8 * geometry->height / 1080;
    float best = INFINITY;
    Box result = *area;
    for (unsigned lane = PRIMARY; lane <= PROGRAM; ++lane) {
        Box other = geometry->occupied[lane];
        if (!other.width)
            continue;
        Box options[] = {*area, *area, *area, *area};
        options[0].top = other.top - gap - area->height;
        options[1].top = other.top + other.height + gap;
        options[2].left = other.left + other.width + gap;
        options[3].left = other.left - gap - area->width;
        for (unsigned index = 0; index < sizeof options / sizeof *options; ++index) {
            Box candidate = options[index];
            float distance = fabsf(candidate.top - area->top) + fabsf(candidate.left - area->left);
            if (distance < best && available(geometry, candidate, margin)) {
                best = distance;
                result = candidate;
            }
        }
    }
    *area = result;
    return isfinite(best);
}

static Box measure(unsigned lane, float scale)
{
    return (Box){0, 0, (layers[lane].width + 36) * scale, (layers[lane].height + 16) * scale};
}

static float ease_out(uint64_t age, unsigned duration)
{
    if (age >= duration)
        return 1;
    float rest = (float)age / duration - 1;
    return rest * rest * rest + 1;
}

/* Qt Quick easing curves used by GameSub RadioLyricsOverlay.qml / PoliceChannelOverlay.qml. */
static float ease_out_cubic(float t)
{
    t = fmaxf(0, fminf(1, t));
    float rest = t - 1;
    return rest * rest * rest + 1;
}

static float ease_in_out_cubic(float t)
{
    t = fmaxf(0, fminf(1, t));
    return t < 0.5f ? 4 * t * t * t : 1 - powf(-2 * t + 2, 3) / 2;
}

static float ease_out_quad(float t)
{
    t = fmaxf(0, fminf(1, t));
    return 1 - (1 - t) * (1 - t);
}

static float ease_in_out_sine(float t)
{
    t = fmaxf(0, fminf(1, t));
    return -(cosf(3.14159265f * t) - 1) / 2;
}

/* SidePresence revealHeight / revealWidth from PoliceChannelOverlay.qml. */
static float reveal_height(float full, float progress)
{
    float seed = fminf(2, full);
    float t = fmaxf(0, fminf(1, (progress - 0.14f) / 0.22f));
    float rest = 1 - t;
    return seed + (full - seed) * (1 - rest * rest * rest);
}

static float reveal_width(float full, float progress)
{
    float seed = fminf(2, full);
    float t = fmaxf(0, fminf(1, (progress - 0.36f) / 0.64f));
    return seed + (full - seed) * ease_in_out_cubic(t);
}

/* DampedScalar from GameSub PoliceChannelOverlay.qml: omega 28 critically damped, closed-form step. */
static float spring_step(Spring *spring, float target, uint64_t now)
{
    const float omega = 28.0f;
    if (!spring->ready) {
        *spring = (Spring){.value = target, .target = target, .updated = now, .ready = true};
        return spring->value;
    }
    float remaining = now > spring->updated ? (float)(now - spring->updated) / 1000.0f : 0;
    spring->target = target;
    if (remaining > 0.1f)
        remaining = 0.1f;
    while (remaining > 0) {
        float step = remaining > 0.008f ? 0.008f : remaining;
        float diff = spring->value - target;
        float c = spring->velocity + omega * diff;
        float decay = expf(-omega * step);
        spring->value = target + (diff + c * step) * decay;
        spring->velocity = (spring->velocity - omega * c * step) * decay;
        remaining -= step;
    }
    if (fabsf(spring->value - target) < 0.01f && fabsf(spring->velocity) < 0.1f) {
        spring->value = target;
        spring->velocity = 0;
    }
    spring->updated = now;
    return spring->value;
}

static uint64_t status_enter;
static bool status_visible;
static Spring status_lift;

static void dispatch_stack(const vise_draw_api_v1 *draw, Geometry *geometry, Scene *scene)
{
    Channel *channel = scene->layout.channels + DISPATCHES;
    bool editing = scene->edit.open;
    bool hidden = !editing && (!channel->enabled || !channel->opacity);
    bool animate = scene->animate_dispatch && !editing;
    if (hidden || !animate || !was_animated ||
        viewport.width != geometry->width || viewport.height != geometry->height)
        memset(rows, 0, sizeof rows);
    was_animated = animate && !hidden;
    if (hidden)
        return;
    float design_pre = geometry->height / 1080;
    float unit_pre = design_pre * channel->size / 27.0f;
    dw_fallback = false;
    float ss = target_density(scene->density,scene->police_renderer,unit_pre,
                              geometry->width,geometry->height,scene->physical_w,scene->physical_h);
    if (!police_set_scale(ss, scene->police_renderer, scene->police_large))
        return;
    uint64_t now = scene->time_ms;
    unsigned order[DISPATCH_ROWS], count = 0;
    float opacity[DISPATCH_ROWS] = {0};
    bool any_dispatch = false;
    for (unsigned slot = 0; slot < DISPATCH_ROWS; ++slot) {
        DispatchRow *row = rows + slot;
        unsigned lane = DISPATCH + slot;
        Caption *caption = scene->frame.lines + lane;
        if (caption->kind == OFFICER)
            caption->kind = OFFICER_RADIO;
        caption->language = channel->language;
        uint64_t id = scene->frame.dispatch_ids[slot];
        PlateLayout plate;
        bool ready = caption->alpha > 0 && plate_layout(caption, channel, &plate);
        plate.text_rgb=scene->layout.radio_color;
        if (ready) {
            any_dispatch = true;
            if (caption->intel[0])
                fact_ingest(caption->intel, now);
            if (!id)
                id = slot + 1;
            if (id != row->id)
                *row = (DispatchRow){.id = id, .entered = now, .target = -1};
            row->last_seen = now;
            if (!animate) {
                row->progress = 1;
            } else if (row->exiting) {
                /* Re-activated while still retracting: SidePresence keeps progress. */
                row->exiting = false;
                row->entered = now > (uint64_t)(row->progress * 360) ? now - (uint64_t)(row->progress * 360) : 0;
            }
            if (animate && !row->exiting)
                row->progress = fminf(1, (float)(now - row->entered) / 360.0f);
            row->alpha = caption->alpha;
            opacity[slot] = 1;
            PlateKey *key = plate_keys + slot;
            bool changed = key->language != caption->language || key->role != plate.role ||
                key->has_source != plate.has_source || strcmp(key->primary, plate.primary) ||
                strcmp(key->source, plate.source) || strcmp(key->label, plate.label);
            bool fresh = !layers[lane].canvas || plate_saved[slot].text_rgb!=plate.text_rgb;
            bool has_text = key->primary[0] || key->label[0];
            if (fresh || !changed) {
                if (fresh)
                    commit_plate(slot, &plate, caption->language, lane);
                if (fresh) {
                    row->swap = 0;
                    row->swap_level = 1;
                    row->swap_dx = 0;
                }
            } else if (!animate || !has_text || row->swap == 1) {
                /* settle(value, animate, changedRole): first content or reduced motion snaps. */
                bool role_change = plate.role != key->role;
                if (!animate || !has_text) {
                    commit_plate(slot, &plate, caption->language, lane);
                    row->swap = 0;
                    row->swap_level = 1;
                    row->swap_dx = 0;
                } else {
                    /* Another value arrived while the 60 ms fade-out is running: keep it as pending. */
                    plate_pending[slot] = plate;
                    row->pending_role = role_change;
                }
            } else {
                /* receiveCaption: hold the pending value, start bodyOut 60 ms then bodyIn. */
                plate_pending[slot] = plate;
                row->pending_role = plate.role != key->role;
                row->swap = 1;
                row->swap_at = now;
            }
            if (row->swap == 1) {
                float out = fminf(1.0f, (float)(now - row->swap_at) / 60.0f);
                row->swap_level = 1 - out;
                if (now - row->swap_at >= 60) {
                    bool role_change = row->pending_role;
                    commit_plate(slot, &plate_pending[slot], caption->language, lane);
                    row->swap = 2;
                    row->swap_at = now;
                    row->enter_ms = role_change ? 140 : 120;
                    /* bodyShiftX = (radioAlignRight ? 1 : -1) * (changedRole ? 6 : 4). */
                    row->swap_dx0 = (channel->horizontal > 50 ? 1.0f : -1.0f) * (role_change ? 6.0f : 4.0f);
                    row->swap_dx = row->swap_dx0;
                    row->swap_level = 0;
                }
            } else if (row->swap == 2) {
                float t = fminf(1.0f, (float)(now - row->swap_at) / (float)row->enter_ms);
                float eased = ease_out_cubic(t);
                row->swap_level = eased;
                row->swap_dx = row->swap_dx0 * (1 - eased);
                if (t >= 1)
                    row->swap = 0;
            }
        } else if (animate && row->id && layers[lane].canvas) {
            /* SidePresence exit: linear progress back to 0 over sideExitMs * progress (max 300). */
            if (!row->exiting) {
                row->exiting = true;
                row->exit_at = now;
                row->exit_progress = fmaxf(row->progress, 0.01f);
            }
            unsigned span = (unsigned)(300.0f * row->exit_progress);
            float p = span && now - row->exit_at < span ? 1.0f - (float)(now - row->exit_at) / (float)span : 0;
            row->progress = fmaxf(0, fminf(1, p));
            if (row->progress <= 0) {
                *row = (DispatchRow){0};
                continue;
            }
            opacity[slot] = 1;
        } else {
            *row = (DispatchRow){0};
            continue;
        }
        unsigned rank = count++;
        while (rank && rows[order[rank - 1]].id > row->id) {
            order[rank] = order[rank - 1];
            --rank;
        }
        order[rank] = slot;
    }
    if (any_dispatch)
        status_last_ms = now;
    if (status_shown && now > status_last_ms + 6000)
        status_clear();
    bool has_status = status_any_fact();
    if (has_status)
        status_shown = true;
    if (!count && !has_status) {
        card_width_motion = (Spring){0};
        card_height_motion = (Spring){0};
        card_fresh = true;
        return;
    }
    if (has_status && !status_visible) {
        status_enter = now;
        status_lift = (Spring){.value = 12, .target = 0, .updated = now, .ready = true};
    }
    status_visible = has_status;
    float appear = 1, lift = 0;
    if (has_status) {
        appear = now - status_enter < 35 ? 0 : ease_out(now - status_enter - 35, 140);
        lift = spring_step(&status_lift, 0, now);
    } else
        status_lift = (Spring){0};
    float width = geometry->width, height = geometry->height;
    float design = height / 1080;
    float unit = design * channel->size / 27.0f;
    float gap = 8 * unit;
    float card_w = 0, card_h = 0;
    if (has_status) {
        /* cardW / cardH (DampedScalar omega 28). The frame springs toward the last measured content
           size, and status_render clips the content to the animated frame (QML statusCard clip: true)
           so text keeps its own size and layout while the card unfolds, never getting scaled. */
        if (editing || card_fresh) {
            card_width_motion = (Spring){.value = (float)status_width, .target = (float)status_width, .updated = now, .ready = true};
            card_height_motion = (Spring){.value = (float)status_height, .target = (float)status_height, .updated = now, .ready = true};
        } else {
            spring_step(&card_width_motion, (float)status_width, now);
            spring_step(&card_height_motion, (float)status_height, now);
        }
        uint32_t signature = status_signature_now() ^ channel->color;
        uint64_t second = now / 1000;
        bool clipping = !editing && !card_fresh;
        if (signature != status_signature || second != status_built_second || !status_canvas ||
            now < status_anim_until || (status_pulse && now >= status_built_ms + 50) ||
            (!editing && status_motion_pending(now))) {
            bool changed_signature = signature != status_signature || !status_canvas;
            card_text_tint=channel->color;
            status_render(now, clipping ? card_width_motion.value : 0, clipping ? card_height_motion.value : 0);
            card_text_tint=0xffffff;
            status_built_ms = now;
            if (changed_signature)
                status_anim_until = now + 760;
            status_signature = signature;
            status_built_second = second;
            if (card_fresh && !editing) {
                /* First render of this episode measured the real size: adopt it, later changes spring. */
                card_width_motion = (Spring){.value = (float)status_width, .target = (float)status_width, .updated = now, .ready = true};
                card_height_motion = (Spring){.value = (float)status_height, .target = (float)status_height, .updated = now, .ready = true};
                card_fresh = false;
            }
        }
        if (!status_height)
            has_status = false;
        card_w = card_width_motion.value;
        card_h = card_height_motion.value;
    } else
        card_fresh = true;
    float scale[DISPATCH_ROWS], target = has_status ? status_height * unit + gap : 0;
    float bottom = target, widest = has_status ? status_width * unit : 0;
    Box boxes[DISPATCH_ROWS];
    for (unsigned rank = 0; rank < count; ++rank) {
        unsigned slot = order[rank];
        DispatchRow *row = rows + slot;
        const PlateLayout *plate = plate_saved + slot;
        scale[slot] = editing && scene->layout.radio_size ? design*scene->layout.radio_size/27.f : unit;
        float full_w = (float)plate->width * scale[slot], full_h = (float)plate->height * scale[slot];
        /* plate.rowSpace = revealHeight(height, visibilityLevel); rowGap = 8*min(1, progress/.36). */
        float p = editing ? 1.0f : row->progress;
        Box area = {.width = reveal_width(full_w, p), .height = reveal_height(full_h, p)};
        float row_gap = gap * fminf(1.0f, p / 0.36f);
        if (row->target != target) {
            row->origin = row->target < 0 ? target : row->offset;
            row->target = target;
            row->moved = now;
        }
        row->offset = fmaxf(bottom, spring_step(&row->spring, target, now));
        area.top = row->offset;
        target += area.height + row_gap;
        bottom = area.top + area.height + row_gap;
        widest = fmaxf(widest, area.width);
        boxes[slot] = area;
    }
    float span = fminf(width * 0.32f, 660 * design);
    Box block = {.width = widest, .height = bottom - gap};
    block.left = inside(width * channel->horizontal / 100 - span / 2, span, width);
    block.top = inside(height * channel->vertical / 100, block.height, height);
    if (!editing && !place(geometry, &block, width * 0.025f))
        return;
    /* One common pixel origin for the status outline, plate rail and glyphs. */
    block.left = roundf(block.left);
    block.top = roundf(block.top + lift * unit);
    if(editing){
        block.width=card_w*unit;block.height=card_h*unit;
        block.left=edge_position(width*channel->horizontal/100,block.width,width);
        block.top=edge_position(height*channel->vertical/100,block.height,height);
    }
    geometry->groups[DISPATCHES] = block;
    float channel_alpha = channel->opacity / 100;
    if (has_status) {
        Box full = {.left = block.left, .top = block.top, .width = card_w * unit, .height = card_h * unit};
        /* SidePresence: 360 ms linear progress; card unfolds with revealWidth / revealHeight. */
        float progress = editing ? 1.0f : fminf(1.0f, (float)(now - status_enter) / 360.0f);
        Box panel = {.left = full.left, .top = full.top, .width = reveal_width(full.width, progress),
                     .height = reveal_height(full.height, progress)};
        float alpha = channel_alpha * appear;
        if (editing && (!channel->enabled || alpha < 0.2f))
            alpha = 0.23f;
        status_chrome(draw, panel, unit, alpha, now,scene->layout.card_bg);
        /* statusRestingOpacity: 1.0 while radio captions are visible, otherwise 0.88. */
        float content_alpha = alpha * (count ? 1.0f : 0.88f) *
            ease_out_cubic(fmaxf(0, fminf(1, (progress - 0.45f) / 0.55f)));
        if (draw->draw_rect && status_canvas && content_alpha > 0)
            bridge.draw(bridge.ctx, status_canvas, full.left, full.top, (float)POLICE_W * unit,
                        (float)POLICE_H * unit, 1, 1, 1, content_alpha);
        geometry->occupied[DISPATCH] = full;
    }
    for (unsigned rank = 0; rank < count; ++rank) {
        unsigned slot = order[rank], lane = DISPATCH + slot;
        Box area = boxes[slot];
        area.left = block.left;
        area.top = roundf(area.top + block.top);
        if(editing){
            area.left=edge_position(width*scene->layout.radio_x/100,area.width,width);
            area.top=edge_position(height*scene->layout.radio_y/100,area.height,height);
            geometry->police_radio=area;
        }
        area.width = roundf(area.width);
        area.height = roundf(area.height);
        geometry->occupied[lane] = area;
        float alpha = opacity[slot] * channel_alpha * appear;
        if (editing && (!channel->enabled || alpha < 0.2f))
            alpha = 0.23f;
        plate_chrome(draw, area, scale[slot], alpha, plate_saved + slot);
        /* Content is clipped by the expanding plate in QML; let the text fade in as it unfolds.
           DispatchRow.swap drives the 60 ms bodyOut / 120-140 ms bodyIn crossfade and shift. */
        float p = editing ? 1.0f : rows[slot].progress;
        float text_alpha = alpha * ease_out_cubic(fmaxf(0, fminf(1, (p - 0.45f) / 0.55f))) *
            (editing ? 1.0f : rows[slot].swap_level);
        Box full = {.left = area.left + (editing ? 0 : roundf(rows[slot].swap_dx * unit)), .top = area.top,
                    .width = (float)plate_saved[slot].width * scale[slot],
                    .height = (float)plate_saved[slot].height * scale[slot]};
        plate_paint(lane, full, scale[slot], text_alpha);
        if (plate_saved[slot].ticker)
            ticker_paint(slot, plate_saved + slot, full, scale[slot], text_alpha, now, editing);
    }
}

/* TopObstacle avoidance (GameSubCaption.qml band rule): move a caption off the obstacle to its right
   (16 px gap), else below, else above. The box is never squeezed so the text stays readable; when no
   candidate fits inside the safe area the caption keeps its designed position. */
static Spring obstacle_x[LANE_COUNT], obstacle_y[LANE_COUNT];

static void obstacle_avoid(const Geometry *geometry, const TopObstacle *obstacle, unsigned lane, Box *area)
{
    if (!obstacle->valid || obstacle->width <= 0 || obstacle->height <= 0)
        return;
    Box block = {obstacle->left, obstacle->top, obstacle->width, obstacle->height};
    if (!intersects(*area, block))
        return;
    float gap = 16 * geometry->height / 1080;
    float margin = geometry->width * 0.025f;
    float top_limit = geometry->height * 0.025f, bottom_limit = geometry->height * 0.975f;
    Box options[3] = {*area, *area, *area};
    options[0].left = block.left + block.width + gap;
    options[1].top = block.top + block.height + gap;
    options[2].top = block.top - gap - area->height;
    for (unsigned index = 0; index < 3; ++index) {
        Box candidate = options[index];
        if (candidate.left < margin || candidate.left + candidate.width > geometry->width - margin + 0.01f ||
            candidate.top < top_limit || candidate.top + candidate.height > bottom_limit + 0.01f ||
            intersects(candidate, block))
            continue;
        bool clear = true;
        for (unsigned other = PRIMARY; other <= PROGRAM; ++other)
            if (other != lane && intersects(candidate, geometry->occupied[other]))
                clear = false;
        if (clear) {
            *area = candidate;
            return;
        }
    }
}

static void subtitles(const vise_draw_api_v1 *draw, Geometry *geometry, Scene *scene, Box previous_secondary)
{
    float width = geometry->width, height = geometry->height;
    bool editing = scene->edit.open;
    const unsigned order[] = {PRIMARY, DISPATCH, SECONDARY, PROGRAM};
    for (unsigned index = 0; index < 4; ++index) {
        unsigned lane = order[index];
        if (lane == DISPATCH) {
            if (!scene->qt_police) dispatch_stack(draw, geometry, scene);
            continue;
        }
        int group = lane == PROGRAM ? BROADCAST : DIALOGUE;
        Channel *channel = scene->layout.channels + group;
        Caption *caption = scene->frame.lines + lane;
        float raster = height / 1080 * channel->size / 32;
        if (lane == SECONDARY)
            raster *= 0.9f;
        if (raster < 0.2f)
            raster = 0.2f;
        text_px_scale = raster;
        if ((!editing && (!channel->enabled || !channel->opacity)) ||
            !prepare(&layers[lane], caption, channel, scene->show_speakers))
            continue;
        float scale = 1.0f;
        scale = fminf(scale, width * 0.76f / (layers[lane].width + 36));
        scale = fminf(scale, height * 0.24f / (layers[lane].height + 16));
        Box area = measure(lane, scale);
        area.left = inside(width * channel->horizontal / 100 - area.width / 2, area.width, width);
        area.top = inside(height * channel->vertical / 100 - area.height / 2, area.height, height);
        if(editing) {
            area.left=edge_position(width*channel->horizontal/100-area.width/2,area.width,width);
            area.top=edge_position(height*channel->vertical/100-area.height/2,area.height,height);
        }
        Box primary = geometry->groups[DIALOGUE];
        float gap = 6 * height / 1080;
        if (lane == SECONDARY && primary.width) {
            area.top = primary.top - area.height - gap;
            if (area.top < height * 0.025f)
                area.top = primary.top + primary.height + gap;
            if (area.top + area.height > height * 0.975f ||
                (channel->vertical >= 75 && area.top < height * 0.54f))
                continue;
        }
        if (!editing && lane == SECONDARY && !primary.width && previous_secondary.width)
            area.top = inside(previous_secondary.top + previous_secondary.height - area.height, area.height, height);
        if (!editing && !place(geometry, &area, width * 0.025f))
            continue;
        if (!editing && (lane == PRIMARY || lane == SECONDARY)) {
            /* Obstacle target offset fed through the layout spring so the move and the recovery after the
               obstacle disappears are both eased instead of jumping. */
            Box base = area;
            obstacle_avoid(geometry, &scene->frame.obstacle, lane, &area);
            float dx = area.left - base.left, dy = area.top - base.top;
            area.left = base.left + spring_step(obstacle_x + lane, dx, scene->time_ms);
            area.top = base.top + spring_step(obstacle_y + lane, dy, scene->time_ms);
        }
        geometry->occupied[lane] = area;
        if (lane != SECONDARY || !primary.width)
            geometry->groups[group] = area;
        float alpha = caption->alpha * channel->opacity / 100;
        if (editing && (!channel->enabled || alpha < 0.2f))
            alpha = 0.23f;
        paint(draw, lane, area, scale, alpha);
    }
}

typedef struct {
    uint32_t key;
    char title[120], artist[120];
} SongMeta;
static SongMeta song_meta[8192];
static unsigned song_meta_count;
static bool song_meta_loaded;
static uint32_t meta_canvas, meta_key;
static int meta_width, meta_height, meta_title_width, meta_baseline;
static bool meta_left;

static void song_meta_load(void)
{
    if (song_meta_loaded)
        return;
    song_meta_loaded = true;
    HMODULE core = GetModuleHandleW(L"vise_core.dll");
    wchar_t path[1024];
    if (!core || !GetModuleFileNameW(core, path, 900))
        return;
    wchar_t *slash = wcsrchr(path, L'\\');
    if (!slash)
        return;
    slash[1] = 0;
    wcscat(path, L"plugins\\ViceWave\\music.vsmd");
    FILE *file = _wfopen(path, L"rb");
    if (!file)
        return;
    char line[512];
    while (fgets(line, sizeof line, file) && song_meta_count < sizeof song_meta / sizeof *song_meta) {
        char *first = strchr(line, '\t');
        if (!first)
            continue;
        *first = 0;
        char *second = strchr(first + 1, '\t');
        if (!second)
            continue;
        *second = 0;
        char *end = strpbrk(second + 1, "\r\n");
        if (end)
            *end = 0;
        SongMeta *meta = song_meta + song_meta_count;
        meta->key = strtoul(line, NULL, 16);
        if (!meta->key)
            continue;
        snprintf(meta->title, sizeof meta->title, "%s", first + 1);
        snprintf(meta->artist, sizeof meta->artist, "%s", second + 1);
        ++song_meta_count;
    }
    fclose(file);
}

static const SongMeta *song_meta_find(uint32_t key)
{
    song_meta_load();
    for (unsigned index = 0; index < song_meta_count; ++index)
        if (song_meta[index].key == key)
            return song_meta + index;
    return NULL;
}

/* HUD preview scene 2 has no radio track; it resolves to this built-in SongMeta so the metadata column
   and equalizer render without music.vsmd. Live playback still goes through song_meta_find(). */
static const SongMeta preview_song = {VSN_PREVIEW_SONG_KEY, "Midnight Drive", "Vice City Radio"};

static const SongMeta *song_meta_resolve(const Scene *scene)
{
    if (!scene->song_key)
        return NULL;
    if (scene->preview == 2 && scene->song_key == VSN_PREVIEW_SONG_KEY)
        return &preview_song;
    const SongMeta *found=song_meta_find(scene->song_key);
    for (unsigned i=0; !found && i<8 && scene->song_alias[i]; ++i)
        found=song_meta_find(scene->song_alias[i]);
    return found;
}

/* RadioLyricsOverlay.qml metaColumn (L536-606): a 360 design-px column with 3 px spacing.
   Header row height max(equalizer 15, songTitle implicitHeight): title mainFontPx*.75 Medium #E5E5E5 @.82,
   wrap <= 2 lines; artist mainFontPx*.5625 Regular #C4C4C8 @.65, wrap <= 2 lines; then a 12 px item with a
   96x1 #2EFFFFFF divider at y 6. Left lyrics align left, right lyrics align right and mirror eq/title. */
static int meta_wrap_height(HDC dc, const wchar_t *text, int width, int line)
{
    if (!text[0] || width <= 0)
        return 0;
    RECT measure = {0, 0, width, 0};
    DrawTextW(dc, text, -1, &measure, DT_LEFT | DT_TOP | DT_WORDBREAK | DT_NOPREFIX | DT_CALCRECT);
    int height = measure.bottom - measure.top;
    int limit = 2 * line;
    return height > limit ? limit : height;
}

static void meta_render(const SongMeta *meta, bool left_side, uint32_t key)
{
    wchar_t title[120], artist[120];
    int right = CANVAS_WIDTH - 6;
    int left = 6;
    const int panel = 360, equalizer_w = 21, gap = 12, spacing = 3, divider_w = 96, divider_h = 12, equalizer_h = 15;
    meta_width = 0;
    if (!create_surface())
        return;
    memset(mask, 0, (size_t)CANVAS_WIDTH * CANVAS_HEIGHT * sizeof *mask);
    if (!MultiByteToWideChar(CP_UTF8, 0, meta->title, -1, title, 120))
        title[0] = 0;
    if (!MultiByteToWideChar(CP_UTF8, 0, meta->artist, -1, artist, 120))
        artist[0] = 0;
    simplify_wide(title);
    simplify_wide(artist);
    int align = left_side ? DT_LEFT : DT_RIGHT;
    /* Title: Medium face, switched to Roboto Condensed Medium for text without Han characters. */
    SelectObject(context, has_cjk(title) ? meta_title_font : meta_title_latin);
    TEXTMETRICW title_metric;
    GetTextMetricsW(context, &title_metric);
    int title_line = title_metric.tmHeight + title_metric.tmExternalLeading;
    SetTextColor(context, RGB(229, 229, 229));
    SIZE size = {0};
    if (title[0])
        GetTextExtentPoint32W(context, title, (int)wcslen(title), &size);
    int title_limit = panel - equalizer_w - gap;
    int title_width = min(size.cx, title_limit);
    int title_height = meta_wrap_height(context, title, title_limit, title_line);
    int header_height = title_height > equalizer_h ? title_height : equalizer_h;
    int artist_top = header_height + spacing;
    /* Artist: lyric face (Roboto Condensed Regular when there are no Han characters). */
    SelectObject(context, has_cjk(artist) ? meta_artist_font : meta_artist_latin);
    TEXTMETRICW artist_metric;
    GetTextMetricsW(context, &artist_metric);
    int artist_line = artist_metric.tmHeight + artist_metric.tmExternalLeading;
    SetTextColor(context, RGB(196, 196, 200));
    size = (SIZE){0};
    if (artist[0])
        GetTextExtentPoint32W(context, artist, (int)wcslen(artist), &size);
    int artist_width = min(size.cx, panel);
    int artist_height = meta_wrap_height(context, artist, panel, artist_line);
    int divider_y = artist_top + artist_height + spacing + 6;
    int total = equalizer_w + gap + title_width;
    int start = right - total;
    RECT box = left_side ? (RECT){left, 0, left + title_width + 2, title_height}
                         : (RECT){right - title_width, 0, right, title_height};
    SelectObject(context, has_cjk(title) ? meta_title_font : meta_title_latin);
    SetTextColor(context, RGB(229,229,229));
    if (title[0] && title_height)
        DrawTextW(context, title, -1, &box, align | DT_TOP | DT_WORDBREAK | DT_NOPREFIX | DT_END_ELLIPSIS);
    HBRUSH brush = CreateSolidBrush(RGB(255, 255, 255));
    RECT rule = left_side ? (RECT){left, divider_y, left + divider_w, divider_y + 1}
                          : (RECT){right - divider_w, divider_y, right, divider_y + 1};
    FillRect(context, &rule, brush);
    DeleteObject(brush);
    box = left_side ? (RECT){left, artist_top, left + artist_width + 2, artist_top + artist_height}
                    : (RECT){right - artist_width, artist_top, right, artist_top + artist_height};
    SelectObject(context, has_cjk(artist) ? meta_artist_font : meta_artist_latin);
    SetTextColor(context, RGB(196,196,200));
    if (artist[0] && artist_height)
        DrawTextW(context, artist, -1, &box, align | DT_TOP | DT_WORDBREAK | DT_NOPREFIX | DT_END_ELLIPSIS);
    meta_width = total;
    meta_title_width = title_width;
    meta_baseline = title_metric.tmAscent;
    meta_left = left_side;
    meta_height = artist_top + artist_height + spacing + divider_h;
    if (!meta_canvas)
        meta_canvas = bridge.create(bridge.ctx, CANVAS_WIDTH, CANVAS_HEIGHT);
    if (!meta_canvas) { meta_width=0; return; }
    /* Per-band opacity: title .82, artist .65, divider #2E. */
    GdiFlush();
    for (unsigned pos = 0; pos < CANVAS_HEIGHT * CANVAS_WIDTH; ++pos) {
        uint32_t rgb = mask[pos];
        int row = (int)(pos / CANVAS_WIDTH);
        uint8_t alpha = row < artist_top ? 209 : row < artist_top + artist_height ? 166 : 46;
        rgba[4 * pos] = (uint8_t)(rgb >> 16);
        rgba[4 * pos + 1] = (uint8_t)(rgb >> 8);
        rgba[4 * pos + 2] = (uint8_t)rgb;
        rgba[4 * pos + 3] = rgb ? alpha : 0;
    }
    (void)start;
    if (!bridge.update(bridge.ctx, meta_canvas, rgba, sizeof rgba, CANVAS_WIDTH * 4)) {
        if (bridge.destroy)
            bridge.destroy(bridge.ctx, meta_canvas);
        meta_canvas = 0;
        meta_width = 0;
        return;
    }
    meta_key = key;
}

static void paint_lyric(unsigned lane, int mode, float edge_x, float center_y,
    float sx, float sy, float alpha)
{
    Layer *layer = layers + lane;
    if (alpha <= 0 || !layer->canvas)
        return;
    /* The layer canvas is the full 1024x256 surface; the caption sits in x [18, 18+width]
       and y [CANVAS_HEIGHT-8-height, CANVAS_HEIGHT-8]. Map exactly that box to the screen. */
    float left_edge = 18.0f, right_edge = 18.0f + (float)layer->width;
    float bottom_edge = (float)CANVAS_HEIGHT - 8.0f, top_edge = bottom_edge - (float)layer->height;
    float left = mode == 1 ? edge_x - right_edge * sx
               : mode == 2 ? edge_x - (left_edge + right_edge) / 2.0f * sx
               : edge_x - left_edge * sx;
    float top = center_y - ((top_edge + bottom_edge) / 2.0f) * sy;
    float width = (float)CANVAS_WIDTH * sx, height = (float)CANVAS_HEIGHT * sy;
    if (!bridge.draw(bridge.ctx, layer->canvas, roundf(left), roundf(top), width, height, 1, 1, 1, alpha)) {
        bridge.destroy(bridge.ctx, layer->canvas);
        *layer = (Layer){0};
    } else
        painted |= 1u << lane;
}

typedef struct {
    float phase, scale, compression, alpha, travel;
} LyricWheel;

/* LyricLine wheel from RadioLyricsOverlay.qml: pastLyricScale .60, nextLyricScale .66, 38 degree steps,
   sin/cos orthographic projection, 76 degree clamp. */
static LyricWheel lyric_wheel(float phase)
{
    LyricWheel wheel = {0};
    float angle = phase * 38.0f;
    if (angle > 76)
        angle = 76;
    if (angle < -76)
        angle = -76;
    float radian = angle * 0.0174533f;
    float travel = sinf(radian) / sinf(38.0f * 0.0174533f);
    float front = fmaxf(0, 1 - fabsf(phase));
    float wheel_scale = 1 - (1 - 0.66f) * (1 - front) - (0.66f - 0.60f) * fmaxf(0, fminf(1, -phase));
    /* LyricLine opacity: (1 - min(1,|phase|)*(phase<0 ? .74 : .44)) * clamp(0,1,2-|phase|). */
    float fade = 1 - fminf(1, fabsf(phase)) * (phase < 0 ? 0.74f : 0.44f);
    float tail = fmaxf(0, fminf(1, 2 - fabsf(phase)));
    wheel.phase = phase;
    wheel.scale = wheel_scale;
    wheel.compression = cosf(radian);
    wheel.alpha = fade * tail;
    wheel.travel = travel;
    return wheel;
}

/* RadioLyricsOverlay.qml lyricsContrastVeil Canvas (L485-515): one feathered alpha veil behind the lyrics
   and the metadata column. Side lyrics use a horizontal gradient 0/.05/.13/.24 (mirrored for left) with
   a 24 px vertical feather; bottom lyrics use a vertical gradient 0/.18/.18/0 with a 24 px horizontal
   feather. The whole veil is a single cached RGBA texture (RGB black, CPU alpha per texel), so no grid
   cells, stripes or alpha steps can appear; it is rebuilt only when its pixel size or mode changes. */
enum { VEIL_TEX_MAX = 512 };
static uint32_t veil_canvas;
static int veil_w, veil_h;
static uint64_t veil_key;
static bool veil_ready;
static uint8_t veil_pixels[VEIL_TEX_MAX * VEIL_TEX_MAX * 4];

static float veil_feather(float u, float edge)
{
    if (edge <= 0)
        return 1;
    if (u < edge)
        return u / edge;
    if (u > 1 - edge)
        return (1 - u) / edge;
    return 1;
}

static void veil_release(void)
{
    if (veil_canvas && bridge.destroy)
        bridge.destroy(bridge.ctx, veil_canvas);
    veil_canvas = 0;
    veil_w = veil_h = 0;
    veil_key = 0;
    veil_ready = false;
}

static void lyrics_veil(Box area, bool horizontal, bool right_side)
{
    if (!bridge.create || !bridge.update || !bridge.draw || area.width < 1 || area.height < 1)
        return;
    int aw = max(1, (int)roundf(area.width)), ah = max(1, (int)roundf(area.height));
    uint64_t key = ((uint64_t)aw << 32) | ((uint64_t)ah << 2) | (horizontal ? 2u : 0) | (right_side ? 1u : 0);
    if (key != veil_key || !veil_canvas) {
        float scale = fminf(1.0f, (float)VEIL_TEX_MAX / (float)max(aw, ah));
        int tw = max(1, (int)lroundf((float)aw * scale)), th = max(1, (int)lroundf((float)ah * scale));
        float edge_x = fminf(0.2f, 24.0f / (float)aw), edge_y = fminf(0.2f, 24.0f / (float)ah);
        for (int y = 0; y < th; ++y) {
            float uy = ((float)y + 0.5f) / (float)th;
            float gy = horizontal
                ? (uy < 0.35f ? 0.18f * uy / 0.35f : uy < 0.65f ? 0.18f : 0.18f * (1 - (uy - 0.65f) / 0.35f))
                : veil_feather(uy, edge_y);
            for (int x = 0; x < tw; ++x) {
                float ux = ((float)x + 0.5f) / (float)tw;
                float gx;
                if (horizontal)
                    gx = veil_feather(ux, edge_x);
                else if (right_side)
                    gx = ux < 0.35f ? 0.05f * ux / 0.35f
                       : ux < 0.65f ? 0.05f + 0.08f * (ux - 0.35f) / 0.30f
                       : 0.13f + 0.11f * (ux - 0.65f) / 0.35f;
                else
                    gx = ux < 0.35f ? 0.24f - 0.11f * ux / 0.35f
                       : ux < 0.65f ? 0.13f - 0.08f * (ux - 0.35f) / 0.30f
                       : 0.05f - 0.05f * (ux - 0.65f) / 0.35f;
                uint8_t *pixel = veil_pixels + ((size_t)y * tw + x) * 4;
                pixel[0] = pixel[1] = pixel[2] = 0;
                pixel[3] = (uint8_t)(fminf(1.0f, fmaxf(0.0f, gx * gy)) * 255.0f + 0.5f);
            }
        }
        if (veil_canvas && (veil_w != tw || veil_h != th)) {
            if (bridge.destroy)
                bridge.destroy(bridge.ctx, veil_canvas);
            veil_canvas = 0;
        }
        if (!veil_canvas)
            veil_canvas = bridge.create(bridge.ctx, (uint32_t)tw, (uint32_t)th);
        veil_w = tw;
        veil_h = th;
        veil_key = key;
        veil_ready = false;
        if (!veil_canvas)
            return;
        if (!bridge.update(bridge.ctx, veil_canvas, veil_pixels,
                           (uint32_t)((size_t)tw * th * 4), (uint32_t)(tw * 4))) {
            if (bridge.destroy)
                bridge.destroy(bridge.ctx, veil_canvas);
            veil_canvas = 0;
            return;
        }
        veil_ready = true;
    }
    if (!veil_ready)
        return;
    if (!bridge.draw(bridge.ctx, veil_canvas, roundf(area.left), roundf(area.top), (float)aw, (float)ah,
                     1, 1, 1, 1))
        veil_release();
}

/* ReadingBand (RadioLyricsOverlay.qml L281-314, L441-474): side-column continuation window for long
   lyrics. Independent layer: wheel layout, easing and neighbour lines stay untouched; only the ACTIVE
   line is replaced by a 2-line window that scrolls through the wrapped text on the cue's budget. */
typedef struct {
    uint64_t cue_id;     /* captured once per cue; 0 = idle */
    uint64_t style;      /* text/scale/colour key of the cached band pixels */
    int32_t available;   /* budget captured at cue entry; the 2400 ms gate is never re-checked mid-cue */
    int extra, band_w, window_h, slice;
    uint64_t start;
    uint32_t canvas;
} ReadingBand;

static ReadingBand reading;
static uint8_t reading_pixels[CANVAS_WIDTH * CANVAS_HEIGHT * 4];
static uint8_t reading_frame[CANVAS_WIDTH * CANVAS_HEIGHT * 4];

/* Drop only the GPU canvas and its size (text/style change); the captured cue budget keeps running. */
static void reading_drop_canvas(void)
{
    if (reading.canvas && bridge.destroy)
        bridge.destroy(bridge.ctx, reading.canvas);
    reading.canvas = 0;
    reading.band_w = reading.window_h = 0;
    reading.slice = -1;
}

static void reading_release(void)
{
    reading_drop_canvas();
    reading = (ReadingBand){0};
    reading.slice = -1;
}

/* SequentialAnimation (QML L450-459): pause availableMs*(extra>0 ? .28 : .42), then progress 0->1 over
   min(availableMs*.52, 420+extra*420) ms, Linear when extra lines exist else InOutCubic. */
static float reading_progress(uint64_t now)
{
    if (!reading.cue_id)
        return 0;
    uint64_t age = now > reading.start ? now - reading.start : 0;
    uint64_t pause = (uint64_t)(reading.available * (reading.extra > 0 ? 0.28f : 0.42f));
    uint64_t duration = (uint64_t)fminf(reading.available * 0.52f, 420.0f + reading.extra * 420.0f);
    if (age <= pause)
        return 0;
    if (!duration)
        return 1;
    float t = fminf(1.0f, (float)(age - pause) / (float)duration);
    return reading.extra > 0 ? t : ease_in_out_cubic(t);
}

/* Cache the ACTIVE line's raster once per text/style change. hud_rasterize() writes the shared rgba
   buffer, so its rows are copied out immediately and never read again from the shared buffer. */
static bool reading_prepare(const Caption *caption, int band_w, int window_h)
{
    if (reading.canvas && (reading.band_w != band_w || reading.window_h != window_h))
        reading_drop_canvas();
    reading.band_w = band_w;
    reading.window_h = window_h;
    reading.slice = -1;
    if (!reading.canvas)
        reading.canvas = bridge.create(bridge.ctx, (uint32_t)band_w, (uint32_t)window_h);
    if (!reading.canvas)
        return false;
    lyric_face = true;
    lyric_right = layers[ACTIVE].right_aligned;
    foreground = layers[ACTIVE].color;
    Caption copy = *caption;
    const uint8_t *pixels = hud_rasterize(&copy, false);
    if (!pixels) {
        reading_drop_canvas();
        return false;
    }
    for (int row = 0; row < CANVAS_HEIGHT; ++row)
        memcpy(reading_pixels + (size_t)row * band_w * 4, pixels + (size_t)row * CANVAS_WIDTH * 4,
               (size_t)band_w * 4);
    return true;
}

static bool reading_draw(int mode, float edge_x, float center_y, float sx, float sy, float alpha)
{
    Layer *layer = layers + ACTIVE;
    if (!reading.canvas || alpha <= 0 || !layer->canvas || !layer->band_count)
        return false;
    float left_edge = 18.0f, right_edge = 18.0f + (float)layer->width;
    float left = mode == 1 ? edge_x - right_edge * sx
               : mode == 2 ? edge_x - (left_edge + right_edge) / 2.0f * sx
               : edge_x - left_edge * sx;
    /* The band window is the line's displayed text block (QML ReadingBand height = head + bands), so it
       centres on the line centre like a normal row instead of anchoring to the hidden full block. */
    float top = center_y - (float)reading.window_h * 0.5f * sy;
    /* The cached canvas holds the mainBand rows then the sourceBand rows, so both windows share one
       progress but scroll by their own block height (QML L461-473). */
    if (!bridge.draw(bridge.ctx, reading.canvas, roundf(left), roundf(top),
                     (float)reading.band_w * sx, (float)reading.window_h * sy, 1, 1, 1, alpha)) {
        reading_drop_canvas();
        return false;
    }
    return true;
}

static void lyrics(const vise_draw_api_v1 *draw, Geometry *geometry, Scene *scene)
{
    Channel *channel = &scene->layout.channels[SONG];
    bool editing = scene->edit.open;
    if ((!editing && (!channel->enabled || !channel->opacity)) || !scene->frame.lines[ACTIVE].alpha)
        return;
    float shift = fmaxf(0, fminf(1, scene->frame.shift));
    if (!editing) {
        /* Drive the scroll from the local frame clock instead of the 90 ms audio-clock sync, so the
           transition advances every rendered frame with a quintic ease (no 90 ms stair-stepping). */
        const Caption *active = &scene->frame.lines[ACTIVE];
        static char last_zh[MAX_TEXT], last_en[MAX_TEXT];
        static bool have_active, shift_running;
        static uint64_t shift_start;
        if (active->alpha > 0) {
            if (!have_active) {
                have_active = true;
                strcpy(last_zh, active->zh);
                strcpy(last_en, active->original);
            } else if (strcmp(last_zh, active->zh) != 0 || strcmp(last_en, active->original) != 0) {
                strcpy(last_zh, active->zh);
                strcpy(last_en, active->original);
                shift_start = scene->time_ms;
                shift_running = true;
            }
            if (shift_running) {
                const uint64_t duration = 380;
                uint64_t age = scene->time_ms > shift_start ? scene->time_ms - shift_start : 0;
                if (age >= duration) {
                    shift = 0;
                    shift_running = false;
                } else {
                    float progress = (float)age / (float)duration;
                    /* Behavior on scrollIndex: 380 ms, Easing.InOutCubic. */
                    shift = 1 - ease_in_out_cubic(progress);
                }
            } else {
                shift = 0;
            }
        }
    }
    /* mainFontPx [26,30,34] at sizePreset 1 => 30 px; ViceWave size 27 is the default scale. */
    text_px_scale = geometry->height / 1080 * channel->size / 27 * (30.0f / 32.0f);
    if (text_px_scale < 0.2f)
        text_px_scale = 0.2f;
    float unit = 1.0f;
    static const unsigned wheel[3] = {PREVIOUS, ACTIVE, UPCOMING};
    float ready[LANE_COUNT] = {0};
    float widest = 0;
    for (unsigned index = 0; index < 3; ++index) {
        unsigned lane = wheel[index];
        Channel look = *channel;
        /* RadioLyricsOverlay.qml: current #FAFAFA, neighbour #E5E5E5. */
        look.color = lane == ACTIVE ? 0xFAFAFA : 0xE5E5E5;
        if (strcmp(scene->frame.lines[lane].zh, scene->frame.lines[ACTIVE].zh) == 0 &&
            strcmp(scene->frame.lines[lane].original, scene->frame.lines[ACTIVE].original) == 0)
            look.color = 0xFAFAFA;
        if(channel->color!=0xffffff)look.color=channel->color;
        if (!prepare(&layers[lane], &scene->frame.lines[lane], &look, false))
            continue;
        ready[lane] = 1;
        widest = fmaxf(widest, (float)(layers[lane].width + 36));
    }
    if (!ready[ACTIVE])
        return;
    float width = geometry->width, height = geometry->height;
    float align = fmaxf(-1, fminf(1, (channel->horizontal - 50) / 32.0f));
    float padding = 18 * unit;
    float margin = fmaxf(0, width * 0.015f - padding);
    int anchor_right = align >= 0;
    bool horizontal_mode = channel->horizontal >= 38 && channel->horizontal <= 62;
    /* Metadata canvas keeps design px (mainFontPx 30 at sizePreset 1) and is scaled by `design`, the same
       factor as the lyric pixel scale. */
    float design = height / 1080.0f * channel->size / 27.0f;
    /* ReadingBand: continuation scroll for long side-column lyrics (RadioLyricsOverlay.qml). All gates
       (editing, bottom row mode, missing budget, short text, resource failure) fall back to normal paint. */
    Layer *active_layer = layers + ACTIVE;
    const CueBudget *budget = &scene->frame.lyrics_budget;
    int band_count = active_layer->band_count;
    int worst_extra = 0, window_total = 0;
    bool long_text = false;
    for (int index = 0; index < band_count && index < 2; ++index) {
        const LyricBand *part = active_layer->bands + index;
        if (part->line_h <= 0)
            continue;
        int window = min(part->block_h, 2 * part->line_h);
        window_total += window;
        if (part->block_h > window) {
            long_text = true;
            int more = part->lines > 4 ? part->lines - 4 : 0;
            if (more > worst_extra)
                worst_extra = more;
        }
    }
    bool band = !editing && !horizontal_mode && long_text;
    if (band && budget->cue_id == 0)
        band = false;
    if (band && reading.cue_id != budget->cue_id) {
        /* The 2400 ms gate is a start condition only: once captured the window stays for the whole cue,
           so a cue near its end never folds back into a full-height block. */
        if (budget->remaining_ms >= 2400) {
            reading.cue_id = budget->cue_id;
            reading.available = budget->remaining_ms;
            reading.extra = worst_extra;
            reading.start = scene->time_ms;
        } else
            band = false;
    }
    if (!band && !editing && reading.cue_id)
        reading.cue_id = 0;
    if (band) {
        int band_w = min(CANVAS_WIDTH, 18 + active_layer->width + 24);
        uint64_t style = budget->cue_id ^ ((uint64_t)(text_px_scale * 1000.0f) << 32) ^ (uint64_t)channel->color
            ^ ((uint64_t)channel->language << 56) ^ ((uint64_t)active_layer->right_aligned << 60);
        if (reading.style != style || reading.band_w != band_w || reading.window_h != window_total ||
            !reading.canvas) {
            reading.style = style;
            if (!reading_prepare(&scene->frame.lines[ACTIVE], band_w, window_total))
                band = false;
        }
    }
    /* Displayed heights (RadioLyricsOverlay.qml LyricLine.textHeight): while ReadingBand runs, the ACTIVE
       line is its visible two-line window, so hidden wrapped lines never widen the row pitch; neighbours
       use their own text height, and past lines scale .60 / next lines scale .66. */
    float active_h = (float)((band ? window_total : active_layer->height) + 16) * unit;
    float past_h = (float)((ready[PREVIOUS] ? layers[PREVIOUS].height : 0) + 16) * unit * 0.60f;
    float next_h = (float)((ready[UPCOMING] ? layers[UPCOMING].height : 0) + 16) * unit * 0.66f;
    float neighbor_h = fmaxf(fmaxf(past_h, next_h), 16 * unit * 0.66f);
    float visible_h = active_h + 2 * neighbor_h + 16 * unit;
    float visible_w = widest * unit;
    float slot_w=fminf(width,(horizontal_mode?1076.f:360.f)*fminf(width/1920,height/1080)*channel->size/27.f);
    float left=(width-slot_w)*channel->horizontal/100.f;
    visible_w=slot_w;
    float top = inside(height * channel->vertical / 100 - visible_h / 2, visible_h, height);
    if(editing){
        float zoom=fminf(fminf(width/1920,height/1080)*channel->size/27.f,width/(horizontal_mode?1120.f:410.f));
        float focus=(horizontal_mode?50.f:247.f)*zoom, extent=(horizontal_mode?100.f:416.f)*zoom;
        top=edge_position(height*channel->vertical/100-focus,extent,height)+focus-visible_h/2;
        top=edge_position(top,visible_h,height);
    }
    Box block = {left, top, visible_w, visible_h};
    if (!editing && !place(geometry, &block, margin))
        return;
    geometry->groups[SONG] = block;
    /* Song metadata column (RadioLyricsOverlay.qml metaColumn): rendered before the veil so the veil
       bounds include it, then drawn above the lyrics. */
    const SongMeta *meta = song_meta_resolve(scene);
    static const SongMeta unknown={0,"Radio",""};
    if (!meta && !editing && !scene->preview) meta=&unknown;
    bool have_meta = meta && (meta->title[0] || meta->artist[0]);
    bool left_side = !anchor_right;
    if(editing && horizontal_mode) have_meta=false;
    if (have_meta && (meta_key != meta->key || !meta_canvas || !meta_width || meta_left != left_side))
        meta_render(meta, left_side, meta->key);
    float meta_canvas_left = left_side
        ? block.left - 6 * design
        : block.left + block.width + 4 * design - (float)(CANVAS_WIDTH - 6) * design;
    float meta_top = block.top - (meta_height + 10) * design;
    if (meta_top < height * 0.025f)
        meta_top = height * 0.025f;
    /* lyricsContrastVeil contrastGeometry: lyrics box plus metadata column, padded 18 design px and clamped
       to the stage; side lyrics extend to the screen edge they are anchored to. */
    {
        float pad = 18 * unit;
        float content_left = block.left, content_right = block.left + block.width;
        float content_top = block.top, content_bottom = block.top + block.height;
        if (have_meta && meta_width) {
            float meta_edge = meta_canvas_left + (left_side ? 6 : CANVAS_WIDTH-6-meta_width) * design;
            content_left = fminf(content_left, meta_edge);
            content_right = fmaxf(content_right, meta_edge + (float)meta_width * design);
            content_top = fminf(content_top, meta_top);
            content_bottom = fmaxf(content_bottom, meta_top + (float)meta_height * design);
        }
        float veil_left = horizontal_mode || anchor_right ? fmaxf(0, content_left - pad) : 0;
        float veil_right = horizontal_mode || !anchor_right ? fminf(width, content_right + pad) : width;
        float veil_top = fmaxf(0, content_top - pad);
        float veil_bottom = fminf(height, content_bottom + pad);
        Box veil = {veil_left, veil_top, fmaxf(0, veil_right - veil_left), fmaxf(0, veil_bottom - veil_top)};
        lyrics_veil(veil, horizontal_mode, anchor_right);
    }
    int mode = horizontal_mode ? 2 : anchor_right;
    float edge_x = horizontal_mode ? block.left + block.width / 2
                 : anchor_right ? block.left + block.width : block.left;
    float center_y = block.top + block.height / 2;
    /* rowHeight from RadioLyricsOverlay.qml: min(active/2 + neighbour/2 + 16, remaining). */
    float row_step = fminf(active_h / 2 + neighbor_h / 2 + 16 * unit,
                           fmaxf(0, (block.height - neighbor_h - 8 * unit) / 2));
    if (row_step < 1)
        row_step = active_h * 0.94f;
    float opacity = channel->opacity / 100.0f;
    if (editing && (!channel->enabled || opacity < 0.2f))
        opacity = 0.23f;
    if (band) {
        /* mainBand / sourceBand share one progress but scroll by their own (block - window) travel. */
        float progress = reading_progress(scene->time_ms);
        int offsets[2] = {0, 0}, key = 0;
        for (int index = 0; index < band_count && index < 2; ++index) {
            const LyricBand *part = active_layer->bands + index;
            int window = min(part->block_h, 2 * part->line_h);
            int travel = part->block_h - window;
            offsets[index] = part->line_h > 0 && travel > 0 ? (int)((float)travel * progress + 0.5f) : 0;
            key = key * 1000 + offsets[index];
        }
        if (key != reading.slice) {
            int row = 0;
            bool ok = true;
            for (int index = 0; index < band_count && index < 2 && ok; ++index) {
                const LyricBand *part = active_layer->bands + index;
                int window = part->line_h > 0 ? min(part->block_h, 2 * part->line_h) : 0;
                for (int y = 0; y < window; ++y) {
                    int source = part->top + offsets[index] + y;
                    if (source < 0 || source >= CANVAS_HEIGHT) {
                        ok = false;
                        break;
                    }
                    memcpy(reading_frame + (size_t)(row + y) * reading.band_w * 4,
                           reading_pixels + (size_t)source * reading.band_w * 4,
                           (size_t)reading.band_w * 4);
                }
                row += window;
            }
            if (!ok || row != reading.window_h ||
                !bridge.update(bridge.ctx, reading.canvas, reading_frame,
                               (uint32_t)((size_t)reading.band_w * reading.window_h * 4),
                               (uint32_t)(reading.band_w * 4)))
                band = false;
            else
                reading.slice = key;
        }
    }
    for (unsigned index = 0; index < 3; ++index) {
        unsigned lane = wheel[index];
        if (!ready[lane])
            continue;
        LyricWheel line = lyric_wheel((float)index - 1 + shift);
        if (line.alpha <= 0.002f)
            continue;
        /* Side columns (right/left) use sideFitScale with no foreshortening (inSideColumn).
           Horizontal (bottom) rows foreshorten along x; top rows along y. */
        float compression = horizontal_mode ? line.compression : 1.0f;
        float sx = unit * line.scale * compression;
        float sy = unit * line.scale;
        /* The ACTIVE line is laid out by its ReadingBand window height while that runs. */
        int shown_h = band && lane == ACTIVE ? window_total : layers[lane].height;
        float scaled_h = (float)(shown_h + 16) * sy;
        float cy = center_y + (horizontal_mode ? 0 : line.travel * row_step);
        float high = cy - scaled_h / 2, low = cy + scaled_h / 2;
        if (high < block.top)
            cy += block.top - high;
        if (low > block.top + block.height)
            cy -= low - (block.top + block.height);
        float cx = horizontal_mode ? edge_x + line.travel * block.width * 0.375f : edge_x;
        float alpha = opacity * line.alpha * scene->frame.lines[lane].alpha;
        if (band && lane == ACTIVE && reading_draw(mode, cx, cy, sx, sy, alpha)) {
            painted |= 1u << ACTIVE;
            continue;
        }
        paint_lyric(lane, mode, cx, cy, sx, sy, alpha);
    }
    if (have_meta && meta_canvas && meta_width) {
        float meta_alpha = opacity * scene->frame.lines[ACTIVE].alpha;
        if (!bridge.draw(bridge.ctx, meta_canvas, roundf(meta_canvas_left), roundf(meta_top),
                    (float)CANVAS_WIDTH * design, (float)CANVAS_HEIGHT * design, 1, 1, 1, meta_alpha)) {
            if (bridge.destroy) bridge.destroy(bridge.ctx,meta_canvas);
            meta_canvas=0;
        }
        /* Equalizer per RadioLyricsOverlay.qml L545-574: songEqualizer 21x15 (mainFontPx*.5) sits at
           y = max(0, songTitle.baselineOffset - height*.9), so the bars share the title baseline; 4 bars
           x = index*6, width 3, height 15*level, color #C4C4C8 @.7, 140 ms Timer stepping the 12-level
           sequence by 3 per bar with an InOutSine 140 ms height Behavior. */
        if (draw && draw->draw_rect && meta_alpha > 0) {
            static const float levels[12] = {.25f, .6f, 1, .7f, .35f, .8f, .45f, .95f, .55f, .3f, .75f, .5f};
            float bars_x = left_side ? (6.0f + (float)meta_title_width + 12.0f)
                                     : (float)(CANVAS_WIDTH - 6 - meta_width);
            int phase = (int)((scene->time_ms / 140) % 12);
            float tick = ease_in_out_sine((float)(scene->time_ms % 140) / 140.0f);
            const float eq_h = 15.0f; /* mainFontPx*.5 at sizePreset 1 */
            float eq_y = (float)meta_baseline - eq_h * 0.9f;
            if (eq_y < 0)
                eq_y = 0;
            float eq_bottom = meta_top + (eq_y + eq_h) * design;
            for (int bar = 0; bar < 4; ++bar) {
                int now_index = (phase + bar * 3) % 12;
                int old_index = (phase + 11 + bar * 3) % 12;
                float level = levels[old_index] + (levels[now_index] - levels[old_index]) * tick;
                float high = eq_h * level * design;
                draw->draw_rect(draw->ctx, meta_canvas_left + (bars_x + bar * 6.0f) * design,
                    eq_bottom - high, 3.0f * design, high, 196.0f / 255.0f,
                    196.0f / 255.0f, 200.0f / 255.0f, 0.70f * meta_alpha, 0);
            }
        }
    }
}

static bool upload_panel(uint32_t canvas, uint8_t alpha)
{
    GdiFlush();
    for (unsigned pos = 0; pos < CANVAS_HEIGHT * CANVAS_WIDTH; ++pos) {
        uint32_t rgb = mask[pos];
        rgba[4 * pos] = (uint8_t)(rgb >> 16);
        rgba[4 * pos + 1] = (uint8_t)(rgb >> 8);
        rgba[4 * pos + 2] = (uint8_t)rgb;
        rgba[4 * pos + 3] = rgb ? alpha : 0;
    }
    return bridge.update(bridge.ctx, canvas, rgba, sizeof rgba, CANVAS_WIDTH * 4);
}

static void diagnostics(const Geometry *geometry, const TraceView *view)
{
    if (!view->visible || !create_surface())
        return;
    if (!monitor)
        monitor = bridge.create(bridge.ctx, CANVAS_WIDTH, CANVAS_HEIGHT);
    if (!monitor)
        return;
    if (memcmp(view, &last_trace, sizeof *view)) {
        memset(mask, 0, sizeof rgba);
        mask_top = rgba_top = 0;
        mask_bottom = rgba_bottom = CANVAS_HEIGHT;
        panel_trace(context, fonts[4], fonts[2], view);
        if (!upload_panel(monitor, 229))
            return;
        last_trace = *view;
    }
    float scale = fminf(geometry->height / 1080, geometry->width * 0.46f / TRACE_WIDTH);
    float margin = geometry->width * 0.025f;
    Box area = {margin, geometry->height * 0.37f, TRACE_WIDTH * scale, TRACE_HEIGHT * scale};
    Box original = area;
    if (!place(geometry, &area, margin) || intersects(area, geometry->groups[SONG])) {
        area = original;
        for (unsigned slot = 0; slot < 4; ++slot) {
            Box candidate = original;
            candidate.top = geometry->height * (slot < 2 ? 0.06f : 0.66f);
            if (slot % 2)
                candidate.left = geometry->width - margin - candidate.width;
            if (available(geometry, candidate, margin) && !intersects(candidate, geometry->groups[SONG])) {
                area = candidate;
                break;
            }
        }
    }
    if (!bridge.draw(bridge.ctx, monitor, area.left, area.top, CANVAS_WIDTH * scale, CANVAS_HEIGHT * scale,
                     1, 1, 1, 1)) {
        bridge.destroy(bridge.ctx, monitor);
        monitor = 0;
        last_trace.visible = false;
    }
}

static bool same_editor_view(const EditorView *first, const EditorView *second)
{
    return first->open == second->open && first->undo == second->undo &&
        first->redo == second->redo && first->failed == second->failed &&
        first->cursor == second->cursor && first->group == second->group &&
        first->hover == second->hover && first->panel_x == second->panel_x &&
        first->panel_y == second->panel_y && first->mouse_x == second->mouse_x &&
        first->mouse_y == second->mouse_y;
}

static bool same_channel(const Channel *first, const Channel *second)
{
    return first->horizontal == second->horizontal && first->vertical == second->vertical &&
        first->size == second->size && first->opacity == second->opacity &&
        first->language == second->language && first->enabled == second->enabled &&
        first->color == second->color;
}

static void tools(const vise_draw_api_v1 *draw, const Geometry *geometry, const Scene *scene)
{
    if (!create_surface())
        return;
    EditorView view = scene->edit;
    view.card_bg=scene->layout.card_bg;
    Channel channel = scene->layout.channels[view.group];
    Box panel = editor_panel(&view, geometry);
    panel_selection(draw, geometry, &view);
    if(scene->qt_panel) return;
    if(view.group==DISPATCHES && view.police_radio){
        channel.color=scene->layout.radio_color;
        channel.size=scene->layout.radio_size;
        channel.horizontal=scene->layout.radio_x;
        channel.vertical=scene->layout.radio_y;
    }
    view.mouse_x = view.mouse_y = view.panel_x = view.panel_y = 0;
    if (!toolbox)
        toolbox = bridge.create(bridge.ctx, CANVAS_WIDTH, CANVAS_HEIGHT);
    if (!toolbox)
        return;
    if (last_view.card_bg!=view.card_bg || last_view.binding!=view.binding || last_view.bind_error!=view.bind_error || memcmp(last_view.shown_keys,view.shown_keys,sizeof view.shown_keys) || !same_editor_view(&last_view, &view) || !same_channel(&last_channel, &channel)) {
        memset(mask, 0, sizeof rgba);
        mask_top = rgba_top = 0;
        mask_bottom = rgba_bottom = CANVAS_HEIGHT;
        panel_render(context, fonts[4], fonts[2], &view, &channel);
        if (!upload_panel(toolbox, 249))
            return;
        last_view = view;
        last_channel = channel;
    }
    float scale = panel.width / PANEL_WIDTH;
    if (!bridge.draw(bridge.ctx, toolbox, panel.left, panel.top, CANVAS_WIDTH * scale,
                     CANVAS_HEIGHT * scale, 1, 1, 1, 1)) {
        bridge.destroy(bridge.ctx, toolbox);
        toolbox = 0;
        last_view.open = false;
    }
    panel_cursor(draw, &scene->edit);
}

/* Render-thread only. Never carry synthetic police facts into live gameplay. */
static uint64_t preview_generation;
static unsigned preview_last, preview_ms_last;
static void preview_boundary(const Scene *s)
{
    if (preview_generation != s->preview_generation || preview_last != s->preview ||
        s->preview_ms < preview_ms_last) {
        status_clear();
        status_signature = 0;
        memset(rows, 0, sizeof rows);
        memset(plate_keys, 0, sizeof plate_keys);
        memset(status_shifts, 0, sizeof status_shifts);
        memset(obstacle_x, 0, sizeof obstacle_x);
        memset(obstacle_y, 0, sizeof obstacle_y);
        card_width_motion = card_height_motion = (Spring){0};
        was_animated = false;
        reading_release();
        preview_generation = s->preview_generation;
        preview_last = s->preview;
    }
    preview_ms_last = s->preview_ms;
}

static void preview_overlay(const vise_draw_api_v1 *draw, Scene *s, float w, float h)
{
    unsigned ms = s->preview_ms;
    if (s->preview == 4 && ((ms >= 2000 && ms < 5000) || (ms >= 7000 && ms < 10000))) {
        bool full = ms >= 7000;
        TopObstacle o = {.valid=true, .left=full ? 0 : w*.35f, .top=h*.80f,
            .width=full ? w : w*.20f, .height=h*.20f};
        s->frame.obstacle = o;
        if (draw->draw_rect)
            draw->draw_rect(draw->ctx,o.left,o.top,o.width,o.height,1,.32f,.12f,.32f,0);
    }
    if (draw->draw_text || draw->draw_text_px) {
        const char *name = s->preview == 1 ? "Dialogue" : s->preview == 2 ? "Lyrics" :
            s->preview == 3 ? "Police" : "Obstacle";
        char label[160];
        snprintf(label,sizeof label,"HUD %s | %u %s | %u.%us | %.0fx%.0f | Ctrl+Alt+U Exit",
            s->preview_pinned ? "REPEAT" : "AUTO",s->preview,name,ms/1000,ms/100%10,w,h);
        if (s->preview == 3) {
            const char *mode = s->police_renderer == 1 ? "FIXED" :
                s->density == 0 ? "A OLD" : s->density == 1 ? "B HUD" : "C CLIENT";
            snprintf(label,sizeof label,"%s | %s%s %s | %s %ux%u | Ctrl+Alt+P",
                s->police_hold ? "HOLD" : "POLICE",
                police_mode == 2 ? "DW" : police_mode == 1 ? "GDI2" : "GDI",
                police_mode != s->police_renderer ? " fallback" : dw_fallback ? " mixed" : "",
                s->police_large ? "Large" : "Normal", mode,
                (unsigned)(police_cw/reduce_by),(unsigned)(police_ch/reduce_by));
            if (draw->draw_text_px) {
                char info[160];
                snprintf(info,sizeof info,"HUD %.0fx%.0f | Client %ux%u | Physical %ux%u | Window DPI %u",
                    w,h,s->client_w,s->client_h,s->physical_w,s->physical_h,s->window_dpi);
                if (draw->draw_rect)
                    draw->draw_rect(draw->ctx,w*.20f,h*.060f,w*.60f,h*.036f,.06f,.07f,.11f,.88f,3);
                draw->draw_text_px(draw->ctx,roundf(w*.5f),roundf(h*.061f),
                    (vise_str_view_t){info,strlen(info)},roundf(fminf(w/102,h/58)),
                    VISE_TEXT_WEIGHT_REGULAR,1,1,1,1,VISE_TEXT_ALIGN_CENTER);
            }
        }
        if (draw->draw_rect)
            draw->draw_rect(draw->ctx,w*.20f,h*.015f,w*.60f,h*.045f,.06f,.07f,.11f,.88f,5);
        vise_str_view_t line = {label,strlen(label)};
        if (draw->draw_text_px)
            draw->draw_text_px(draw->ctx,roundf(w*.5f),roundf(h*.024f),line,
                roundf(fminf(w/96,h/54)),VISE_TEXT_WEIGHT_SEMIBOLD,1,1,1,1,VISE_TEXT_ALIGN_CENTER);
        else
            draw->draw_text(draw->ctx,w*.5f,h*.021f,line,
                fminf(w/1600,h/900),1,1,1,1,VISE_TEXT_ALIGN_CENTER);
    }
}

void VISE_CALL hud_draw(void *user, const vise_draw_api_v1 *draw)
{
    (void)user;
    if (!draw || draw->size < sizeof *draw || draw->viewport_width <= 0 || draw->viewport_height <= 0)
        return;
    AcquireSRWLockShared(&lifecycle);
    if (!hud_ready) {
        ReleaseSRWLockShared(&lifecycle);
        return;
    }
    AcquireSRWLockShared(&guard);
    Scene scene = current;
    Box previous_secondary = viewport.width == draw->viewport_width && viewport.height == draw->viewport_height
        ? viewport.occupied[SECONDARY] : (Box){0};
    ReleaseSRWLockShared(&guard);
    Geometry geometry = {.width = draw->viewport_width, .height = draw->viewport_height};
    painted = 0;
    if (scene.hide_hud) {
        ReleaseSRWLockShared(&lifecycle);
        return;
    }
    preview_boundary(&scene);
    if (scene.preview && scene.preview != 3)
        preview_overlay(draw, &scene, geometry.width, geometry.height);
    subtitles(draw, &geometry, &scene, previous_secondary);
    if (scene.preview == 3)
        preview_overlay(draw, &scene, geometry.width, geometry.height);
    lyrics(draw, &geometry, &scene);
    PaintTrace result = {0};
    if (scene.edit.open)
        tools(draw, &geometry, &scene);
    else if (scene.trace.enabled) {
        diagnostics(&geometry, &scene.trace);
        result.time = scene.time_ms;
        result.painted = painted;
        for (unsigned lane = 0; lane < LANE_COUNT; ++lane) {
            if (scene.frame.lines[lane].alpha <= 0 || lane == LEAVING || lane == PREVIOUS || lane == UPCOMING)
                continue;
            unsigned group = lane < DISPATCH ? DIALOGUE : lane < PROGRAM ? DISPATCHES : lane == PROGRAM ? BROADCAST : SONG;
            Channel channel = scene.layout.channels[group];
            result.expected |= 1u << lane;
            if (!channel.enabled || !channel.opacity)
                result.disabled |= 1u << lane;
        }
    }
    AcquireSRWLockExclusive(&guard);
    viewport = geometry;
    receipt = result;
    ReleaseSRWLockExclusive(&guard);
    ReleaseSRWLockShared(&lifecycle);
}

void hud_close(void)
{
    AcquireSRWLockExclusive(&lifecycle);
    hud_ready = false;
    preview_generation = preview_last = preview_ms_last = 0;
    reading_release();
    memset(rows, 0, sizeof rows);
    memset(obstacle_x, 0, sizeof obstacle_x);
    memset(obstacle_y, 0, sizeof obstacle_y);
    was_animated = false;
    if (toolbox && bridge.destroy)
        bridge.destroy(bridge.ctx, toolbox);
    if (monitor)
        bridge.destroy(bridge.ctx, monitor);
    monitor = 0;
    last_trace.visible = false;
    receipt = (PaintTrace){0};
    toolbox = 0;
    last_view = (EditorView){0};
    last_channel = (Channel){0};
    if (status_canvas && bridge.destroy)
        bridge.destroy(bridge.ctx, status_canvas);
    status_canvas = 0;
    memset(facts, 0, sizeof facts);
    memset(plate_keys, 0, sizeof plate_keys);
    status_shown = false;
    for (unsigned index = 0; index < LANE_COUNT; ++index) {
        if (layers[index].canvas && bridge.destroy)
            bridge.destroy(bridge.ctx, layers[index].canvas);
        layers[index] = (Layer){0};
    }
    for (unsigned slot=0;slot<DISPATCH_ROWS;++slot)
        ticker_release(tickers+slot);
    police_dw_close();
    dw_ready = dw_tried = false;
    if (pdc) SelectObject(pdc, GetStockObject(SYSTEM_FONT));
    for (unsigned index = 0; index < P_FONT_COUNT; ++index) {
        DeleteObject(police_cjk[index]);
        DeleteObject(police_latin[index]);
        police_cjk[index] = NULL;
        police_latin[index] = NULL;
    }
    if (pdc) {
        SelectObject(pdc, pold_bitmap);
        DeleteObject(pbitmap);
        DeleteDC(pdc);
        pdc = NULL;
        pbitmap = NULL;
        pold_bitmap = NULL;
        pmask = NULL;
    }
    if (context) {
        SelectObject(context, old_bitmap);
        SelectObject(context, old_font);
        DeleteObject(bitmap);
        for (unsigned index = 0; index < 9; ++index) {
            DeleteObject(fonts[index]);
            DeleteObject(lyric_cjk[index]);
            DeleteObject(lyric_latin[index]);
            DeleteObject(lyric_italic[index]);
        }
        DeleteDC(context);
        context = NULL;
    }
    DeleteObject(meta_title_font);
    DeleteObject(meta_artist_font);
    DeleteObject(meta_title_latin);
    DeleteObject(meta_artist_latin);
    meta_title_font = meta_artist_font = meta_title_latin = meta_artist_latin = NULL;
    if (meta_canvas && bridge.destroy)
        bridge.destroy(bridge.ctx, meta_canvas);
    meta_canvas = 0;
    meta_key = 0;
    meta_width = meta_height = meta_title_width = meta_baseline = 0;
    meta_left = false;
    veil_release();
    bridge = (CanvasBridge){0};
    mask_top = rgba_top = 0;
    mask_bottom = rgba_bottom = CANVAS_HEIGHT;
    AcquireSRWLockExclusive(&guard);
    current = (Scene){0};
    viewport = (Geometry){0};
    ReleaseSRWLockExclusive(&guard);
    ReleaseSRWLockExclusive(&lifecycle);
}
