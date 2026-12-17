#ifndef METRONOME_ENGINE_H
#define METRONOME_ENGINE_H

#include "../../Components/Metronome/metronome_config.h"

#define METRONOME_SAMPLE_RATE 44100u
#define METRONOME_MINUTE_SAMPLES (60u * METRONOME_SAMPLE_RATE)
#define METRONOME_LEASE_SAMPLES ((METRONOME_SAMPLE_RATE * METRONOME_LEASE_MS) / 1000u)
#define METRONOME_TICK_SAMPLES 512u
#define METRONOME_PCM_LIMIT 8388500
#define METRONOME_RENEW_MASK 0x00ff0000u
#define METRONOME_RESTART_MASK 0xff000000u
#define METRONOME_STAMP_MASK (METRONOME_RENEW_MASK | METRONOME_RESTART_MASK)

typedef struct
{
    uint32_t publication;
    uint32_t lease_samples;
    uint32_t phase;
    uint16_t increment;
    uint16_t remaining;
    uint16_t oscillator;
    uint16_t oscillator_step;
    uint16_t bell_partial;
    uint8_t next_pulse;
    uint8_t position;
    uint8_t pulses_per_bar;
    uint8_t bell;
    uint8_t sound;
} MetronomeEngine;

#define METRONOME_OSC_STEP(hz) (((hz) * 65536u + METRONOME_SAMPLE_RATE / 2u) / METRONOME_SAMPLE_RATE)

/* A publication packs the config, an 8-bit renewal counter and an 8-bit restart
 * epoch. Even a stop/start or A/B/A edit between two ISR blocks restarts the bar.
 */
static inline uint32_t metronome_publish(uint32_t previous, uint16_t config, uint8_t restart)
{
    uint32_t epoch = previous & METRONOME_RESTART_MASK;
    if (restart || config != (uint16_t)previous)
        epoch = (epoch + 0x01000000u) & METRONOME_RESTART_MASK;
    return epoch | ((previous + 0x00010000u) & METRONOME_RENEW_MASK) | config;
}

/* The ISR may not have consumed the new word yet. Accept the preceding stamp
 * only for an identical renewal, never for a start, stop or changed setting.
 */
static inline uint8_t metronome_ack_position(uint32_t status, uint32_t previous, uint32_t requested)
{
    uint16_t config = (uint16_t)requested;
    uint32_t stamp = status & METRONOME_STAMP_MASK;
    uint8_t position = (uint8_t)status;

    if (stamp != (requested & METRONOME_STAMP_MASK) &&
        (((previous ^ requested) & ~METRONOME_RENEW_MASK) || stamp != (previous & METRONOME_STAMP_MASK)))
        return METRONOME_POSITION_INVALID;
    return metronome_valid_position(config, position) ? position : METRONOME_POSITION_INVALID;
}

static inline void metronome_receive(MetronomeEngine *engine, uint32_t publication)
{
    static const uint16_t steps[] = {METRONOME_OSC_STEP(1950u), METRONOME_OSC_STEP(610u), METRONOME_OSC_STEP(1190u)};
    uint16_t config = (uint16_t)publication;

    if (publication == engine->publication)
        return;

    if (!(config & METRONOME_ENABLED))
    {
        engine->lease_samples = 0;
    }
    else
    {
        if (engine->lease_samples == 0 || ((publication ^ engine->publication) & ~METRONOME_RENEW_MASK))
        {
            engine->increment = metronome_bpm(config) * (metronome_subdivision(config) + 1u);
            engine->pulses_per_bar = metronome_pulses_per_bar(config);
            engine->phase = METRONOME_MINUTE_SAMPLES; /* Immediate downbeat on start or edit. */
            engine->next_pulse = 0;
            engine->position = METRONOME_POSITION_INVALID;
            engine->sound = metronome_sound(config);
            engine->oscillator_step = steps[engine->sound];
        }
        engine->lease_samples = METRONOME_LEASE_SAMPLES;
    }
    engine->publication = publication;
}

