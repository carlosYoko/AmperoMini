#ifndef PRACTICE_CALIBRATION_H
#define PRACTICE_CALIBRATION_H

#include "practice_rise.h"

#define PRACTICE_CAL_PICK_SPREAD_MS 24
#define PRACTICE_CAL_PICK_WARMUP 2u /* Launch tick and the next tick. */
#define PRACTICE_CAL_PICK_BEATS 20u
#define PRACTICE_CAL_PICK_CAPACITY (PRACTICE_CAL_PICK_BEATS - PRACTICE_CAL_PICK_WARMUP)
#define PRACTICE_CAL_PALM_SECONDS 15u /* Per reference stage. */
#define PRACTICE_CAL_PALM_SPAN 22u

/* The clock's phase is sampled before playing the current frame. The tick
 * that is due now has residual zero, even with a fractional phase remainder. */
static inline int16_t practice_residual_ms(uint32_t phase, uint32_t period, uint16_t increment)
{
    if (phase >= period)
        return 0;
    int32_t frames = phase < period / 2u ? (int32_t)(phase / increment) :
        -(int32_t)((period - phase + increment - 1u) / increment);
    int32_t ms = ((frames < 0 ? -frames : frames) * 1000 + METRONOME_SAMPLE_RATE / 2) / METRONOME_SAMPLE_RATE;
    return (int16_t)(frames < 0 ? -ms : ms);
}

typedef struct
{
    MetronomeCalibrationTelemetry data;
    uint32_t left;
    union
    {
        int16_t residuals[PRACTICE_CAL_PICK_CAPACITY];
        uint8_t ratios[METRONOME_PALM_CAL_STRIKES];
    } samples;
    PracticeRise pick_rises;
    int16_t pending;
    uint8_t hits;   /* Clean single-onset buckets, or measured Palm strikes. */
    uint8_t usable; /* Picking residuals close enough to participate in the fit. */
    uint8_t pulse;  /* Bounded by the short calibration deadline. */
    uint8_t flushed; /* The past tick is closed at its following midpoint. */
    uint8_t seen;    /* At least one onset in this nearest-tick bucket. */
    uint8_t spoiled; /* Invalid input or duplicate onset anywhere in the bucket. */
} PracticeCalibration;

static inline void practice_cal_pick_fit(PracticeCalibration *cal)
{
    /* Require a strong majority of ALL clean single-onset buckets, including
     * far-off hits. Search consensus by its own median so stray hits cannot
     * pull the center away from an otherwise repeatable group. */
    const unsigned int needed = (3u * cal->hits + 3u) / 4u;
    const int16_t *r = cal->samples.residuals;
    unsigned int best = 0;
    int span = 2 * PRACTICE_CAL_PICK_SPREAD_MS + 1, center = 0;
    for (unsigned int lo = 0; lo + needed <= cal->usable; ++lo)
    {
        for (unsigned int hi = lo + needed - 1u; hi < cal->usable; ++hi)
        {
            const int width = r[hi] - r[lo];
            if (width > 2 * PRACTICE_CAL_PICK_SPREAD_MS)
                break;
            const int median = (r[(lo + hi) / 2u] + r[(lo + hi + 1u) / 2u]) / 2;
            const unsigned int size = hi - lo + 1u;
            if (median - r[lo] <= PRACTICE_CAL_PICK_SPREAD_MS && r[hi] - median <= PRACTICE_CAL_PICK_SPREAD_MS &&
                (size > best || (size == best && width < span)))
            {
                best = size;
                span = width;
                center = median;
            }
        }
    }
    /* Check the range AFTER choosing the fit: don't silently clamp the
     * correction or pick a weaker cluster just because it falls in range. */
    if (best && center >= -METRONOME_PICK_OFFSET_MAX_MS && center <= METRONOME_PICK_OFFSET_MAX_MS)
        cal->data = (MetronomeCalibrationTelemetry){.value = (int16_t)center,
            .state = METRONOME_CAL_READY, .count = METRONOME_PICK_CAL_SAMPLES};
}

