#ifndef PRACTICE_CALIBRATION_H
#define PRACTICE_CALIBRATION_H

#include "practice_attack.h"

#define PRACTICE_CAL_PICK_SPREAD_MS 12
#define PRACTICE_CAL_BAD_RESIDUAL INT16_MAX
#define PRACTICE_CAL_PICK_BEATS 16u
#define PRACTICE_CAL_PALM_SECONDS 15u /* Per reference stage. */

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
    int16_t residuals[METRONOME_PICK_CAL_SAMPLES];
    int16_t pending;
    uint8_t pulse;   /* Bounded by the short calibration deadline. */
    uint8_t flushed; /* The past tick is closed at its following midpoint. */
    uint8_t seen;    /* At least one onset in this nearest-tick bucket. */
    uint8_t spoiled; /* Invalid input or duplicate onset anywhere in the bucket. */
    uint8_t low, high; /* Palm reference extrema. */
} PracticeCalibration;

static inline void practice_cal_pick_add(PracticeCalibration *cal, int16_t residual)
{
    unsigned int n = cal->data.count++;
    /* Maintain the sorted sample set; a duplicate/invalid bucket is an
     * outlier, not a way to vote for one of its two attacks. */
    while (n && residual < cal->residuals[n - 1u])
    {
        cal->residuals[n] = cal->residuals[n - 1u];
        --n;
    }
    cal->residuals[n] = residual;
    if (cal->data.count == METRONOME_PICK_CAL_SAMPLES)
    {
        int median = cal->residuals[METRONOME_PICK_CAL_SAMPLES / 2u];
        unsigned int inliers = 0;
        for (unsigned int i = 0; i < METRONOME_PICK_CAL_SAMPLES; ++i)
        {
            int error = cal->residuals[i] - median;
            inliers += error >= -PRACTICE_CAL_PICK_SPREAD_MS && error <= PRACTICE_CAL_PICK_SPREAD_MS;
        }
        if (median >= -METRONOME_PICK_OFFSET_MAX_MS && median <= METRONOME_PICK_OFFSET_MAX_MS &&
            inliers >= METRONOME_PICK_CAL_SAMPLES - 2u)
        {
            cal->data.value = (int16_t)median;
            cal->data.state = METRONOME_CAL_READY;
        }
        else
            cal->data.state = METRONOME_CAL_REJECTED;
    }
}

static inline void practice_cal_pick_frame(PracticeCalibration *cal, unsigned int phase, unsigned int period,
                                           uint16_t increment, uint8_t valid, uint8_t onset)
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
        if (cal->seen)
            practice_cal_pick_add(cal, cal->spoiled ? PRACTICE_CAL_BAD_RESIDUAL : cal->pending);
        cal->seen = 0;
        cal->spoiled = 0;
    }
    if (cal->data.state != METRONOME_CAL_COLLECTING)
        return;
    if (!valid)
        cal->spoiled = 1;
    /* Ignore the launch downbeat so the player can hear the pulse first. */
    else if (onset && cal->pulse + early > 1)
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
    if (ratio > cal->high)
        cal->high = ratio;
    if (ratio < cal->low)
        cal->low = ratio;
    if (++cal->data.count == METRONOME_PALM_CAL_SAMPLES)
    {
        if (cal->high - cal->low > 18)
            cal->data.state = METRONOME_CAL_REJECTED;
        else
        {
            cal->data.value = stage == METRONOME_CAL_PALM_MUTED ? cal->high : cal->low;
            cal->data.state = METRONOME_CAL_READY;
        }
    }
}

#endif
