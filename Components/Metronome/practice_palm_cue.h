#ifndef PRACTICE_PALM_CUE_H
#define PRACTICE_PALM_CUE_H

#include "metronome_config.h"

#define METRONOME_PALM_STEPS 4u

/* Zero-based pattern step, or no highlight outside live Palm practice.
 * Use the reported pulse within the bar. The statistics counter can already
 * include that bar on its very last frame, before the next downbeat plays.
 */
static inline uint8_t metronome_palm_step(const MetronomeSettings *settings, const MetronomeTelemetry *live)
{
    if (live->state != METRONOME_PRACTICE || live->position == METRONOME_POSITION_INVALID ||
        !live->take.frames || settings->analysis != METRONOME_ANALYSIS_PALM || settings->calibration)
        return METRONOME_POSITION_INVALID;

    const uint32_t pulses_per_bar = metronome_pulses_per_bar(settings->config);
    if (pulses_per_bar % METRONOME_PALM_STEPS == 0)
        return live->position % METRONOME_PALM_STEPS;

    /* Palm has no tempo ramp. The sample scheduler places downbeat n at
     * ceil(n * bar_units / bpm), independently of the subdivision. Recover
     * the fractional carry at the first practice downbeat after count-in,
     * then locate the last rendered frame (not the next one) within the take.
     */
    const uint32_t bar_units = 60u * METRONOME_SAMPLE_RATE * metronome_beats(metronome_meter(settings->config));
    const uint32_t bpm = metronome_bpm(settings->config);
    const uint32_t lead_remainder = settings->training.lead_in * bar_units % bpm;
    const uint32_t carry = lead_remainder ? bpm - lead_remainder : 0u;
    /* Fold whole pattern cycles out of the 64-bit frame counter before
     * multiplying, even in an unlimited take. */
    const uint32_t frame = (live->take.frames - 1u) % (METRONOME_PALM_STEPS * bar_units);
    const uint32_t bar = ((uint64_t)frame * bpm + carry) / bar_units;
    return (bar * pulses_per_bar + live->position) % METRONOME_PALM_STEPS;
}

#endif
