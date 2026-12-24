#include "playback.h"
#include "police.h"
bool subtitle_hant;
#include <string.h>

bool playback_same_speech(uint32_t address, uint32_t voice, uint32_t other_address, uint32_t other_voice)
{
    return address == other_address && (!voice || !other_voice || voice == other_voice);
}

const FieldSpeech *playback_field(const Playback *player, uint32_t address, uint32_t voice)
{
    const FieldSpeech *pending = NULL;
    for (unsigned index = 0; index < player->field_count; ++index) {
        const FieldSpeech *field = player->field_speech + index;
        if (!playback_same_speech(field->address, field->voice, address, voice))
            continue;
        if (!field->waiting)
            return field;
        pending = field;
    }
    return pending;
}

bool playback_voice(Playback *player, Catalog *catalog, unsigned slot, uint32_t address, uint64_t start, enum Category role)
{
    if (slot > SECONDARY || (slot == SECONDARY && !player->dual))
        return false;
    Voice *voice = player->voices + slot;
    voice->end = 0;
    voice->speaker = 0;
    if (address == UINT32_MAX || !catalog_read(catalog, address, &voice->recording))
        return false;
    if ((role != NPC && role != OFFICER) || !(player->enabled & (1u << role)) ||
        (voice->recording.kind != NPC && voice->recording.kind != OFFICER && voice->recording.kind != OFFICER_RADIO))
        return false;
    voice->recording.kind = role;
    voice->start = start;
    voice->end = start + voice->recording.duration;
    return true;
}

static void select_recording(Recording *recording, Catalog *catalog, uint32_t address)
{
    if (address == UINT32_MAX)
        recording->count = 0;
    else if (!recording->count || recording->address != address)
        catalog_read(catalog, address, recording);
}

static bool retain_dispatch(const Playback *player, const DispatchVoice *voice)
{
    const DispatchSample *previous = &voice->previous;
    return previous->id && player->now - voice->last_seen < player->dispatch_hold &&
           !playback_field(player, previous->address, previous->voice);
}

void playback_dispatch(Playback *player, Catalog *catalog, const DispatchSample *samples, unsigned count)
{
    bool assigned[DISPATCH_ROWS] = {0};
    for (unsigned slot = 0; slot < DISPATCH_ROWS; ++slot) {
        DispatchVoice *voice = player->dispatch + slot;
        if (!retain_dispatch(player, voice))
            voice->previous.id = 0;
        unsigned index = 0;
        while (index < count && (voice->recording.address != samples[index].address ||
               (voice->sample.id != samples[index].id && voice->previous.id != samples[index].id)))
            ++index;
        if (index == count) {
            voice->sample.id = 0;
        } else {
            voice->sample = samples[index];
            assigned[index] = true;
        }
    }
    for (unsigned index = 0; index < count; ++index) {
        if (assigned[index])
            continue;
        DispatchVoice *target = NULL;
        for (unsigned slot = 0; slot < DISPATCH_ROWS; ++slot) {
            DispatchVoice *voice = player->dispatch + slot;
            if (voice->sample.id)
                continue;
            if (voice->previous.id && playback_same_speech(voice->previous.address, voice->previous.voice,
                                                           samples[index].address, samples[index].voice)) {
                target = voice;
                break;
            }
            if (!target || voice->previous.id < target->previous.id)
                target = voice;
        }
        if (!target)
            continue;
        target->previous.id = 0;
        select_recording(&target->recording, catalog, samples[index].address);
        if (target->recording.count && target->recording.kind >= OFFICER && target->recording.kind <= OFFICER_RADIO)
            target->sample = samples[index];
    }
    if (!player->dispatch_hold)
        return;
    for (unsigned slot = 0; slot < DISPATCH_ROWS; ++slot) {
        DispatchVoice *voice = player->dispatch + slot;
        if (!voice->sample.id)
            continue;
        const Cue *cue = recording_cue(&voice->recording, voice->sample.position);
        if (cue && voice->sample.position > cue->start) {
            voice->last_seen = player->now;
            voice->previous = voice->sample;
        } else {
            voice->previous.id = 0;
        }
    }
}

