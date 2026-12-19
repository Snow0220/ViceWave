#pragma once
#include "playback.h"
#include <string.h>

/* Tick-thread state. No synthetic records enter Playback, catalog or the editor. */
typedef struct {
    bool on;
    unsigned pin;
    uint64_t start, generation;
} HudPreview;

enum { PREVIEW_MS = 12000, PREVIEW_COUNT = 4 };

static void preview_select(HudPreview *p, unsigned key, uint64_t now)
{
    if (key == 'U') {
        p->on = !p->on;
        p->pin = 0;
    } else if (p->on && key >= '0' && key <= '4') {
        p->pin = key - '0';
    } else {
        return;
    }
    p->start = now;
    ++p->generation;
}

static unsigned preview_frame(const HudPreview *p, uint64_t now, Frame *f, unsigned *ms)
{
    uint64_t elapsed = now >= p->start ? now - p->start : 0;
    uint64_t cycle = elapsed / PREVIEW_MS;
    unsigned n = p->pin ? p->pin : 1 + (unsigned)(cycle % PREVIEW_COUNT);
    unsigned t = *ms = (unsigned)(elapsed % PREVIEW_MS);
    uint64_t id = (UINT64_C(1) << 63) | (p->generation << 32) | (cycle << 4);
    memset(f, 0, sizeof *f);
    Caption *a = f->lines;
    if (n == 1) {
        if (t < 8200) {
            a[PRIMARY] = (Caption){.kind=NPC, .speaker='A', .alpha=1,
                .zh="海边那家店还开着吗？", .original="Is the place by the beach still open?"};
            if (t >= 4700)
                a[PRIMARY] = (Caption){.kind=NPC, .speaker='A', .alpha=1,
                    .zh="那就走吧，我们还能赶上末班车。", .original="Let's go. We can still catch the last bus."};
            if (t >= 1800 && t < 6200)
                a[SECONDARY] = (Caption){.kind=NPC, .speaker='B', .alpha=1,
                    .zh="开到午夜。", .original="Until midnight."};
        } else
            a[PROGRAM] = (Caption){.kind=RADIO, .alpha=1,
                .zh="这里是午夜电台。", .original="You're listening to Midnight Radio."};
    } else if (n == 2) {
        static const Caption song[] = {
            {.kind=MUSIC,.alpha=1,.zh="街灯一盏一盏亮起",.original="The street lights come on"},
            {.kind=MUSIC,.alpha=1,.zh="晚风沿着海岸吹过长长的街道，车窗外的霓虹落进水里，我们听着远处的钟声，慢慢走回那座熟悉的桥。",.original="Follow the lights along the shore."},
            {.kind=MUSIC,.alpha=1,.zh="我们在桥上重逢",.original="We meet on the bridge"},
            {.kind=MUSIC,.alpha=1,.zh="天快亮了",.original="Dawn is near"}
        };
        unsigned i = t < 2000 ? 0 : t < 10000 ? 1 : 2;
        f->song_time[0]=i+1;
        f->song_time[1]=i==0?0:i==1?2000:10000;
        f->song_time[2]=f->song_time[4]=i==0?2000:i==1?10000:PREVIEW_MS;
        f->song_time[3]=t;
        a[PREVIOUS] = song[(i+3)%4];
        a[ACTIVE] = song[i];
        a[UPCOMING] = song[i+1];
        f->lyrics_budget = (CueBudget){id+i, (int32_t)((i == 0 ? 2000 : i == 1 ? 10000 : PREVIEW_MS)-t)};
    } else if (n == 3 && t < 10600) {
        unsigned phase = t / 3600;
        f->dispatch_ids[0] = id + phase;
        a[DISPATCH] = (Caption){.kind=CENTRAL,.role=1,.alpha=1,
            .zh="各单位注意，目标正向海岸方向移动。",.original="All units, subject moving toward the coast.",
            .intel="S|搜寻中\nL|已知位置|码头\nD||空中单位在途"};
        if (phase == 1)
            a[DISPATCH] = (Caption){.kind=HELI,.role=3,.alpha=1,
                .zh="正在沿海岸搜索，请地面单位检查码头。",.original="Searching the coast. Check the pier.",
                .intel="V|失去目视\nS|搜寻中\nD||空中单位已到场\nD||路障待部署"};
        if (phase == 2)
            a[DISPATCH] = (Caption){.kind=CENTRAL,.role=1,.alpha=1,
                .zh="重新目视目标，路障已设置。",.original="Visual regained. Roadblock in place.",
                .intel="V|重新目视\nW|追捕中\nL|已知位置|大桥\nD||路障已设置"};
    } else if (n == 4) {
        a[PRIMARY] = (Caption){.kind=NPC,.alpha=1,.speaker='A',
            .zh="沿着海岸走。",.original="Follow the coast."};
        if (t >= 6300)
            a[SECONDARY] = (Caption){.kind=NPC,.alpha=1,.speaker='B',
                .zh="我跟着你。",.original="I'm with you."};
    }
    return n;
}
