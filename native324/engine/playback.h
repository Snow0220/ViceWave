#pragma once
#include "catalog.h"

enum { BILINGUAL, CHINESE, ORIGINAL };
enum { DISPATCH_ROWS = 3, NEARBY_LIMIT = 64, ACTOR_LIMIT = NEARBY_LIMIT + 32, INTEL_TEXT = 320 };
enum { PRIMARY, SECONDARY, DISPATCH, PROGRAM = DISPATCH + DISPATCH_ROWS, LEAVING, PREVIOUS, ACTIVE, UPCOMING, LANE_COUNT };

typedef struct {
    char zh[MAX_TEXT], original[MAX_TEXT];
    char intel[INTEL_TEXT];
    char speaker, partner;
    enum Category kind;
    unsigned char role;
    unsigned language;
    float alpha;
} Caption;

/* TopObstacle: rectangle the HUD must keep clear (native subtitles, or the manual probe).
   valid == false (zero-initialised) leaves the pre-existing layout untouched. Coordinates are
   overlay pixels, the same space as hud_geometry(). */
typedef struct {
    bool valid;
    float left, top, width, height;
} TopObstacle;

/* CueBudget: reading budget of the active music cue. cue_id == 0 or remaining_ms <= 0 means
   unknown and keeps the existing lyric animation. */
typedef struct {
    uint64_t cue_id;
    int32_t remaining_ms;
} CueBudget;

typedef struct {
    Caption lines[LANE_COUNT];
    uint64_t dispatch_ids[DISPATCH_ROWS];
    float shift;
    TopObstacle obstacle;
    CueBudget lyrics_budget;
    uint32_t song_time[6];
    bool metadata_only;
} Frame;

typedef struct {
    Recording recording;
    uint64_t start, end;
    char speaker;
} Voice;

typedef struct {
    uint64_t id;
    uint32_t address, position;
    char speaker;
    uint32_t voice;
    uint64_t offset;
    uint32_t stream;
} DispatchSample;

typedef struct {
    uint64_t id, start;
    uint32_t address, voice;
    char speaker;
    bool tracked, tagged;
} OfficerCall;

typedef struct {
    Recording recording;
    DispatchSample sample, previous;
    uint64_t last_seen;
} DispatchVoice;

typedef struct {
    uint32_t address, voice;
    bool waiting;
} FieldSpeech;

typedef struct {
    Voice voices[2];
    DispatchVoice dispatch[DISPATCH_ROWS];
    OfficerCall calls[DISPATCH_ROWS];
    unsigned call_count;
    FieldSpeech field_speech[ACTOR_LIMIT];
    unsigned field_count;
    uint64_t next_dispatch;
    Recording track;
    uint32_t position;
    uint64_t now, sampled;
    uint32_t enabled;
    unsigned delay, dispatch_hold;
    bool dual;
} Playback;

bool playback_same_speech(uint32_t address, uint32_t voice, uint32_t other_address, uint32_t other_voice);
const FieldSpeech *playback_field(const Playback *player, uint32_t address, uint32_t voice);
bool playback_voice(Playback *player, Catalog *catalog, unsigned slot, uint32_t address, uint64_t start, enum Category role);
void playback_dispatch(Playback *player, Catalog *catalog, const DispatchSample *samples, unsigned count);
void playback_track(Playback *player, Catalog *catalog, uint32_t address, uint32_t position);
void playback_program(Frame *frame,const Recording *track,uint32_t position,unsigned language);
void playback_segment(Frame *frame,const Recording *track,uint32_t position,unsigned language);
Frame playback_frame(const Playback *player, unsigned language);
