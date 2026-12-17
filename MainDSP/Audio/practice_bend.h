#ifndef PRACTICE_BEND_H
#define PRACTICE_BEND_H

#include <math.h>
#include "../../Components/Metronome/metronome_config.h"

#define PRACTICE_BEND_RATE 44100u
#define PRACTICE_BEND_DECIMATION 4u
#define PRACTICE_BEND_MAX_BLOCK 64u
#define PRACTICE_BEND_RING 1024u
#define PRACTICE_BEND_MASK (PRACTICE_BEND_RING - 1u)
#define PRACTICE_BEND_LAG_MIN 6u
#define PRACTICE_BEND_LAG_MAX 161u
#define PRACTICE_BEND_WINDOW 160u
#define PRACTICE_BEND_LAGS_PER_BLOCK 8u
#define PRACTICE_BEND_HISTORY (PRACTICE_BEND_WINDOW + PRACTICE_BEND_LAG_MAX)
#define PRACTICE_BEND_QUIET 96u
#define PRACTICE_BEND_FLOOR 0.0007f
#define PRACTICE_BEND_STABLE_RATIO 1.00463f /* At most 8 cents peak-to-peak. */
#define PRACTICE_BEND_STABLE_READS 3u

#define PRACTICE_BEND_SCAN_BLOCKS ((PRACTICE_BEND_LAG_MAX - PRACTICE_BEND_LAG_MIN + \
                                   PRACTICE_BEND_LAGS_PER_BLOCK) / PRACTICE_BEND_LAGS_PER_BLOCK)
#if PRACTICE_BEND_HISTORY + PRACTICE_BEND_SCAN_BLOCKS * \
    ((PRACTICE_BEND_MAX_BLOCK + PRACTICE_BEND_DECIMATION - 1u) / PRACTICE_BEND_DECIMATION) >= PRACTICE_BEND_RING
#error Frozen bend analysis window can be overwritten before the scan completes
#endif

typedef struct
{
    float samples[PRACTICE_BEND_RING];
    float cost[PRACTICE_BEND_LAG_MAX + 1u];
    float dc, base_hz, min_hz, max_hz, sum_hz;
    int32_t decimation_sum;
    uint16_t write, anchor, filled, lag;
    uint8_t decimation_count, quiet, stable;
    MetronomeBendTelemetry data;
} PracticeBend;

/* The sample/cost arrays need not be cleared: the history gate and full scan
 * ensure every entry is written before it is read again. */
static inline void practice_bend_gap(PracticeBend *bend, uint8_t status)
{
    bend->filled = bend->lag = bend->stable = 0;
    bend->data.cents = 0;
    bend->data.status = status;
}

static inline void practice_bend_reset(PracticeBend *bend)
{
    practice_bend_gap(bend, METRONOME_BEND_UNRELIABLE);
    bend->dc = bend->base_hz = 0;
    bend->decimation_sum = bend->decimation_count = bend->quiet = 0;
    bend->data.base_decihz = 0;
}

static inline float practice_bend_cost(const PracticeBend *bend, unsigned int lag)
{
    float difference = 0, energy = 0;
    for (unsigned int i = 0; i < PRACTICE_BEND_WINDOW; ++i)
    {
        const float a = bend->samples[(bend->anchor + i) & PRACTICE_BEND_MASK];
        const float b = bend->samples[(bend->anchor + i + PRACTICE_BEND_RING - lag) & PRACTICE_BEND_MASK];
        const float delta = a - b;
        difference += delta * delta;
        energy += a * a + b * b;
    }
    return energy > 0 ? difference / energy : 1.0f;
}

static inline float practice_bend_period(const PracticeBend *bend)
{
    /* Interpolate minima before comparing them. Integer rounding would favor
     * longer multiples, especially for short periods near the top of the range. */
    float best = 1.0f;
    float first = 0;
    for (unsigned int pass = 0; pass < 2; ++pass)
    {
        for (unsigned int i = PRACTICE_BEND_LAG_MIN + 1u; i < PRACTICE_BEND_LAG_MAX; ++i)
        {
            const float a = bend->cost[i - 1u], b = bend->cost[i], c = bend->cost[i + 1u];
            if (!(b < a && b <= c))
                continue;
            const float slope = a - c;
            const float shift = 0.5f * slope / ((a - b) + (c - b));
            const float cost = b - 0.25f * slope * shift;
            if (!pass && cost < best)
                best = cost;
            else if (pass && cost <= best + 0.012f)
            {
                first = (float)i + shift;
                break;
            }
        }
        if (best > 0.12f)
            return 0;
    }
    return first;
}

