#ifndef PRACTICE_PALM_H
#define PRACTICE_PALM_H

#include "practice_attack.h"

/* Equal 12-cell windows, roughly 3–12 ms and 29–38 ms after onset.
 * Wait ~62 ms before publishing, to reject a detectable overlapping attack. */
#define PRACTICE_PALM_ATTACK_START 4u
#define PRACTICE_PALM_TAIL_START 40u
#define PRACTICE_PALM_WINDOW 12u
#define PRACTICE_PALM_GUARD 86u
#define PRACTICE_PALM_CAL_SPACING 400u /* ~290 ms before a reference hit. */
#define PRACTICE_PALM_ATTACK_FLOOR (PRACTICE_PALM_WINDOW * 12u * 12u)
#define PRACTICE_PALM_MARGIN 3u

typedef struct
{
    uint32_t attack_energy, tail_energy;
    uint32_t peak;
    uint16_t since_rise;
    uint8_t age; /* Zero when not capturing. */
    uint8_t latest;
} PracticePalm;

static inline void practice_palm_interrupt(PracticePalm *palm)
{
    *palm = (PracticePalm){.latest = METRONOME_PALM_UNCLASSIFIED};
}

/* Only consume the existing detector's cell summaries. Square the mean
 * envelope (not raw PCM) and divide the two equal-window energies once per
 * accepted note. Downscaling keeps both summations in 32 bits for 24-bit PCM. */
static inline uint8_t practice_palm_cell(PracticePalm *palm, PracticeEnvelope cell, uint8_t onset,
                                        uint16_t spacing, uint8_t *ratio)
{
    if (!cell.ready)
        return 0;
    if (palm->since_rise < spacing)
        ++palm->since_rise;
    /* In the initial attack window a normal waveform can still be building.
     * Only a second, substantial jump is evidence of a very fast retrigger. */
    const uint8_t overlap = cell.rise && (palm->age >= PRACTICE_PALM_ATTACK_START + PRACTICE_PALM_WINDOW ||
        (palm->age >= PRACTICE_PALM_ATTACK_START && cell.amplitude > 2u * palm->peak));
    if (onset || overlap)
    {
        uint8_t isolated = onset && !palm->age && palm->since_rise >= spacing;
        *palm = (PracticePalm){.age = isolated, .peak = cell.amplitude, .latest = METRONOME_PALM_UNCLASSIFIED};
        return 0;
    }
    if (!palm->age)
    {
        /* Lockout can hide more rises after an overlap canceled capture. */
        if (cell.rise)
            palm->since_rise = 0;
        return 0;
    }
    const unsigned int age = palm->age++;
    if (cell.amplitude > palm->peak)
        palm->peak = cell.amplitude;
    const uint32_t a = cell.amplitude / 4u;
    if (age >= PRACTICE_PALM_ATTACK_START && age < PRACTICE_PALM_ATTACK_START + PRACTICE_PALM_WINDOW)
        palm->attack_energy += a * a;
    else if (age >= PRACTICE_PALM_TAIL_START && age < PRACTICE_PALM_TAIL_START + PRACTICE_PALM_WINDOW)
        palm->tail_energy += a * a;
    if (age != PRACTICE_PALM_GUARD)
        return 0;
    palm->age = 0;
    if (palm->attack_energy < PRACTICE_PALM_ATTACK_FLOOR)
        return 0;
    *ratio = palm->tail_energy >= palm->attack_energy ? METRONOME_PALM_RATIO_MAX :
        (uint8_t)((uint64_t)palm->tail_energy * METRONOME_PALM_RATIO_MAX / palm->attack_energy);
    return 1;
}

static inline uint8_t practice_palm_class(uint8_t ratio, uint8_t muted_max, uint8_t open_min)
{
    if (!open_min)
        return METRONOME_PALM_UNCLASSIFIED;
    if (ratio <= muted_max + PRACTICE_PALM_MARGIN)
        return METRONOME_PALM_MUTED;
    if (ratio + PRACTICE_PALM_MARGIN >= open_min)
        return METRONOME_PALM_OPEN;
    return METRONOME_PALM_UNCLASSIFIED;
}

#endif