void playback_track(Playback *player, Catalog *catalog, uint32_t address, uint32_t position)
{
    select_recording(&player->track, catalog, address);
    if (player->track.kind != RADIO && player->track.kind != MUSIC)
        player->track.count = 0;
    player->position = position;
    player->sampled = player->now;
}

static Caption text_of(const Recording *selected, const Cue *cue, unsigned language)
{
    Caption caption = {.language = language};
    if (!cue)
        return caption;
    caption.kind = selected->kind;
    if(subtitle_hant && cue->hant_size)
        memcpy(caption.zh,cue->original+cue->original_size,cue->hant_size);
    else if(cue->zh_size) memcpy(caption.zh,cue->zh,cue->zh_size);
    else if(language==1) memcpy(caption.zh,cue->original,cue->original_size);
    memcpy(caption.original, cue->original, cue->original_size);
    caption.alpha = 1.0f;
    return caption;
}

static Caption caption_at(const Recording *selected, uint32_t position, unsigned language)
{
    const Cue *cue = recording_cue(selected, position);
    Caption caption = text_of(selected, cue, language);
    if (!cue)
        return caption;
    if (position - cue->start < 70)
        caption.alpha = (position - cue->start) / 70.0f;
    if (cue->end - position < 100 && caption.alpha > (cue->end - position) / 100.0f)
        caption.alpha = (cue->end - position) / 100.0f;
    return caption;
}

static float roll(uint32_t age)
{
    if (age >= 380)
        return 0;
    float progress = age / 380.0f;
    return 1 - progress * progress * (3 - 2 * progress);
}

/* FNV-1a over fixed-width fields and both length-delimited UTF-8 strings.
   Language selection and the advancing playback clock must not change the ID. */
static uint64_t lyric_id(uint32_t address, const Cue *cue)
{
    uint64_t hash = UINT64_C(14695981039346656037);
    const uint32_t fields[] = {address, cue->start, cue->zh_size, cue->original_size};
    for (unsigned i = 0; i < sizeof(fields) / sizeof(fields[0]); ++i)
        for (unsigned shift = 0; shift < 32; shift += 8)
            hash = (hash ^ (uint8_t)(fields[i] >> shift)) * UINT64_C(1099511628211);
    for (unsigned i = 0; i < cue->zh_size; ++i)
        hash = (hash ^ (uint8_t)cue->zh[i]) * UINT64_C(1099511628211);
    for (unsigned i = 0; i < cue->original_size; ++i)
        hash = (hash ^ (uint8_t)cue->original[i]) * UINT64_C(1099511628211);
    return hash ? hash : 1;
}

static void media_frame(Frame *frame, const Recording *track, uint32_t position, unsigned language)
{
    if (track->kind != MUSIC) {
        frame->lines[PROGRAM] = caption_at(track, position, language);
        return;
    }
    int index = recording_index(track, position);
    if (index < 0 || (!index && position==track->cues[0].start)) {
        frame->metadata_only=true;
        frame->song_time[0]=UINT32_MAX;
        frame->song_time[3]=position;
        frame->song_time[5]=track->address;
        return;
    }
    const Cue *active = &track->cues[index];
    uint32_t remaining = active->end > position ? active->end - position : 0;
    frame->song_time[0]=(uint32_t)index;
    frame->song_time[1]=active->start;
    frame->song_time[2]=active->end;
    frame->song_time[3]=position;
    frame->song_time[4]=index+1<track->count?track->cues[index+1].start:active->end;
    frame->song_time[5]=track->address;
    frame->lyrics_budget.cue_id = lyric_id(track->address, active);
    frame->lyrics_budget.remaining_ms = remaining > INT32_MAX ? INT32_MAX : (int32_t)remaining;
    frame->shift = index ? roll(position - active->start) : 0;
    float opacity = position >= active->end ? 0.65f : 1;
    if (!index && position - active->start < 180)
        opacity *= (position - active->start) / 180.0f;
    for (int lane = LEAVING; lane <= UPCOMING; ++lane) {
        int item = index + lane - ACTIVE;
        if (item < 0 || item >= track->count || (lane == LEAVING && !frame->shift))
            continue;
        frame->lines[lane] = text_of(track, &track->cues[item], language);
        frame->lines[lane].alpha = opacity;
    }
}

