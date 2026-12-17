#include <assert.h>
#include <stdio.h>
#include <string.h>

#include "../../MainDSP/Audio/metronome_engine.h"

#define FRAMES 64u
#define LEASE_FRAMES 44100u
#define TICK_FRAMES 512u

static uint32_t publication(uint16_t config, unsigned int serial)
{
    return ((uint32_t)serial << 16) | config;
}

static void test_config(void)
{
    uint16_t config = metronome_pack_config(137, 2, 1, 1, 2, 1);
    assert(config == 0xd689u);
    assert(metronome_bpm(config) == 137 && metronome_subdivision(config) == 2);
    assert(metronome_meter(config) == 1 && metronome_sound(config) == 2);
    assert(metronome_valid_config(config));
    assert(metronome_valid_config(metronome_pack_config(40, 0, 0, 0, 0, 0)));
    assert(metronome_valid_config(metronome_pack_config(250, 3, 2, 1, 2, 1)));
    assert(!metronome_valid_config(metronome_pack_config(39, 0, 0, 0, 0, 1)));
    assert(!metronome_valid_config(metronome_pack_config(251, 0, 0, 0, 0, 1)));
    assert(!metronome_valid_config(metronome_pack_config(120, 0, 3, 0, 0, 1)));
    assert(!metronome_valid_config(metronome_pack_config(120, 0, 0, 0, 3, 1)));
}

static uint32_t expected_onset(uint32_t pulse, unsigned int speed)
{
    /* The envelope starts at zero; first nonzero Click sample is a frame later. */
    return (uint32_t)(((uint64_t)pulse * 60u * 44100u + speed - 1u) / speed) + 1u;
}

static void test_rhythm(uint8_t bpm, uint8_t subdivision, uint8_t meter, uint8_t accent,
                        unsigned int quarter_beats, uint32_t pulses)
{
    MetronomeEngine engine = {0};
    uint16_t config = metronome_pack_config(bpm, subdivision, meter, accent, 0, 1);
    unsigned int speed = (subdivision + 1u) * bpm;
    unsigned int bar = quarter_beats * (subdivision + 1u);
    uint32_t last_onset = expected_onset(pulses - 1u, speed);
    uint32_t seen = 0;
    uint32_t prev_tick = 0;
    int32_t first_tick = 0;

    for (uint32_t block = 0; block <= last_onset / FRAMES; ++block)
    {
        int32_t out[FRAMES * 2u] = {0};
        /* Renew every 171 blocks (~248 ms), not aligned to quarter beats. */
        metronome_mix(&engine, publication(config, 1u + block / 171u), out, FRAMES, 0);
        for (uint32_t j = 0; j < FRAMES; ++j)
        {
            int32_t tick = out[2u * j];
            assert(tick == out[2u * j + 1u]);
            if (tick != 0)
            {
                uint32_t frame = block * FRAMES + j;
                if (seen == 0 || frame - prev_tick > TICK_FRAMES)
                {
                    assert(frame == expected_onset(seen, speed));
                    if (seen == 0)
                        first_tick = tick;
                    assert(tick * (accent && seen % bar != 0 ? 2 : 1) == first_tick);
                    ++seen;
                }
                prev_tick = frame;
            }
        }
    }
    assert(seen == pulses);
}

static void test_tones_and_mix(void)
{
    int32_t tones[3][TICK_FRAMES * 2u] = {{0}};
    for (uint8_t sound = 0; sound < 3u; ++sound)
    {
        MetronomeEngine engine = {0};
        MetronomeEngine clipped = {0};
        MetronomeEngine unaccented = {0};
        int32_t out[TICK_FRAMES * 2u + 2u];
        int32_t regular[TICK_FRAMES * 2u] = {0};
        uint32_t command = publication(metronome_pack_config(250, 3, 2, 1, sound, 1), 1);
        unsigned int clipped_samples = 0;

        out[0] = 123;
        out[TICK_FRAMES * 2u + 1u] = -321;
        for (unsigned int i = 0; i < TICK_FRAMES; ++i)
        {
            out[2u * i + 1u] = 8388500;
            out[2u * i + 2u] = -8388500;
        }

        metronome_mix(&engine, command, tones[sound], TICK_FRAMES, 0);
        metronome_mix(&clipped, command, &out[1], TICK_FRAMES, 0);
        metronome_mix(&unaccented, command & ~METRONOME_ACCENT, regular, TICK_FRAMES, 0);
        assert(out[0] == 123 && out[TICK_FRAMES * 2u + 1u] == -321);
        for (unsigned int i = 0; i < TICK_FRAMES; ++i)
        {
            int32_t tick = tones[sound][2u * i];
            assert(tick == tones[sound][2u * i + 1u]);
            assert(tick <= 262144 && tick >= -262144);
            assert(tick == 2 * regular[2u * i]);
            assert(out[2u * i + 1u] == 8388500 + (tick < 0 ? tick : 0));
            assert(out[2u * i + 2u] == -8388500 + (tick > 0 ? tick : 0));
            clipped_samples += tick != 0;
        }
        assert(clipped_samples > 200u);
        for (uint8_t prev = 0; prev < sound; ++prev)
            assert(memcmp(tones[sound], tones[prev], sizeof(tones[sound])) != 0);
    }
}

