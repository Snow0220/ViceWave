#pragma once
#include "playback.h"

enum { DIALOGUE, DISPATCHES, BROADCAST, SONG, GROUP_COUNT };
enum { PANEL_WIDTH = 712, PANEL_HEIGHT = 254, HISTORY_LIMIT = 48 };
enum {
    GRIP, TAB_DIALOGUE, TAB_DISPATCH, TAB_RADIO, TAB_LYRICS, UNDO, REDO, CENTER_PANEL,
    TOGGLE, SMALLER, LARGER, LANGUAGE, COLOR_FIRST, COLOR_LAST = COLOR_FIRST + 5, OPACITY,
    RESET, CANCEL, SAVE, LYRICS_LEFT, LYRICS_RIGHT, BIND_EDITOR, BIND_GUIDE, BIND_RESET, CARD_BG, CONTROL_COUNT
};
enum { KEEP_EDITING, COMMIT_EDIT, DISCARD_EDIT };

typedef struct {
    int horizontal, vertical, size, opacity, language, enabled;
    uint32_t color;
} Channel;

typedef struct {
    uint8_t style, color, opacity, brightness;
    uint32_t rgb;
} Spectrum;
enum { SPECTRUM_STYLES=5, SPECTRUM_CUSTOM=9, SPECTRUM_COLORS=10 };
typedef struct {
    Channel channels[GROUP_COUNT];
    Spectrum spectrum;
    unsigned dialogue_meters;
    unsigned binds[2];
    int subtitle_tw, interface_tw;
    int card_bg, radio_bg, radio_enabled, radio_opacity;
    uint32_t radio_color;
    int radio_x,radio_y,radio_size;
} Layout;

typedef struct {
    float left, top, width, height;
} Box;

typedef struct {
    float width, height;
    Box groups[GROUP_COUNT], police_radio;
    Box occupied[PROGRAM + 1];
} Geometry;

typedef struct {
    int tab,row; bool moving;

    bool police_radio, open, undo, redo, failed;
    int card_bg;
    int group, hover, binding, bind_error;
    unsigned shown_keys[2];
    float panel_x, panel_y;
} EditorView;

typedef struct {
    EditorView view;
    Frame frozen;
    Layout before_move;
    Layout draft, history[HISTORY_LIMIT];
    int index, last;
} Editor;

extern const uint32_t palette[6];
extern const Box controls[CONTROL_COUNT];
extern const Layout defaults;

void layout_read(Layout *layout, const wchar_t *path);
bool layout_save(const Layout *layout, const wchar_t *path);
Box editor_panel(const EditorView *view, const Geometry *geometry);
void editor_begin(Editor *editor, const Layout *layout, const Frame *frame);
int editor_key(Editor *editor, unsigned code, unsigned modifiers);
