#ifndef PRACTICE_PALM_H
#define PRACTICE_PALM_H

#include "practice_rise.h"

/* Integrate about one low-E period in each window, about two periods apart,
 * so the windows see similar phase coverage: ~0–12 and ~25–37 ms. */
#define PRACTICE_PALM_WINDOW 17u
#define PRACTICE_PALM_TAIL_START (2u * PRACTICE_PALM_WINDOW)
#define PRACTICE_PALM_GUARD 86u
#define PRACTICE_PALM_CAL_SPACING 400u /* ~290 ms before a reference hit. */
/* A hit has already cleared the instantaneous rise gate. This full-period
 * RMS floor can be slightly lower: a soft muted note spends much of it quiet. */
#define PRACTICE_PALM_ATTACK_FLOOR (PRACTICE_PALM_WINDOW * 12u * 12u)
#define PRACTICE_PALM_MARGIN 3u

typedef struct
{
    uint64_t attack_energy, tail_energy;
    PracticeRise rises;
    uint16_t since_rise;
    uint8_t age; /* Zero when not capturing. */
    uint8_t latest;
} PracticePalm;

static inline void practice_palm_interrupt(PracticePalm *palm)
{
    *palm = (PracticePalm){.latest = METRONOME_PALM_UNCLASSIFIED};
}

/* Palm needs an isolated decay, so it checks for fresh rises irrespective
 * of the shared onset lockout. Allow the initial waveform to build. */
static inline uint8_t practice_palm_cell(PracticePalm *palm, PracticeEnvelope cell,
                                        uint16_t spacing, uint8_t *ratio)
{
    if (!cell.ready)
        return 0;
    if (palm->since_rise < spacing)
        ++palm->since_rise;
    const uint32_t a = cell.amplitude; /* At most 65535 for signed 24-bit PCM. */
    const PracticeRiseGate gate = !palm->age ? PRACTICE_RISE_IDLE :
        palm->age < 4u ? PRACTICE_RISE_HISTORY_ONLY :
        palm->age < PRACTICE_RISE_CREST_CELLS ? PRACTICE_RISE_BUILDING : PRACTICE_RISE_SETTLED;
    if (practice_rise_cell(&palm->rises, cell, gate))
    {
        palm->age = !palm->age && palm->since_rise >= spacing;
        palm->since_rise = 0;
        palm->attack_energy = palm->age ? a * a : 0;
        palm->tail_energy = 0;
        palm->latest = METRONOME_PALM_UNCLASSIFIED;
        return 0;
    }
    if (!palm->age)
        return 0;
    const unsigned int age = palm->age++;
    if (age < PRACTICE_PALM_WINDOW)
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
