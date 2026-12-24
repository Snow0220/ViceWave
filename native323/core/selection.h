#pragma once
#include <stdint.h>
#include <stdbool.h>
typedef struct {
    uint64_t last_sample,confirmed;
    uint32_t station,track;
} TrackState;
typedef struct {uint32_t track; const char *reason;} Selection;
// Never promote an incoming mix on elapsed time alone.
static Selection select_track(TrackState *s,uint64_t now,uint32_t station,uint32_t candidate,
                              bool usable,bool mixing){
    if(!usable||!station||station==0x077e9145u||!candidate){
        *s=(TrackState){0};
        return (Selection){0,"clear"};
    }
    if(s->station!=station||now<s->last_sample||now-s->last_sample>1000)
        *s=(TrackState){0};
    s->station=station;s->last_sample=now;
    if(!mixing){
        s->confirmed=now;s->track=candidate;
        return (Selection){candidate,"current"};
    }
    if(!s->track)return (Selection){0,"wait"};
    if(now-s->confirmed>6000){
        s->track=0;
        return (Selection){0,"expired"};
    }
    return (Selection){s->track,"hold"};
}
