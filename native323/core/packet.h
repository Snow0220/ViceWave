#include "editor.h"
#include "health.h"
typedef struct {uint64_t serial,id; char intel[INTEL_TEXT];} PersonEvent;
enum {PERSON_SLOTS=8};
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
    PersonEvent persons[PERSON_SLOTS];
    DWORD recognition,incident;
    char intel6[512];
    // Optional append-only extension. The child maps this tail only with --spectrum1.
    Spectrum spectrum;
} QtPacket;
_Static_assert(offsetof(QtPacket,text)==84 && offsetof(QtPacket,media)==8428 && offsetof(QtPacket,calls)==24860 && offsetof(QtPacket,panel)==38172 && offsetof(QtPacket,bindings)==38244 && offsetof(QtPacket,card_bg)==38260 && offsetof(QtPacket,card_ink)==38264 && offsetof(QtPacket,voice_ink)==38268 && offsetof(QtPacket,persons)==38272 && sizeof(PersonEvent)==336 && offsetof(QtPacket,recognition)==40960 && offsetof(QtPacket,intel6)==40968 && offsetof(QtPacket,spectrum)==41480 && sizeof(Spectrum)==8 && offsetof(Spectrum,rgb)==4 && sizeof(QtPacket)==41488 && MAX_TEXT==2048,"Qt protocol");
