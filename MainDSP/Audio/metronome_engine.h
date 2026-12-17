#ifndef METRONOME_ENGINE_H
#define METRONOME_ENGINE_H

#include "../../Components/Metronome/metronome_config.h"

#define METRONOME_SAMPLE_RATE 44100u
#define METRONOME_MINUTE_SAMPLES (60u * METRONOME_SAMPLE_RATE)
#define METRONOME_LEASE_SAMPLES ((METRONOME_SAMPLE_RATE * METRONOME_LEASE_MS) / 1000u)
#define METRONOME_TICK_SAMPLES 512u
#define METRONOME_PCM_LIMIT 8388500

typedef struct
{
    uint32_t publication;
    uint32_t lease_samples;
    uint32_t phase;
    uint16_t increment;
    uint16_t remaining;
    uint16_t oscillator;
    uint16_t oscillator_step;
    uint8_t pulse;
    uint8_t pulses_per_bar;
    uint8_t level;
    uint8_t sound;
} MetronomeEngine;

#define METRONOME_OSC_STEP(hz) (((hz) * 65536u + METRONOME_SAMPLE_RATE / 2u) / METRONOME_SAMPLE_RATE)

/* The low half of the publication is a validated wire word, the high half a
 * renewal counter. Unchanged settings renew the lease without moving the beat.
 */
static inline void metronome_receive(MetronomeEngine *engine, uint32_t publication)
{
    static const uint8_t beats[] = {3, 4, 6};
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
        if (engine->lease_samples == 0 || config != (uint16_t)engine->publication)
        {
            uint8_t subdivision = metronome_subdivision(config) + 1u;
            engine->increment = metronome_bpm(config) * subdivision;
            engine->pulses_per_bar = beats[metronome_meter(config)] * subdivision;
            engine->phase = METRONOME_MINUTE_SAMPLES; /* Immediate downbeat on start or edit. */
            engine->pulse = 0;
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
        engine->level = (engine->pulse == 0 && (engine->publication & METRONOME_ACCENT)) ? 4u : 2u;
        engine->remaining = METRONOME_TICK_SAMPLES;
        engine->oscillator = 0;
        if (++engine->pulse == engine->pulses_per_bar)
            engine->pulse = 0;
    }
    engine->phase += engine->increment;

    if (engine->remaining == 0)
        return 0;

    age = METRONOME_TICK_SAMPLES - engine->remaining;
    gain = engine->remaining--;
    if (age < 16u)
        gain = (gain * age) >> 4;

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
    return wave * (int32_t)gain * engine->level;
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

#endif