static void test_stop_mute_and_edit(void)
{
    MetronomeEngine engine = {0};
    uint16_t config = metronome_pack_config(120, 0, 1, 1, 0, 1);
    uint32_t command = publication(config, 1);
    int32_t tone[20] = {0};
    int32_t out[20] = {0};
    int32_t original[20];

    for (unsigned int i = 0; i < 20u; ++i)
        original[i] = (int32_t)i - 10;
    memcpy(out, original, sizeof(out));
    metronome_mix(&engine, 0, out, 10, 0);
    assert(memcmp(out, original, sizeof(out)) == 0);
    metronome_mix(&engine, command, out, 10, 1);
    assert(memcmp(out, original, sizeof(out)) == 0);
    metronome_mix(&engine, command, tone, 10, 0);
    assert(tone[0] != 0); /* Muted time advances through the attack. */
    metronome_mix(&engine, publication(config & ~METRONOME_ENABLED, 2), out, 10, 0);
    assert(memcmp(out, original, sizeof(out)) == 0);
    metronome_mix(&engine, publication(config, 3), out, 10, 0);
    assert(out[0] == original[0] && out[2] != original[2]); /* Restarts at sample zero. */

    config = metronome_pack_config(140, 0, 1, 1, 0, 1);
    memcpy(out, original, sizeof(out));
    metronome_mix(&engine, publication(config, 4), out, 10, 0);
    assert(out[0] == original[0] && out[2] != original[2]); /* Live edit restarts the bar. */
}

static void test_lease_expiry(void)
{
    MetronomeEngine engine = {0};
    uint16_t config = metronome_pack_config(241, 3, 1, 1, 0, 1);
    uint32_t command = publication(config, 1);
    int32_t out[FRAMES * 2u];
    uint8_t heard_last_tick = 0;

    /* At 241x4, a tick straddles the one-second cutoff. */
    for (uint32_t block = 0; block <= (LEASE_FRAMES + 1024u) / FRAMES; ++block)
    {
        memset(out, 0, sizeof(out));
        metronome_mix(&engine, command, out, FRAMES, 0);
        for (uint32_t j = 0; j < FRAMES; ++j)
        {
            uint32_t frame = block * FRAMES + j;
            if (frame >= LEASE_FRAMES)
                assert(out[2u * j] == 0 && out[2u * j + 1u] == 0);
            else if (frame == LEASE_FRAMES - 1u)
                heard_last_tick = out[2u * j] != 0;
        }
    }
    assert(heard_last_tick);
    memset(out, 0, sizeof(out));
    metronome_mix(&engine, publication(config, 2), out, FRAMES, 0);
    assert(out[0] == 0 && out[2] != 0); /* A fresh command restarts after expiry. */
}

int main(void)
{
    test_config();
    test_rhythm(40, 0, 0, 1, 3, 11);     /* quarter, 3/4 */
    test_rhythm(137, 1, 1, 1, 4, 25);    /* eighth, 4/4 */
    test_rhythm(137, 2, 2, 1, 6, 480);   /* triplet, 6/4, >1 minute of fractional periods */
    test_rhythm(250, 3, 2, 0, 6, 50);    /* fastest sixteenths, accent off */
    test_tones_and_mix();
    test_stop_mute_and_edit();
    test_lease_expiry();
    puts("metronome engine tests passed");
    return 0;
}
