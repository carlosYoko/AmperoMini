#include <assert.h>
#include <stdio.h>
#include <string.h>

#include "../../MainDSP/Audio/metronome_engine.h"

#define FRAMES 64u
#define LEASE_FRAMES 44100u
#define TICK_FRAMES 512u
#define MAX_TICK 262144
#define BELL METRONOME_SOUND_COUNT

static int32_t tones[BELL + 1u][TICK_FRAMES * 2u];

static void test_config(void)
{
    uint16_t config = metronome_pack_config(137, 2, 1, 1, 2, 1);
    uint16_t max = metronome_pack_config(250, 3, 2, 1, 2, 1);
    uint16_t stopped = metronome_pack_config(40, 0, 0, 0, 0, 0);
    uint16_t bad_meter = metronome_pack_config(120, 0, 3, 0, 0, 1);

    assert(config == 0xd689u);
    assert(metronome_bpm(config) == 137 && metronome_subdivision(config) == 2);
    assert(metronome_meter(config) == 1 && metronome_sound(config) == 2);
    assert(metronome_valid_config(config));
    assert(metronome_valid_config(stopped));
    assert(metronome_valid_config(max));
    assert(!metronome_valid_config(bad_meter));
    assert(!metronome_valid_config(metronome_pack_config(39, 0, 0, 0, 0, 1)));
    assert(!metronome_valid_config(metronome_pack_config(251, 0, 0, 0, 0, 1)));
    assert(!metronome_valid_config(metronome_pack_config(120, 0, 0, 0, 3, 1)));
    assert(metronome_valid_position(config, 0) && metronome_valid_position(config, 11));
    assert(!metronome_valid_position(config, 12));
    assert(metronome_valid_position(max, 23) && !metronome_valid_position(max, 24));
    assert(!metronome_valid_position(max, 0x80) && !metronome_valid_position(max, 0xff));
    assert(!metronome_valid_position(stopped, 0) && !metronome_valid_position(bad_meter, 0));
    assert(metronome_valid_position(config, METRONOME_POSITION_INVALID));
    assert(metronome_valid_position(stopped, METRONOME_POSITION_INVALID));
}

static void test_tones_and_mix(void)
{
    /* Click, Wood and Beep match the unaccented 4237e0a samples; the Bell
     * has one fingerprint independent of the selected sound.
     */
    const uint32_t fingerprints[] = {0x5d144e8bu, 0xe20201ffu, 0x7788e98bu, 0x50d62f41u};
    for (uint8_t accent = 0; accent <= 1u; ++accent)
    {
        for (uint8_t sound = 0; sound < METRONOME_SOUND_COUNT; ++sound)
        {
            MetronomeEngine engine = {0};
            MetronomeEngine clipped = {0};
            int32_t wave[(TICK_FRAMES + 1u) * 2u] = {0};
            int32_t out[TICK_FRAMES * 2u + 2u];
            uint16_t config = metronome_pack_config(250, 3, 2, accent, sound, 1);
            uint32_t command = metronome_publish(0, config, 1);
            uint32_t hash = 2166136261u;
            unsigned int positive = 0, negative = 0;

            out[0] = 123;
            out[TICK_FRAMES * 2u + 1u] = -321;
            for (unsigned int i = 0; i < TICK_FRAMES; ++i)
            {
                out[2u * i + 1u] = METRONOME_PCM_LIMIT;
                out[2u * i + 2u] = -METRONOME_PCM_LIMIT;
            }
            metronome_mix(&engine, command, wave, TICK_FRAMES + 1u, 0);
            metronome_mix(&clipped, command, &out[1], TICK_FRAMES, 0);
            assert(out[0] == 123 && out[TICK_FRAMES * 2u + 1u] == -321);
            assert(wave[0] == 0 && wave[TICK_FRAMES * 2u] == 0 && wave[TICK_FRAMES * 2u + 1u] == 0);
            for (unsigned int i = 0; i < TICK_FRAMES; ++i)
            {
                int32_t tick = wave[2u * i];
                assert(tick == wave[2u * i + 1u]);
                assert(tick <= MAX_TICK && tick >= -MAX_TICK);
                assert(out[2u * i + 1u] == METRONOME_PCM_LIMIT + (tick < 0 ? tick : 0));
                assert(out[2u * i + 2u] == -METRONOME_PCM_LIMIT + (tick > 0 ? tick : 0));
                positive += tick > 0;
                negative += tick < 0;
                hash = (hash ^ (uint32_t)tick) * 16777619u;
            }
            assert(positive > 50u && negative > 50u);
            assert(hash == fingerprints[accent ? BELL : sound]);
            if (!accent)
                memcpy(tones[sound], wave, sizeof(tones[sound]));
            else if (sound == 0)
                memcpy(tones[BELL], wave, sizeof(tones[BELL]));
            else
                assert(memcmp(tones[BELL], wave, sizeof(tones[BELL])) == 0);
        }
    }
    for (uint8_t a = 1; a <= BELL; ++a)
        for (uint8_t b = 0; b < a; ++b)
            assert(memcmp(tones[a], tones[b], sizeof(tones[a])) != 0);
}

