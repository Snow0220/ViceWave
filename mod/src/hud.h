#pragma once
#include <vise.h>
#include "editor.h"
#include "trace.h"

enum { CANVAS_WIDTH = 1024, CANVAS_HEIGHT = 256 };

/* Synthetic song key for HUD preview scene 2: resolves to a built-in SongMeta so preview never needs
   music.vsmd. Live playback keeps using the real radio track key. */
#define VSN_PREVIEW_SONG_KEY 0x56535056u

typedef struct {
    float backdrop;
} Style;

typedef struct {
    Layout layout;
    EditorView edit;
    Frame frame;
    TraceView trace;
    uint64_t time_ms;
    uint32_t song_key, song_alias[8];
    bool show_speakers, animate_dispatch;
    unsigned preview, preview_ms, police_renderer;
    bool police_large, police_hold;
    unsigned density, client_w, client_h, physical_w, physical_h, window_dpi;
    bool preview_pinned, hide_hud, qt_police, qt_panel;
    uint64_t preview_generation;
} Scene;

bool hud_init(Style style);
void hud_close(void);
void hud_publish(const Scene *scene);
Geometry hud_geometry(void);
PaintTrace hud_paint_trace(void);
void VISE_CALL hud_draw(void *user, const vise_draw_api_v1 *draw);
const uint8_t *hud_rasterize(const Caption *caption, bool speakers);
