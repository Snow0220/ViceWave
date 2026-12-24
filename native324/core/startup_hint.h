#pragma once
#include <stdint.h>
#include <stdbool.h>
typedef struct {
    bool done, running;
    uint32_t stable, shown, last;
} StartupHint;

/* Advance only while the player is present. Do not consume time while Qt
   is starting, the game loses focus or the overlay is not presenting. */
static inline bool hint_step(StartupHint *h,uint32_t now,bool ready,bool presented,bool opened) {
    if (opened) h->done=true;
    if (h->done) return false;
    uint32_t dt=now-h->last;
    h->last=now;
    if (dt>500) dt=0;
    if (!ready) {h->stable=0;return false;}
    if (!h->running) {
        h->stable+=dt;
        if (h->stable<3000) return false;
        h->running=true;
    } else if (presented) h->shown+=dt;
    if (h->shown>=7350) h->done=true;
    return !h->done && h->shown<7000;
}