static inline void practice_cal_pick_add(PracticeCalibration *cal, int16_t residual)
{
    ++cal->hits;
    if (residual >= -(METRONOME_PICK_OFFSET_MAX_MS + PRACTICE_CAL_PICK_SPREAD_MS) &&
        residual <= METRONOME_PICK_OFFSET_MAX_MS + PRACTICE_CAL_PICK_SPREAD_MS)
    {
        int16_t *r = cal->samples.residuals;
        unsigned int n = cal->usable++;
        while (n && residual < r[n - 1u])
        {
            r[n] = r[n - 1u];
            --n;
        }
        r[n] = residual;
    }
    if (cal->hits >= METRONOME_PICK_CAL_SAMPLES)
        practice_cal_pick_fit(cal);
    if (cal->data.state == METRONOME_CAL_COLLECTING && cal->data.count < METRONOME_PICK_CAL_SAMPLES - 1u)
        ++cal->data.count;
}

static inline void practice_cal_timeout(PracticeCalibration *cal, uint8_t stage)
{
    if (stage == METRONOME_CAL_PICKING && cal->hits >= METRONOME_PICK_CAL_SAMPLES)
        cal->data.count = METRONOME_PICK_CAL_SAMPLES;
    cal->data.state = METRONOME_CAL_REJECTED;
}

/* Refractory is sampled before consuming the current cell. Don't look for
 * duplicates during the initial cycle: the first strike is still building. */
static inline uint8_t practice_cal_pick_duplicate(PracticeCalibration *cal, PracticeEnvelope cell, uint8_t refractory)
{
    const uint8_t settled = refractory && refractory <= PRACTICE_REFRACTORY_CELLS + 1u - PRACTICE_RISE_CREST_CELLS;
    return practice_rise_cell(&cal->pick_rises, cell, settled ? PRACTICE_RISE_SETTLED : PRACTICE_RISE_HISTORY_ONLY);
}

static inline void practice_cal_pick_frame(PracticeCalibration *cal, unsigned int phase, unsigned int period,
                                           uint16_t increment, uint8_t valid, uint8_t onset, uint8_t duplicate)
{
    const uint8_t tick = phase >= period;
    const uint8_t early = !tick && phase >= period / 2u;
    if (tick)
    {
        ++cal->pulse;
        cal->flushed = 0;
    }
    if (early && !cal->flushed)
    {
        cal->flushed = 1;
        if (cal->seen && !cal->spoiled)
            practice_cal_pick_add(cal, cal->pending);
        cal->seen = 0;
        cal->spoiled = 0;
    }
    if (cal->data.state != METRONOME_CAL_COLLECTING)
        return;
    if (!valid || duplicate)
        cal->spoiled = 1;
    else if (onset && cal->pulse + early > PRACTICE_CAL_PICK_WARMUP)
    {
        if (cal->seen)
            cal->spoiled = 1;
        else
            cal->pending = practice_residual_ms(phase, period, increment);
        cal->seen = 1;
    }
}

static inline void practice_cal_palm_add(PracticeCalibration *cal, uint8_t stage, uint8_t ratio)
{
    uint8_t *r = cal->samples.ratios;
    unsigned int n = cal->hits++;
    while (n && ratio < r[n - 1u])
    {
        r[n] = r[n - 1u];
        --n;
    }
    r[n] = ratio;
    if (cal->hits < METRONOME_PALM_CAL_STRIKES)
    {
        if (cal->data.count < METRONOME_PALM_CAL_SAMPLES - 1u)
            ++cal->data.count;
        return;
    }
    /* Allow one outlier, but don't shrink an endpoint when both overlapping
     * groups of four are plausible. The MCU still requires a gap between
     * these conservative edges before storing a new pair. */
    const unsigned int last = METRONOME_PALM_CAL_STRIKES - 1u;
    const uint8_t lower = r[last - 1u] - r[0] <= (int)PRACTICE_CAL_PALM_SPAN;
    const uint8_t upper = r[last] - r[1] <= (int)PRACTICE_CAL_PALM_SPAN;
    cal->data.count = METRONOME_PALM_CAL_SAMPLES;
    if (!lower && !upper)
        cal->data.state = METRONOME_CAL_REJECTED;
    else
    {
        cal->data.value = stage == METRONOME_CAL_PALM_MUTED ? r[upper ? last : last - 1u] : r[lower ? 0u : 1u];
        cal->data.state = METRONOME_CAL_READY;
    }
}

#endif
