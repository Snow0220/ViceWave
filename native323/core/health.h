#pragma once
#include <stdint.h>
#include <stdbool.h>
typedef struct {uint32_t since,prev;unsigned route;bool tracking;} Health;
static bool stalled(Health *w,uint32_t now,unsigned route,bool healthy){
    if(!route || healthy || !w->tracking || route!=w->route || now-w->prev>1000){
        w->since=now; w->tracking=route && !healthy;
    }
    w->prev=now; w->route=route;
    return w->tracking && now-w->since>=4000;
}