static uint32_t expected_onset(uint32_t pulse, unsigned int speed)
{
    return (uint32_t)(((uint64_t)pulse * 60u * 44100u + speed - 1u) / speed);
}

static void test_rhythm(uint8_t bpm, uint8_t subdivision, uint8_t meter, uint8_t accent, uint8_t sound,
                        unsigned int quarter_beats, uint32_t pulses)
{
    MetronomeEngine engine = {0};
    uint16_t config = metronome_pack_config(bpm, subdivision, meter, accent, sound, 1);
    unsigned int speed = (subdivision + 1u) * bpm;
    unsigned int bar = quarter_beats * (subdivision + 1u);
    uint32_t last_frame = expected_onset(pulses - 1u, speed) + TICK_FRAMES;
    uint32_t command = 0;
    uint32_t pulse = 0;
    uint32_t onset = 0, next = expected_onset(1, speed);

    for (uint32_t block = 0; block <= last_frame / FRAMES; ++block)
    {
        int32_t out[FRAMES * 2u] = {0};
        /* ~30 ms renewals are not aligned to the beat and the counter wraps. */
        if (block % 21u == 0)
            command = metronome_publish(command, config, 0);
        metronome_mix(&engine, command, out, FRAMES, 0);
        for (uint32_t j = 0; j < FRAMES; ++j)
        {
            uint32_t frame = block * FRAMES + j;
            if (frame == next)
            {
                onset = next;
                next = expected_onset(++pulse + 1u, speed);
            }
            uint32_t age = frame - onset;
            uint8_t tone = accent && pulse % bar == 0 ? BELL : sound;
            int32_t want = age < TICK_FRAMES ? tones[tone][2u * age] : 0;
            assert(out[2u * j] == want && out[2u * j + 1u] == want);
        }
        assert((uint8_t)metronome_status(&engine) == pulse % bar);
    }
    assert(pulse + 1u == pulses);
}

static void test_stop_mute_and_edit(void)
{
    MetronomeEngine engine = {0};
    uint16_t config = metronome_pack_config(120, 0, 1, 1, 0, 1);
    uint32_t command = metronome_publish(0, config, 1);
    int32_t tone[20] = {0};
    int32_t out[20] = {0};
    int32_t original[20];

    for (unsigned int i = 0; i < 20u; ++i)
        original[i] = (int32_t)i - 10;
    memcpy(out, original, sizeof(out));
    metronome_mix(&engine, 0, out, 10, 0);
    assert(memcmp(out, original, sizeof(out)) == 0);
    assert((uint8_t)metronome_status(&engine) == METRONOME_POSITION_INVALID);
    metronome_mix(&engine, command, out, 10, 1);
    assert(memcmp(out, original, sizeof(out)) == 0);
    assert((uint8_t)metronome_status(&engine) == 0);
    metronome_mix(&engine, command, tone, 10, 0);
    assert(tone[0] == tones[BELL][20]); /* Muted time advances through the attack. */
    command = metronome_publish(command, config & ~METRONOME_ENABLED, 0);
    metronome_mix(&engine, command, out, 10, 0);
    assert(memcmp(out, original, sizeof(out)) == 0);
    assert((uint8_t)metronome_status(&engine) == METRONOME_POSITION_INVALID);
    command = metronome_publish(command, config, 0);
    metronome_mix(&engine, command, out, 10, 0);
    assert(out[0] == original[0] && out[2] == original[2] + tones[BELL][2]);

    config = metronome_pack_config(140, 0, 1, 0, 0, 1);
    memcpy(out, original, sizeof(out));
    command = metronome_publish(command, config, 0);
    metronome_mix(&engine, command, out, 10, 0);
    assert(out[0] == original[0] && out[2] == original[2] + tones[0][2]); /* Edit restarts. */
}

