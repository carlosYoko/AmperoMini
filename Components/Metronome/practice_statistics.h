#ifndef PRACTICE_STATISTICS_H
#define PRACTICE_STATISTICS_H

#include "metronome_config.h"

typedef struct
{
    uint64_t frames;
    uint64_t bars;
    uint16_t hits, missed, extra;
    uint16_t bend_target; /* Zero until a valid attempt closes. */
    int16_t bend_cents;
    uint8_t picking_valid;
    uint8_t partial; /* At least one end was not confirmed. */
} PracticeSummary;

typedef struct
{
    PracticeSummary summary;
    MetronomeTake credited;
    uint32_t id;
    uint8_t analysis;
    uint8_t open;
} PracticeStatistics;

static inline void practice_stats_reset(PracticeStatistics *stats)
{
    *stats = (PracticeStatistics){0};
}

static inline void practice_stats_abandon(PracticeStatistics *stats)
{
    if (stats->open)
        stats->summary.partial = 1;
    stats->open = 0;
}

static inline void practice_stats_begin(PracticeStatistics *stats, uint32_t id, uint8_t analysis)
{
    practice_stats_abandon(stats);
    stats->credited = (MetronomeTake){0};
    stats->id = id;
    stats->analysis = analysis;
    stats->open = 1;
}

static inline uint64_t practice_stats_add(uint64_t a, uint64_t b)
{
    return b > UINT64_MAX - a ? UINT64_MAX : a + b;
}

/* The transport associates the reply with the request's take ID using the
 * echoed token. Progress is an absolute prefix, not a count of replies. */
static inline void practice_stats_receive(PracticeStatistics *stats, uint32_t id,
                                          const MetronomeTelemetry *data, uint16_t bend_target)
{
    if (!stats->open || stats->id != id || data->take.state == METRONOME_TAKE_NONE)
        return;
    if (data->take.state == METRONOME_TAKE_EXPIRED)
    {
        practice_stats_abandon(stats);
        return;
    }
    if (data->take.frames < stats->credited.frames || data->take.bars < stats->credited.bars)
        return;

    PracticeSummary *summary = &stats->summary;
    summary->frames = practice_stats_add(summary->frames, data->take.frames - stats->credited.frames);
    summary->bars = practice_stats_add(summary->bars, data->take.bars - stats->credited.bars);
    stats->credited = data->take;
    if (data->take.state == METRONOME_TAKE_ACTIVE)
        return;
    stats->open = 0;
    const MetronomeAnalysisTelemetry *analysis = &data->analysis;
    if (stats->analysis == METRONOME_ANALYSIS_PICKING &&
        (analysis->hits || analysis->missed || analysis->extra || analysis->timing))
    {
        summary->hits = analysis->hits;
        summary->missed = analysis->missed;
        summary->extra = analysis->extra;
        summary->picking_valid = 1;
    }
    if (stats->analysis == METRONOME_ANALYSIS_BENDS && data->bend.status == METRONOME_BEND_TRACKING)
    {
        summary->bend_target = bend_target;
        summary->bend_cents = data->bend.cents;
    }
}

#endif