static inline int32_t metronome_next_sample(MetronomeEngine *engine)
{
    static const int8_t sine[32] = {
        0, 25, 49, 71, 90, 106, 117, 125, 127, 125, 117, 106, 90, 71, 49, 25,
        0, -25, -49, -71, -90, -106, -117, -125, -127, -125, -117, -106, -90, -71, -49, -25
    };
    unsigned int age;
    unsigned int gain;
    int32_t wave;

    /* Add BPM * subdivisions each stereo frame. Keep the fractional remainder
     * on every wrap so even non-integral click periods cannot accumulate drift.
     */
    if (engine->phase >= METRONOME_MINUTE_SAMPLES)
    {
        engine->phase -= METRONOME_MINUTE_SAMPLES;
        engine->position = engine->next_pulse;
        engine->bell = engine->position == 0 && (engine->publication & METRONOME_ACCENT);
        engine->remaining = METRONOME_TICK_SAMPLES;
        engine->oscillator = 0;
        engine->bell_partial = 0;
        if (++engine->next_pulse == engine->pulses_per_bar)
            engine->next_pulse = 0;
    }
    engine->phase += engine->increment;

    if (engine->remaining == 0)
        return 0;

    age = METRONOME_TICK_SAMPLES - engine->remaining;
    gain = engine->remaining--;
    if (age < 16u)
        gain = (gain * age) >> 4;

    if (engine->bell)
    {
        /* An 11.6 ms bell: two inharmonic sine partials, with the brighter
         * partial decaying faster. Both phases restart on the downbeat.
         */
        int32_t partial = sine[engine->bell_partial >> 11];
        wave = (2 * sine[engine->oscillator >> 11] + partial * (int32_t)gain / 512) / 3;
        engine->oscillator += METRONOME_OSC_STEP(1420u);
        engine->bell_partial += METRONOME_OSC_STEP(2390u);
        return wave * (int32_t)gain * 4;
    }

    if (engine->sound == 0u) /* Bright, fast-decaying square click. */
    {
        wave = engine->oscillator < 32768u ? 127 : -127;
        gain = (gain * gain) >> 9;
    }
    else if (engine->sound == 1u) /* Lower, hollow triangle tick. */
    {
        int32_t phase = engine->oscillator >> 7;
        wave = phase < 256 ? phase - 128 : 383 - phase;
    }
    else /* Higher, smooth sinusoidal beep. */
    {
        wave = sine[engine->oscillator >> 11];
    }
    engine->oscillator += engine->oscillator_step;

    /* At most 128 * 512 * 4 = 262144 (about -30 dBFS) before master volume. */
    return wave * (int32_t)gain * 2;
}

/* The existing analog mix has already been limited to 24-bit PCM. */
static inline int32_t metronome_mix_sample(int32_t sample, int32_t tick)
{
    sample += tick;
    if (sample < -METRONOME_PCM_LIMIT)
        return -METRONOME_PCM_LIMIT;
    if (sample > METRONOME_PCM_LIMIT)
        return METRONOME_PCM_LIMIT;
    return sample;
}

static inline void metronome_mix(MetronomeEngine *engine, uint32_t publication, int32_t *stereo,
                                  uint32_t frames, uint8_t muted)
{
    metronome_receive(engine, publication);
    if (frames > engine->lease_samples)
        frames = engine->lease_samples;
    engine->lease_samples -= frames;

    while (frames--)
    {
        int32_t tick = metronome_next_sample(engine);
        if (!muted && tick != 0)
        {
            stereo[0] = metronome_mix_sample(stereo[0], tick);
            stereo[1] = metronome_mix_sample(stereo[1], tick);
        }
        stereo += 2;
    }
}

/* Publish once per stereo block, after scheduling its samples. Do not expose
 * the pre-scheduled first pulse or the last pulse of a stopped/expired lease.
 */
static inline uint32_t metronome_status(const MetronomeEngine *engine)
{
    return (engine->publication & METRONOME_STAMP_MASK) |
           (engine->lease_samples ? engine->position : METRONOME_POSITION_INVALID);
}

#endif
