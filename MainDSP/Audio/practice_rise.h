#ifndef PRACTICE_RISE_H
#define PRACTICE_RISE_H

#include "practice_attack.h"

/* A little over one standard low-E period (~13 ms). */
#define PRACTICE_RISE_CREST_CELLS 18u

typedef struct
{
    uint16_t crests[PRACTICE_RISE_CREST_CELLS]; /* Envelope cells only, not PCM. */
    uint16_t confirm_above;
    uint8_t next;
} PracticeRise;

typedef enum
{
    PRACTICE_RISE_HISTORY_ONLY,
    PRACTICE_RISE_IDLE,
    PRACTICE_RISE_BUILDING,
    PRACTICE_RISE_SETTLED
} PracticeRiseGate;

/* Raw rises alone can be ordinary crests on a ringing note. After the
 * attack has settled, a modest lift over the preceding full period must
 * persist into the next cell; a large jump can qualify immediately. */
static inline uint8_t practice_rise_cell(PracticeRise *history, PracticeEnvelope cell, PracticeRiseGate gate)
{
    if (!cell.ready)
        return 0;
    const uint32_t a = cell.amplitude;
    uint8_t fresh = gate == PRACTICE_RISE_SETTLED && history->confirm_above && a > history->confirm_above;
    history->confirm_above = 0;
    if (!fresh && cell.rise && gate != PRACTICE_RISE_HISTORY_ONLY)
    {
        uint32_t crest = 0;
        for (unsigned int i = 0; i < PRACTICE_RISE_CREST_CELLS; ++i)
            if (history->crests[i] > crest)
                crest = history->crests[i];
        fresh = a > crest + (gate == PRACTICE_RISE_BUILDING ? 2u * crest : crest / 3u) + 4u;
        if (!fresh && gate == PRACTICE_RISE_SETTLED && a > crest + crest / 8u + 4u)
            /* Compare the following cell to the same pre-rise crest, not
             * to the new peak or to the now-rising shared background. */
            history->confirm_above = (uint16_t)(crest + crest / 16u + 4u);
    }
    history->crests[history->next] = (uint16_t)a;
    if (++history->next == PRACTICE_RISE_CREST_CELLS)
        history->next = 0;
    return fresh;
}

#endif
