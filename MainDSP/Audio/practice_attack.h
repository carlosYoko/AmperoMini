#ifndef PRACTICE_ATTACK_H
#define PRACTICE_ATTACK_H

#include "../../Components/Metronome/metronome_config.h"

/* 32-frame mean-absolute envelope (~0.73 ms at 44.1 kHz). Amplitudes are
 * in signed-24-bit ADC units divided by 256. */
#define PRACTICE_CELL_SAMPLES 32u
#define PRACTICE_NOISE_FLOOR 16u
#define PRACTICE_PEAK_CELLS 12u
#define PRACTICE_REFRACTORY_CELLS 49u
#define PRACTICE_START_CELLS 32u
#define PRACTICE_SIGNAL_CELLS 138u
#define PRACTICE_MATCH_MS 65u
#define PRACTICE_ON_TIME_MS 40u

typedef struct
{
    int32_t dc;
    uint32_t sum;
    uint32_t background; /* Mean envelope in Q8, for smooth decay at low levels. */
    uint32_t peak;
    uint8_t frames;
    uint8_t capture;
    uint8_t refractory;
    uint8_t signal_hold;
} PracticeDetector;

typedef struct
{
    uint32_t amplitude;
    uint8_t ready;
    uint8_t rise; /* Relative rise before lockout, not necessarily a distinct attack. */
} PracticeEnvelope;

typedef struct
{
    PracticeDetector detector;
    uint16_t recovery;
    uint8_t window;
    uint8_t matched;
    uint8_t interrupted;
    MetronomeAnalysisTelemetry data;
} PracticeAnalysis;

static inline void practice_prime(PracticeAnalysis *analysis, uint8_t cells)
{
    analysis->detector = (PracticeDetector){.refractory = cells};
    analysis->recovery = cells * PRACTICE_CELL_SAMPLES;
    analysis->data.signal = 0;
}

/* Fixed quasi-logarithmic scale: 11 steps per octave above the noise floor.
 * It does not depend on the take's loudest note or reset on each attack. */
static inline uint8_t practice_level(uint32_t peak)
{
    uint32_t base = PRACTICE_NOISE_FLOOR;
    uint32_t level = 1u;
    while (base < 32768u && peak >= 2u * base)
    {
        base *= 2u;
        level += 11u;
    }
    level += (peak - base) * 11u / base;
    return level > METRONOME_ATTACK_LEVEL_MAX ? METRONOME_ATTACK_LEVEL_MAX : (uint8_t)level;
}

/* Return the onset decision immediately; Dynamics publishes its peak only
 * once the short capture has finished. The DC estimator has ~46 ms time
 * constant. A rising envelope must clear both a noise floor and a relative
 * rise above recent input energy, with a lockout against double triggers. */
static inline uint8_t practice_detect_envelope(PracticeDetector *detector, int32_t pcm, uint8_t *level,
                                               PracticeEnvelope *cell)
{
    int32_t delta = pcm / 256 - detector->dc / 256;
    detector->dc += delta / 8;
    detector->sum += delta < 0 ? (uint32_t)-delta : (uint32_t)delta;
    if (++detector->frames < PRACTICE_CELL_SAMPLES)
        return 0;

    uint32_t envelope = detector->sum / PRACTICE_CELL_SAMPLES;
    detector->frames = 0;
    detector->sum = 0;
    if (envelope >= PRACTICE_NOISE_FLOOR)
        detector->signal_hold = PRACTICE_SIGNAL_CELLS;
    else if (detector->signal_hold)
        --detector->signal_hold;

    if (detector->capture)
    {
        if (envelope > detector->peak)
            detector->peak = envelope;
        if (--detector->capture == 0)
            *level = practice_level(detector->peak);
    }

    uint32_t background = detector->background / 256u;
    const uint8_t rise = envelope >= PRACTICE_NOISE_FLOOR &&
                         envelope > background + background / 2u + background / 4u + PRACTICE_NOISE_FLOOR / 2u;
    const uint8_t onset = !detector->refractory && rise;
    if (cell)
        *cell = (PracticeEnvelope){envelope, 1, rise};
    if (detector->refractory)
        --detector->refractory;
    if (onset)
    {
        detector->refractory = PRACTICE_REFRACTORY_CELLS;
        detector->peak = envelope;
        detector->capture = PRACTICE_PEAK_CELLS - 1u;
    }
    uint32_t target = envelope * 256u;
    if (target > detector->background)
        detector->background += (target - detector->background) / 4u;
    else
        detector->background -= (detector->background - target) / 32u;
    return onset;
}

static inline uint8_t practice_detect(PracticeDetector *detector, int32_t pcm, uint8_t *level)
{
    return practice_detect_envelope(detector, pcm, level, 0);
}

static inline void practice_append_level(MetronomeAnalysisTelemetry *data, uint8_t level)
{
    if (data->count == METRONOME_ATTACK_HISTORY)
    {
        for (unsigned int i = 1; i < METRONOME_ATTACK_HISTORY; ++i)
            data->levels[i - 1u] = data->levels[i];
        data->levels[METRONOME_ATTACK_HISTORY - 1u] = level;
    }
    else
        data->levels[data->count++] = level;
}

static inline void practice_inc(uint16_t *value)
{
    if (*value < UINT16_MAX)
        ++*value;
}

/* At most one window is open: the scheduler caps its half-width at 45%
 * of a pulse interval, leaving a gap. The first onset in a usable
 * window claims that pulse even when early/late. Invalid samples spoil a
 * window (no inferred miss); an already scored attack remains scored. */
static inline void practice_score(PracticeAnalysis *analysis, uint8_t timing, uint8_t valid, uint8_t onset)
{
    if (timing)
    {
        if (!analysis->window)
        {
            analysis->window = 1;
            analysis->matched = 0;
            analysis->interrupted = 0;
        }
        if (!valid)
            analysis->interrupted = 1;
    }
    else if (analysis->window)
    {
        if (!analysis->matched && !analysis->interrupted)
            practice_inc(&analysis->data.missed);
        analysis->window = 0;
    }

    if (!onset || !valid || (timing && analysis->interrupted))
        return;
    if (timing && !analysis->matched)
    {
        analysis->matched = 1;
        analysis->data.timing = timing;
        if (timing == METRONOME_ATTACK_ON_TIME)
            practice_inc(&analysis->data.hits);
    }
    else
    {
        analysis->data.timing = METRONOME_ATTACK_EXTRA;
        practice_inc(&analysis->data.extra);
    }
}

#endif