static void test_position_ack(void)
{
    MetronomeEngine engine = {0};
    uint16_t config = metronome_pack_config(250, 3, 2, 1, 0, 1);
    uint32_t start = metronome_publish(0, config, 1);
    int32_t out[FRAMES * 2u] = {0};
    const uint8_t invalid = METRONOME_POSITION_INVALID;

    assert(metronome_ack_position(metronome_status(&engine), 0, start) == invalid);
    metronome_receive(&engine, start);
    assert(metronome_ack_position(metronome_status(&engine), 0, start) == invalid);
    metronome_mix(&engine, start, out, 1, 1);
    assert(metronome_ack_position(metronome_status(&engine), 0, start) == 0);
    for (unsigned int i = 0; i < 42u; ++i) /* Past the 60 ms subdivision, but still on beat one. */
        metronome_mix(&engine, start, out, FRAMES, 1);
    uint32_t old_status = metronome_status(&engine);
    assert((uint8_t)old_status == 1);
    uint32_t renewal = metronome_publish(start, config, 0);
    assert(metronome_ack_position(old_status, start, renewal) == 1);
    uint32_t second_renewal = metronome_publish(renewal, config, 0);
    assert(metronome_ack_position(old_status, renewal, second_renewal) == invalid);
    metronome_mix(&engine, second_renewal, out, 1, 1);
    assert(metronome_ack_position(metronome_status(&engine), renewal, second_renewal) == 1);

    uint32_t edit = metronome_publish(second_renewal, config ^ METRONOME_ACCENT, 0);
    assert(metronome_ack_position(metronome_status(&engine), second_renewal, edit) == invalid);
    uint32_t back_to_original = metronome_publish(edit, config, 0);
    /* The ISR skipped the intermediate configuration. It still restarts. */
    assert(metronome_ack_position(metronome_status(&engine), edit, back_to_original) == invalid);
    metronome_mix(&engine, back_to_original, out, 1, 1);
    assert(metronome_ack_position(metronome_status(&engine), edit, back_to_original) == 0);

    /* Explicit Start also drops the old position when a previous stop never arrived. */
    uint32_t explicit_start = metronome_publish(back_to_original, config, 1);
    assert(metronome_ack_position(metronome_status(&engine), back_to_original, explicit_start) == invalid);
    metronome_mix(&engine, explicit_start, out, FRAMES, 0);
    assert(memcmp(out, tones[BELL], sizeof(out)) == 0);
    assert(metronome_ack_position(metronome_status(&engine), back_to_original, explicit_start) == 0);

    uint32_t stop = metronome_publish(explicit_start, config & ~METRONOME_ENABLED, 0);
    assert(metronome_ack_position(metronome_status(&engine), explicit_start, stop) == invalid);
    uint32_t restart = metronome_publish(stop, config, 1);
    memset(out, 0, sizeof(out));
    metronome_mix(&engine, restart, out, FRAMES, 0);
    assert((uint8_t)metronome_status(&engine) == 0);
    assert(memcmp(out, tones[BELL], sizeof(out)) == 0); /* Stop/start in one block. */
    metronome_mix(&engine, metronome_publish(restart, config & ~METRONOME_ENABLED, 0), out, FRAMES, 0);
    assert((uint8_t)metronome_status(&engine) == invalid);
}

static void test_lease_expiry(void)
{
    MetronomeEngine engine = {0};
    uint16_t config = metronome_pack_config(241, 3, 1, 1, 0, 1);
    uint32_t command = metronome_publish(0, config, 1);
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
        assert(((uint8_t)metronome_status(&engine) == METRONOME_POSITION_INVALID) ==
               ((block + 1u) * FRAMES >= LEASE_FRAMES));
    }
    assert(heard_last_tick);
    uint32_t restart = metronome_publish(command, config, 0);
    assert(metronome_ack_position(metronome_status(&engine), command, restart) == METRONOME_POSITION_INVALID);
    memset(out, 0, sizeof(out));
    metronome_mix(&engine, restart, out, FRAMES, 0);
    assert(memcmp(out, tones[BELL], sizeof(out)) == 0); /* Fresh command restarts after expiry. */
    assert(metronome_ack_position(metronome_status(&engine), command, restart) == 0);
}

int main(void)
{
    test_config();
    test_tones_and_mix();
    test_rhythm(40, 0, 0, 1, 0, 3, 11);     /* quarter, 3/4 */
    test_rhythm(137, 1, 1, 1, 1, 4, 25);    /* eighth, 4/4 */
    test_rhythm(137, 2, 2, 1, 2, 6, 480);   /* triplet, 6/4, >1 minute of fractional periods */
    for (uint8_t sound = 0; sound < METRONOME_SOUND_COUNT; ++sound)
        test_rhythm(250, 3, 2, 0, sound, 6, 50); /* fastest sixteenths, accent off */
    test_stop_mute_and_edit();
    test_position_ack();
    test_lease_expiry();
    puts("metronome engine tests passed");
    return 0;
}