static inline void practice_bend_read(PracticeBend *bend)
{
    const float period = practice_bend_period(bend);
    const float hz = period > 0 ? (float)PRACTICE_BEND_RATE / PRACTICE_BEND_DECIMATION / period : 0;
    bend->data.cents = 0;
    if (hz < METRONOME_BEND_MIN_HZ || hz > METRONOME_BEND_MAX_HZ)
    {
        bend->stable = 0;
        bend->data.status = METRONOME_BEND_UNRELIABLE;
        return;
    }
    if (bend->base_hz == 0)
    {
        if (!bend->stable)
            bend->min_hz = bend->max_hz = hz;
        if (hz < bend->min_hz)
            bend->min_hz = hz;
        if (hz > bend->max_hz)
            bend->max_hz = hz;
        if (!bend->stable || bend->max_hz > bend->min_hz * PRACTICE_BEND_STABLE_RATIO)
        {
            bend->stable = 0;
            bend->sum_hz = 0;
            bend->min_hz = bend->max_hz = hz;
        }
        bend->sum_hz += hz;
        if (++bend->stable < PRACTICE_BEND_STABLE_READS)
        {
            bend->data.status = METRONOME_BEND_CAPTURING;
            return;
        }
        bend->base_hz = bend->sum_hz / PRACTICE_BEND_STABLE_READS;
        bend->data.base_decihz = (uint16_t)(bend->base_hz * 10.0f + 0.5f);
    }
    const float cents = 1200.0f * log2f(hz / bend->base_hz);
    bend->data.cents = (int16_t)(cents + (cents < 0 ? -0.5f : 0.5f));
    bend->data.status = METRONOME_BEND_TRACKING;
}

static inline void practice_bend_block(PracticeBend *bend, const volatile int32_t *stereo, uint32_t frames)
{
    if (!stereo || frames > PRACTICE_BEND_MAX_BLOCK)
    {
        practice_bend_gap(bend, METRONOME_BEND_INVALID);
        bend->dc = 0;
        bend->decimation_sum = bend->decimation_count = bend->quiet = 0;
        return;
    }
    if (bend->data.status == METRONOME_BEND_INVALID)
        bend->data.status = METRONOME_BEND_UNRELIABLE; /* Valid input, but not enough fresh history yet. */
    while (frames--)
    {
        bend->decimation_sum += stereo[0]; /* Signed 24-bit dry PCM. */
        stereo += 2;
        if (++bend->decimation_count != PRACTICE_BEND_DECIMATION)
            continue;
        const float input = bend->decimation_sum * (1.0f / (8388608.0f * PRACTICE_BEND_DECIMATION));
        bend->decimation_sum = bend->decimation_count = 0;
        bend->dc += 0.015f * (input - bend->dc);
        const float sample = input - bend->dc;
        if (sample >= -PRACTICE_BEND_FLOOR && sample <= PRACTICE_BEND_FLOOR)
        {
            if (bend->quiet < PRACTICE_BEND_QUIET)
                ++bend->quiet;
            if (bend->quiet == PRACTICE_BEND_QUIET)
            {
                practice_bend_gap(bend, METRONOME_BEND_SILENT);
                continue;
            }
        }
        else
        {
            bend->quiet = 0;
            if (bend->data.status == METRONOME_BEND_SILENT)
                bend->data.status = METRONOME_BEND_UNRELIABLE;
        }
        bend->samples[bend->write] = sample;
        bend->write = (bend->write + 1u) & PRACTICE_BEND_MASK;
        if (bend->filled < PRACTICE_BEND_HISTORY)
            ++bend->filled;
    }
    if (bend->filled < PRACTICE_BEND_HISTORY)
        return;
    if (!bend->lag)
    {
        bend->anchor = (bend->write + PRACTICE_BEND_RING - PRACTICE_BEND_WINDOW) & PRACTICE_BEND_MASK;
        bend->lag = PRACTICE_BEND_LAG_MIN;
    }
    /* Freeze the window across callbacks. At most 8 x 160 sample comparisons
     * per block; finishing two cheap passes over cached scores never visits PCM. */
    for (unsigned int i = 0; i < PRACTICE_BEND_LAGS_PER_BLOCK; ++i)
    {
        const unsigned int lag = bend->lag++;
        bend->cost[lag] = practice_bend_cost(bend, lag);
        if (lag == PRACTICE_BEND_LAG_MAX)
        {
            bend->lag = 0;
            practice_bend_read(bend);
            break;
        }
    }
}

#endif
