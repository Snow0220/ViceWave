#pragma once
#include <vise.h>
#include "signals.h"

typedef struct {
    uint64_t low, high;
    uint32_t station;
    int equipped;
    bool on, law;
} VehicleRadio;

typedef struct {
    uint64_t low, high, model;
    uint32_t station, tuned;
    float distance, loudness;
    unsigned scanned, powered;
    bool enumerated, selected;
} NearbyRadio;

/* Manual obstacle calibration: fractions (0..1) of the overlay geometry, from settings.ini [Obstacle]
   or a sibling probe.ini. A real runtime source takes priority once it exists. */
typedef struct {
    bool valid;
    float left, top, width, height;
} ObstaclePercent;

bool world_obstacle(const wchar_t *settings, ObstaclePercent *out);
bool world_player_ready(const vise_host_api_v1 *api);
bool world_radio(const vise_host_api_v1 *api, VehicleRadio *radio);
NearbyRadio world_nearby_radio(const vise_host_api_v1 *api, uint64_t now, unsigned radius, Report report);
bool world_incident(const vise_host_api_v1 *api);
void world_sample(const vise_host_api_v1 *api, Playback *player, Catalog *catalog, unsigned radius,
                  const Signals *signals, bool incident, Report report, Report diagnostic);
void world_reset(void);