void playback_program(Frame *frame,const Recording *track,uint32_t position,unsigned language)
{
    if(track->count && track->kind==RADIO && !frame->lines[PROGRAM].alpha)
        frame->lines[PROGRAM]=caption_at(track,position,language);
}

void playback_segment(Frame *frame,const Recording *track,uint32_t position,unsigned language)
{
    if (!track->count || track->kind!=MUSIC || position>=track->cues[track->count-1].end) return;
    media_frame(frame,track,position,language);
}

Frame playback_frame(const Playback *player, unsigned language)
{
    Frame frame = {0};
    for (unsigned index = PRIMARY; index <= SECONDARY; ++index) {
        const Voice *voice = player->voices + index;
        if (player->now < voice->start || player->now >= voice->end)
            continue;
        frame.lines[index] = caption_at(&voice->recording, (uint32_t)(player->now - voice->start), language);
        frame.lines[index].speaker = voice->speaker;
    }
    Caption *first = frame.lines + PRIMARY, *second = frame.lines + SECONDARY;
    if (first->alpha && second->alpha && first->kind == second->kind &&
        !strcmp(first->zh, second->zh) && !strcmp(first->original, second->original)) {
        if (first->speaker && second->speaker && first->speaker != second->speaker) {
            first->partner = first->speaker > second->speaker ? first->speaker : second->speaker;
            if (first->speaker > second->speaker)
                first->speaker = second->speaker;
        }
        if (second->alpha > first->alpha)
            first->alpha = second->alpha;
        second->alpha = 0;
    }
    for (unsigned slot = 0; slot < DISPATCH_ROWS; ++slot) {
        const DispatchVoice *voice = player->dispatch + slot;
        bool held = !voice->sample.id;
        if ((held && !retain_dispatch(player, voice)) || !(player->enabled & (1u << voice->recording.kind)))
            continue;
        const DispatchSample *sample = held ? &voice->previous : &voice->sample;
        const Cue *cue = recording_cue(&voice->recording, sample->position);
        if (!cue && held)continue;
        frame.dispatch_ids[slot] = sample->id;
        Caption *line = frame.lines + DISPATCH + slot;
        if(cue)*line = text_of(&voice->recording, cue, language);
        line->speaker = sample->speaker;
        unsigned role = 0, intel_length = 0;
        const char *intel = police_intel(sample->offset, sample->stream, &role, &intel_length);
        if (intel && intel_length) {
            unsigned copy = intel_length < INTEL_TEXT - 1 ? intel_length : INTEL_TEXT - 1;
            memcpy(line->intel, intel, copy);
            line->intel[copy] = 0;
        }
        line->role = (unsigned char)(role <= POLICE_ROLE_MILITARY ? role : 0);
        if(!cue){if(!line->intel[0])frame.dispatch_ids[slot]=0;continue;}
        if (!held && sample->position - cue->start < 70)
            line->alpha = (sample->position - cue->start) / 70.0f;
        if (!player->dispatch_hold && cue->end - sample->position < 100) {
            float fade = (cue->end - sample->position) / 100.0f;
            if (line->alpha > fade)
                line->alpha = fade;
        }
        if (held) {
            unsigned age = (unsigned)(player->now - voice->last_seen);
            unsigned remaining = player->dispatch_hold - age;
            line->alpha = 0.64f + 0.36f * roll(age);
            if (remaining < 260)
                line->alpha *= remaining / 260.0f;
        }
    }
    if (player->track.count && (player->enabled & (1u << player->track.kind))) {
        uint64_t elapsed = player->now - player->sampled;
        uint32_t position = player->position + (player->track.kind == MUSIC && elapsed <= 250 ? (uint32_t)elapsed : 0);
        media_frame(&frame, &player->track, position, language);
    }
    return frame;
}
