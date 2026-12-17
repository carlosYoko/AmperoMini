#include <assert.h>
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "../../MainDSP/Audio/metronome_engine.h"
#include "../../Components/Metronome/practice_statistics.h"
#include "../../Components/Metronome/practice_palm_cue.h"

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

static MetronomeCommand publish_plain(MetronomeCommand previous, uint16_t config, uint8_t restart)
{
    const MetronomeSettings settings = {.config = config};
    return metronome_publish(previous, &settings, restart);
}

static MetronomeTelemetry ack(const MetronomeEngine *engine, const MetronomeCommand *command)
{
    MetronomeSnapshot snapshot = metronome_snapshot(engine);
    return metronome_ack_telemetry(&snapshot, command);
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
            MetronomeCommand command = publish_plain((MetronomeCommand){0}, config, 1);
            uint32_t hash = 2166136261u;
            unsigned int positive = 0, negative = 0;

            out[0] = 123;
            out[TICK_FRAMES * 2u + 1u] = -321;
            for (unsigned int i = 0; i < TICK_FRAMES; ++i)
            {
                out[2u * i + 1u] = METRONOME_PCM_LIMIT;
                out[2u * i + 2u] = -METRONOME_PCM_LIMIT;
            }
            metronome_mix(&engine, &command, wave, TICK_FRAMES + 1u, 0);
            metronome_mix(&clipped, &command, &out[1], TICK_FRAMES, 0);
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
    MetronomeCommand command = {0};
    uint32_t pulse = 0;
    uint32_t onset = 0, next = expected_onset(1, speed);

    for (uint32_t block = 0; block <= last_frame / FRAMES; ++block)
    {
        int32_t out[FRAMES * 2u] = {0};
        /* ~30 ms renewals are not aligned to the beat and the counter wraps. */
        if (block % 21u == 0)
            command = publish_plain(command, config, 0);
        metronome_mix(&engine, &command, out, FRAMES, 0);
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
        assert(metronome_snapshot(&engine).data.position == pulse % bar);
    }
    assert(pulse + 1u == pulses);
}

static void test_stop_mute_and_edit(void)
{
    MetronomeEngine engine = {0};
    uint16_t config = metronome_pack_config(120, 0, 1, 1, 0, 1);
    MetronomeCommand command = publish_plain((MetronomeCommand){0}, config, 1);
    int32_t tone[20] = {0};
    int32_t out[20] = {0};
    int32_t original[20];

    for (unsigned int i = 0; i < 20u; ++i)
        original[i] = (int32_t)i - 10;
    memcpy(out, original, sizeof(out));
    metronome_mix(&engine, &(MetronomeCommand){0}, out, 10, 0);
    assert(memcmp(out, original, sizeof(out)) == 0);
    assert(metronome_snapshot(&engine).data.position == METRONOME_POSITION_INVALID);
    metronome_mix(&engine, &command, out, 10, 1);
    assert(memcmp(out, original, sizeof(out)) == 0);
    assert(metronome_snapshot(&engine).data.position == 0);
    metronome_mix(&engine, &command, tone, 10, 0);
    assert(tone[0] == tones[BELL][20]); /* Muted time advances through the attack. */
    command = publish_plain(command, config & ~METRONOME_ENABLED, 0);
    metronome_mix(&engine, &command, out, 10, 0);
    assert(memcmp(out, original, sizeof(out)) == 0);
    assert(metronome_snapshot(&engine).data.position == METRONOME_POSITION_INVALID);
    command = publish_plain(command, config, 0);
    metronome_mix(&engine, &command, out, 10, 0);
    assert(out[0] == original[0] && out[2] == original[2] + tones[BELL][2]);

    config = metronome_pack_config(140, 0, 1, 0, 0, 1);
    memcpy(out, original, sizeof(out));
    command = publish_plain(command, config, 0);
    metronome_mix(&engine, &command, out, 10, 0);
    assert(out[0] == original[0] && out[2] == original[2] + tones[0][2]); /* Edit restarts. */
}

static void test_position_ack(void)
{
    MetronomeEngine engine = {0};
    uint16_t config = metronome_pack_config(250, 3, 2, 1, 0, 1);
    MetronomeCommand start = publish_plain((MetronomeCommand){0}, config, 1);
    int32_t out[FRAMES * 2u] = {0};

    assert(ack(&engine, &start).state == METRONOME_PENDING);
    metronome_receive(&engine, &start);
    assert(ack(&engine, &start).state == METRONOME_PENDING);
    metronome_mix(&engine, &start, out, 1, 1);
    assert(ack(&engine, &start).position == 0);
    for (unsigned int i = 0; i < 42u; ++i) /* Past the 60 ms subdivision, but still on beat one. */
        metronome_mix(&engine, &start, out, FRAMES, 1);
    MetronomeSnapshot old_status = metronome_snapshot(&engine);
    assert(old_status.data.position == 1);
    MetronomeCommand renewal = publish_plain(start, config, 0);
    assert(metronome_ack_telemetry(&old_status, &renewal).position == 1);
    MetronomeCommand second_renewal = publish_plain(renewal, config, 0);
    assert(metronome_ack_telemetry(&old_status, &second_renewal).state == METRONOME_PENDING);
    metronome_mix(&engine, &second_renewal, out, 1, 1);
    assert(ack(&engine, &second_renewal).position == 1);

    MetronomeCommand edit = publish_plain(second_renewal, config ^ METRONOME_ACCENT, 0);
    assert(ack(&engine, &edit).state == METRONOME_PENDING);
    MetronomeCommand back_to_original = publish_plain(edit, config, 0);
    /* The ISR skipped the intermediate configuration. It still restarts. */
    assert(ack(&engine, &back_to_original).state == METRONOME_PENDING);
    metronome_mix(&engine, &back_to_original, out, 1, 1);
    assert(ack(&engine, &back_to_original).position == 0);

    /* Explicit Start also drops the old position when a previous stop never arrived. */
    MetronomeCommand explicit_start = publish_plain(back_to_original, config, 1);
    assert(ack(&engine, &explicit_start).state == METRONOME_PENDING);
    metronome_mix(&engine, &explicit_start, out, FRAMES, 0);
    assert(memcmp(out, tones[BELL], sizeof(out)) == 0);
    assert(ack(&engine, &explicit_start).position == 0);

    MetronomeCommand stop = publish_plain(explicit_start, config & ~METRONOME_ENABLED, 0);
    assert(ack(&engine, &stop).state == METRONOME_IDLE);
    MetronomeCommand restart = publish_plain(stop, config, 1);
    memset(out, 0, sizeof(out));
    metronome_mix(&engine, &restart, out, FRAMES, 0);
    assert(ack(&engine, &restart).position == 0);
    assert(memcmp(out, tones[BELL], sizeof(out)) == 0); /* Stop/start in one block. */
    stop = publish_plain(restart, config & ~METRONOME_ENABLED, 0);
    metronome_mix(&engine, &stop, out, FRAMES, 0);
    assert(ack(&engine, &stop).state == METRONOME_IDLE);

    /* Previous identical poll is also valid across the sequence rollover. */
    start.sequence = UINT32_MAX;
    metronome_mix(&engine, &start, out, FRAMES, 1);
    renewal = publish_plain(start, config, 0);
    assert(renewal.sequence == 0 && ack(&engine, &renewal).state == METRONOME_PRACTICE);
}

static void test_lease_expiry(void)
{
    MetronomeEngine engine = {0};
    uint16_t config = metronome_pack_config(241, 3, 1, 1, 0, 1);
    MetronomeCommand command = publish_plain((MetronomeCommand){0}, config, 1);
    int32_t out[FRAMES * 2u];
    uint8_t heard_last_tick = 0;

    /* At 241x4, a tick straddles the one-second cutoff. */
    for (uint32_t block = 0; block <= (LEASE_FRAMES + 1024u) / FRAMES; ++block)
    {
        memset(out, 0, sizeof(out));
        metronome_mix(&engine, &command, out, FRAMES, 0);
        for (uint32_t j = 0; j < FRAMES; ++j)
        {
            uint32_t frame = block * FRAMES + j;
            if (frame >= LEASE_FRAMES)
                assert(out[2u * j] == 0 && out[2u * j + 1u] == 0);
            else if (frame == LEASE_FRAMES - 1u)
                heard_last_tick = out[2u * j] != 0;
        }
        assert((metronome_snapshot(&engine).data.position == METRONOME_POSITION_INVALID) ==
               ((block + 1u) * FRAMES >= LEASE_FRAMES));
    }
    assert(heard_last_tick);
    MetronomeCommand restart = publish_plain(command, config, 0);
    assert(ack(&engine, &restart).state == METRONOME_EXPIRED);
    memset(out, 0, sizeof(out));
    metronome_mix(&engine, &restart, out, FRAMES, 0);
    assert(ack(&engine, &restart).state == METRONOME_EXPIRED);
    restart = publish_plain(restart, config, 1);
    metronome_mix(&engine, &restart, out, FRAMES, 0);
    assert(memcmp(out, tones[BELL], sizeof(out)) == 0); /* Only explicit Start opens another take. */
    assert(ack(&engine, &restart).position == 0);
}

static void test_training_wire(void)
{
    MetronomeSettings settings = {.config = metronome_pack_config(80, 1, 1, 1, 1, 1),
                                  .training = {METRONOME_RAMP_MEASURES, 16, 20, 250, 60, 4}};
    MetronomeSettings decoded;
    MetronomeTelemetry data = {.remaining_seconds = 3600, .position = 7, .state = METRONOME_LEAD_IN,
                               .bpm = 80, .lead_in_bar = 4, .take.state = METRONOME_TAKE_ACTIVE};
    MetronomeTelemetry readback;
    uint8_t restart;
    uint16_t token;
    volatile uint8_t request[METRONOME_REQUEST_BYTES];
    volatile uint8_t reply[METRONOME_REPLY_BYTES];
    /* The payload byte layout is fixed and independent of C struct padding. */
    const uint8_t request_bytes[METRONOME_REQUEST_BYTES] =
        {0, 5, 5, 11, 1, 1, 16, 20, 10, 15, 60, 4, 5, 11, 2, 1, 8, [28] = 64};
    const uint8_t reply_bytes[METRONOME_REPLY_BYTES] =
        {1, 7, 2, 0, 5, 4, 0, 1, 14, 0, 5, 11, 2, 1, 8, [47] = 2, [48] = 1, [67] = 64};
    metronome_encode_request(request, &settings, 1, 0x12b5);
    for (unsigned int i = 0; i < sizeof(request); ++i)
        assert(request[i] == request_bytes[i]);
    assert(metronome_decode_request(request, &decoded, &restart, &token));
    assert(restart == 1 && token == 0x12b5 && metronome_same_settings(&settings, &decoded));

    const uint8_t bad_fields[][2] = {{0, 0xff}, {3, 0x03}, {4, 2}, {5, 3}, {5, 0},
                                    {6, 0}, {6, 17}, {7, 0}, {7, 21}, {8, 0xfe},
                                    {10, 61}, {11, 5}, {12, 0x7f}, {16, 1}, {17, 1},
                                    {17, 2}, {17, 3}, {18, 1}, {19, 1}, {16, 2}, {20, 1}, {20, 3}};
    for (unsigned int i = 0; i < sizeof(bad_fields) / sizeof(*bad_fields); ++i)
    {
        uint8_t index = bad_fields[i][0];
        request[index] = bad_fields[i][1];
        assert(!metronome_decode_request(request, &decoded, &restart, &token));
        request[index] = request_bytes[index];
    }
    request[5] = METRONOME_RAMP_MINUTES;
    assert(!metronome_decode_request(request, &decoded, &restart, &token)); /* 16 minutes invalid */
    request[6] = 5;
    assert(metronome_decode_request(request, &decoded, &restart, &token));

    metronome_encode_reply(reply, 1, &data, 0x12b5);
    for (unsigned int i = 0; i < sizeof(reply); ++i)
        assert(reply[i] == reply_bytes[i]);
    assert(metronome_decode_reply(reply, &settings, 0x12b5, &readback));
    assert(readback.position == data.position && readback.bpm == data.bpm && readback.state == data.state &&
           readback.lead_in_bar == data.lead_in_bar && readback.remaining_seconds == data.remaining_seconds);
    assert(!metronome_decode_reply(reply, &settings, 0x12b6, &readback));
    const uint8_t bad_reply[][2] = {{0, 0}, {1, 8}, {1, 0x7f}, {2, METRONOME_PENDING}, {2, 0xff},
                                   {3, 1}, {4, 0xff}, {5, 0}, {5, 5}, {6, 1}, {8, 0xff}, {14, 1}, {14, 2}, {15, 1}};
    for (unsigned int i = 0; i < sizeof(bad_reply) / sizeof(*bad_reply); ++i)
    {
        uint8_t index = bad_reply[i][0];
        reply[index] = bad_reply[i][1];
        assert(!metronome_decode_reply(reply, &settings, 0x12b5, &readback));
        reply[index] = reply_bytes[index];
    }

    data = metronome_no_telemetry(settings.config);
    assert(data.state == METRONOME_PENDING);
    metronome_encode_reply(reply, 1, &data, 0);
    assert(metronome_decode_reply(reply, &settings, 0, &readback));
    settings.config &= ~METRONOME_ENABLED;
    assert(!metronome_decode_reply(reply, &settings, 0, &readback));
    metronome_encode_request(request, &settings, 0, 0);
    assert(metronome_decode_request(request, &decoded, &restart, &token));
    data = metronome_no_telemetry(settings.config);
    metronome_encode_reply(reply, 1, &data, 0);
    assert(readback.position == METRONOME_POSITION_INVALID);
    assert(metronome_decode_reply(reply, &settings, 0, &readback) && readback.state == METRONOME_IDLE);

    settings.config |= METRONOME_ENABLED;
    settings.training.max_bpm = 100;
    data = (MetronomeTelemetry){.remaining_seconds = 12, .state = METRONOME_PRACTICE, .bpm = 100,
                                .take = {1, 0, METRONOME_TAKE_ACTIVE}};
    assert(metronome_valid_telemetry(&settings, &data));
    data.bpm = 101;
    assert(!metronome_valid_telemetry(&settings, &data));
    data.bpm = 79;
    assert(!metronome_valid_telemetry(&settings, &data));
    data.bpm = 99;
    data.remaining_seconds = 0;
    assert(!metronome_valid_telemetry(&settings, &data));
}

static MetronomeTelemetry play_muted(MetronomeEngine *engine, MetronomeCommand *command, uint32_t frames)
{
    /* Renew on typical (1,344 frame) poll boundaries while checking exact frame offsets. */
    int32_t out[1344u * 2u];
    while (frames)
    {
        uint32_t count = frames > 1344u ? 1344u : frames;
        *command = metronome_publish(*command, &command->settings, 0);
        metronome_mix(engine, command, out, count, 1);
        frames -= count;
    }
    MetronomeTelemetry result = ack(engine, command);
    assert(metronome_valid_telemetry(&command->settings, &result));
    return result;
}

static void test_measure_ramp(void)
{
    MetronomeEngine engine = {0};
    MetronomeSettings settings = {metronome_pack_config(120, 1, 0, 1, 0, 1),
                                  .training = {METRONOME_RAMP_MEASURES, 2, 7, 130, 0, 2}};
    MetronomeCommand command = metronome_publish((MetronomeCommand){0}, &settings, 1);
    const uint32_t bar = 3u * METRONOME_MINUTE_SAMPLES / 120u;
    MetronomeTelemetry live = play_muted(&engine, &command, 1);

    assert(live.state == METRONOME_LEAD_IN && live.lead_in_bar == 1 && live.position == 0 && live.bpm == 120);
    live = play_muted(&engine, &command, bar);
    assert(live.state == METRONOME_LEAD_IN && live.lead_in_bar == 2 && live.position == 0 && live.bpm == 120);
    live = play_muted(&engine, &command, bar);
    assert(live.state == METRONOME_PRACTICE && live.lead_in_bar == 0 && live.position == 0 && live.bpm == 120);
    live = play_muted(&engine, &command, 2u * bar - 1u);
    assert(live.position == 5 && live.bpm == 120);
    live = play_muted(&engine, &command, 1);
    assert(live.position == 0 && live.bpm == 127);
    /* At the ripple-free new tempo, the next rise follows two full bars. */
    live = play_muted(&engine, &command, expected_onset(12, 2u * 127u) - 1u);
    assert(live.position == 5 && live.bpm == 127);
    live = play_muted(&engine, &command, 1);
    assert(live.position == 0 && live.bpm == 130);
    assert(play_muted(&engine, &command, 3u * bar).bpm == 130);

    /* A lower cap cannot slow the starting tempo. A real edit resets lead-in. */
    settings.training.max_bpm = 80;
    command = metronome_publish(command, &settings, 0);
    assert(ack(&engine, &command).state == METRONOME_PENDING);
    live = play_muted(&engine, &command, 5u * bar + 1u);
    assert(live.state == METRONOME_PRACTICE && live.position == 0 && live.bpm == 120);
}

static void test_minute_ramp(void)
{
    MetronomeEngine engine = {0};
    MetronomeSettings settings = {metronome_pack_config(137, 0, 1, 0, 2, 1),
                                  .training = {METRONOME_RAMP_MINUTES, 1, 8, 0, 0, 0}};
    MetronomeCommand command = metronome_publish((MetronomeCommand){0}, &settings, 1);
    /* The one-minute threshold falls between downbeats at beats 136 and 140. */
    const uint32_t first = expected_onset(140, 137);
    const uint32_t residual = first * 137u - 140u * METRONOME_MINUTE_SAMPLES;
    /* At 145 BPM, 36 bars reach the next downbeat after the two-minute
     * threshold, while counting from the first rise would take 37 bars. */
    const uint32_t next = (144u * METRONOME_MINUTE_SAMPLES - residual + 144u) / 145u;
    MetronomeTelemetry live = play_muted(&engine, &command, first);
    assert(live.bpm == 137 && live.position == 3);
    live = play_muted(&engine, &command, 1);
    assert(live.bpm == 145 && live.position == 0);
    live = play_muted(&engine, &command, next - 1u);
    assert(live.bpm == 145 && live.position == 3);
    live = play_muted(&engine, &command, 1);
    assert(live.bpm == 153 && live.position == 0);
}

static void test_duration_and_training_expiry(void)
{
    MetronomeEngine engine = {0};
    MetronomeSettings settings = {metronome_pack_config(120, 0, 1, 1, 0, 1),
                                  .training = {METRONOME_RAMP_NONE, 0, 0, 0, 1, 4}};
    MetronomeCommand command = metronome_publish((MetronomeCommand){0}, &settings, 1);
    const uint32_t lead = 8u * METRONOME_SAMPLE_RATE;
    int32_t out[FRAMES * 2u] = {0};
    MetronomeTelemetry live = play_muted(&engine, &command, lead);

    assert(live.state == METRONOME_LEAD_IN && live.lead_in_bar == 4 && live.remaining_seconds == 60);
    live = play_muted(&engine, &command, METRONOME_SAMPLE_RATE - 1u);
    assert(live.state == METRONOME_PRACTICE && live.remaining_seconds == 60);
    live = play_muted(&engine, &command, 1);
    assert(live.state == METRONOME_PRACTICE && live.remaining_seconds == 59);
    live = play_muted(&engine, &command, 59u * METRONOME_SAMPLE_RATE - 1u);
    assert(live.state == METRONOME_PRACTICE && live.remaining_seconds == 1);
    live = play_muted(&engine, &command, 1);
    assert(live.state == METRONOME_COMPLETE && live.position == METRONOME_POSITION_INVALID && !live.remaining_seconds);

    /* Renewal, settings edit, and stop never resuscitate a terminal session. */
    command = metronome_publish(command, &settings, 0);
    metronome_mix(&engine, &command, out, FRAMES, 0);
    assert(ack(&engine, &command).state == METRONOME_COMPLETE);
    assert(memcmp(out, (int32_t[FRAMES * 2u]){0}, sizeof(out)) != 0); /* Cue, not continued pulsing. */
    settings.training.duration_minutes = 2;
    command = metronome_publish(command, &settings, 0);
    assert(ack(&engine, &command).state == METRONOME_PENDING);
    assert(play_muted(&engine, &command, 1).state == METRONOME_COMPLETE);
    settings.config &= ~METRONOME_ENABLED;
    command = metronome_publish(command, &settings, 0);
    assert(play_muted(&engine, &command, 1).state == METRONOME_IDLE);

    settings.config |= METRONOME_ENABLED;
    command = metronome_publish(command, &settings, 1);
    assert(play_muted(&engine, &command, 1).state == METRONOME_LEAD_IN);
    /* Lose the lease in the first lead-in bar (a 4/4 bar lasts two seconds). */
    for (uint32_t left = LEASE_FRAMES - 1; left > 0;)
    {
        uint32_t count = left < FRAMES ? left : FRAMES;
        metronome_mix(&engine, &command, out, count, 1);
        left -= count;
    }
    assert(ack(&engine, &command).state == METRONOME_EXPIRED);
    assert(play_muted(&engine, &command, 1).state == METRONOME_EXPIRED);
    command = metronome_publish(command, &settings, 1);
    assert(ack(&engine, &command).state == METRONOME_PENDING);
    live = play_muted(&engine, &command, 1);
    assert(live.state == METRONOME_LEAD_IN && live.position == 0 && live.remaining_seconds == 120);
}

static void test_pattern_samples(MetronomePattern pattern, uint8_t meter, uint8_t subdivision,
                                 unsigned int quarter_beats, unsigned int on, unsigned int off)
{
    const uint8_t bpm = 247; /* Fractional sample period exercises wrap without drift. */
    const unsigned int speed = (subdivision + 1u) * bpm;
    const unsigned int bar = quarter_beats * (subdivision + 1u);
    const unsigned int unit = pattern.mode == METRONOME_PATTERN_SILENT_CLICK ? bar : 1;
    const unsigned int final_pulse = 2u * (on + off) * unit;
    const uint32_t last_frame = expected_onset(final_pulse, speed) + TICK_FRAMES;
    MetronomeEngine engine = {0};
    MetronomeSettings settings = {.config = metronome_pack_config(bpm, subdivision, meter, 1, 0, 1),
                                  .pattern = pattern};
    MetronomeCommand command = metronome_publish((MetronomeCommand){0}, &settings, 1);
    uint32_t pulse = 0, onset = 0, next = expected_onset(1, speed);
    unsigned int step = 0;

    for (uint32_t block = 0; block <= last_frame / FRAMES; ++block)
    {
        int32_t out[FRAMES * 2u] = {0};
        if (block % 21u == 0)
            command = metronome_publish(command, &settings, 0);
        metronome_mix(&engine, &command, out, FRAMES, 0);
        for (uint32_t j = 0; j < FRAMES; ++j)
        {
            uint32_t frame = block * FRAMES + j;
            if (frame == next)
            {
                onset = next;
                next = expected_onset(++pulse + 1u, speed);
                step = (pulse / unit) % (on + off);
            }
            uint32_t age = frame - onset;
            int32_t want = step < on && age < TICK_FRAMES ? tones[pulse % bar ? 0 : BELL][2u * age] : 0;
            /* This checks the entire gap, and the exact first resumed waveform.
             * For Silent Click every resumed waveform must be the downbeat bell. */
            assert(out[2u * j] == want && out[2u * j + 1u] == want);
        }
        MetronomeTelemetry live = ack(&engine, &command);
        assert(metronome_valid_telemetry(&settings, &live));
        assert(live.state == METRONOME_PRACTICE && live.bpm == bpm && live.position == pulse % bar);
        assert(live.cycle_step == step + 1u);
    }
    assert(pulse == final_pulse);
}

static void test_pattern_transport_and_wire(void)
{
    MetronomeEngine engine = {0};
    MetronomeSettings settings = {
        .config = metronome_pack_config(250, 3, 1, 1, 0, 1), .pattern = {METRONOME_PATTERN_BURSTS, 0, 3}
    };
    MetronomeCommand command = metronome_publish((MetronomeCommand){0}, &settings, 1);
    /* Master mute still advances the clock into the first rest pulse. */
    MetronomeTelemetry live = play_muted(&engine, &command, expected_onset(4, 1000) + 1);
    assert(live.cycle_step == 5 && live.position == 4);

    uint8_t request[METRONOME_REQUEST_BYTES], reply[METRONOME_REPLY_BYTES];
    MetronomeSettings decoded;
    MetronomeTelemetry readback;
    uint8_t restart;
    uint16_t token;
    metronome_encode_request(request, &settings, 1, 42);
    assert(metronome_decode_request(request, &decoded, &restart, &token));
    assert(metronome_same_settings(&settings, &decoded) && restart == 1 && token == 42);
    request[18] = 4;
    assert(!metronome_decode_request(request, &decoded, &restart, &token));
    request[18] = settings.pattern.burst_index;
    request[19] = 4;
    assert(!metronome_decode_request(request, &decoded, &restart, &token));

    metronome_encode_reply(reply, 1, &live, 42);
    assert(metronome_decode_reply(reply, &settings, 42, &readback));
    assert(readback.cycle_step == 5 && readback.position == 4);
    reply[15] = 21; /* 4 audible + 16 silent pulses. */
    assert(!metronome_decode_reply(reply, &settings, 42, &readback));
    reply[15] = 0;
    assert(!metronome_decode_reply(reply, &settings, 42, &readback));

    /* A pattern-only edit must discard the previous cycle position. */
    settings.pattern.rest_index = 2;
    command = metronome_publish(command, &settings, 0);
    assert(ack(&engine, &command).state == METRONOME_PENDING && !ack(&engine, &command).cycle_step);
    live = play_muted(&engine, &command, 1);
    assert(live.cycle_step == 1 && live.position == 0);
    live = play_muted(&engine, &command, expected_onset(4, 1000));
    assert(live.cycle_step == 5 && live.position == 4);

    /* Explicit Stop and Start from a gap clear the old clock and cycle. */
    settings.config &= ~METRONOME_ENABLED;
    command = metronome_publish(command, &settings, 0);
    live = play_muted(&engine, &command, 1);
    assert(live.state == METRONOME_IDLE && live.position == METRONOME_POSITION_INVALID && !live.cycle_step);
    settings.config |= METRONOME_ENABLED;
    command = metronome_publish(command, &settings, 1);
    int32_t out[TICK_FRAMES * 2u] = {0};
    metronome_mix(&engine, &command, out, TICK_FRAMES, 0);
    assert(memcmp(out, tones[BELL], sizeof(out)) == 0);
    live = ack(&engine, &command);
    assert(live.cycle_step == 1 && live.position == 0);

    settings.pattern = (MetronomePattern){.mode = METRONOME_PATTERN_SILENT_CLICK};
    metronome_encode_request(request, &settings, 1, 42);
    assert(metronome_decode_request(request, &decoded, &restart, &token));
    assert(metronome_same_settings(&settings, &decoded));
    request[18] = 1;
    assert(!metronome_decode_request(request, &decoded, &restart, &token));
    live.cycle_step = 8;
    assert(metronome_valid_telemetry(&settings, &live));
    live.cycle_step = 9;
    assert(!metronome_valid_telemetry(&settings, &live));
}

typedef struct
{
    MetronomeEngine engine;
    MetronomeCommand command;
    uint32_t frame;
} PracticeRun;

static PracticeRun practice_start(uint8_t mode)
{
    PracticeRun run = {0};
    const MetronomeSettings settings = {
        .config = metronome_pack_config(137, 1, 1, 1, 0, 1), .analysis = mode
    };
    run.command = metronome_publish(run.command, &settings, 1);
    return run;
}

/* Deterministic sub-floor noise, plus an optional decaying triangular note.
 * A strong signal in the other interleaved slot must not be detected. */
static void practice_feed(PracticeRun *run, uint32_t frames, int32_t amplitude, uint8_t valid)
{
    uint32_t length = frames;
    while (frames)
    {
        int32_t in[137u * 2u], out[137u * 2u] = {0};
        uint32_t count = frames > 137u ? 137u : frames;
        for (uint32_t i = 0; i < count; ++i)
        {
            uint32_t age = length - frames + i;
            int32_t noise = (int32_t)(((run->frame + i) * 2531011u >> 18) % 2001u) - 1000;
            uint32_t period = length >= 6000 ? 536u : 192u; /* About 82 or 230 Hz. */
            int32_t quarter = (int32_t)(period / 4u);
            int32_t phase = (int32_t)(age % period);
            int32_t wave = phase < 2 * quarter ? quarter - phase : phase - 3 * quarter;
            in[i * 2u] = noise + (int32_t)((int64_t)(amplitude / quarter) * wave * (length - age) / length);
            in[i * 2u + 1u] = 1000000;
        }
        metronome_process_block(&run->engine, &run->command, out, valid ? in : NULL, count, 0);
        frames -= count;
        run->frame += count;
    }
}

static void practice_until(PracticeRun *run, uint32_t frame)
{
    assert(frame >= run->frame);
    while (frame != run->frame)
    {
        uint32_t left = frame - run->frame;
        run->command = metronome_publish(run->command, &run->command.settings, 0);
        practice_feed(run, left > 4000 ? 4000 : left, 0, 1);
    }
}

static MetronomeTelemetry practice_poll(PracticeRun *run, uint16_t token)
{
    uint8_t wire[METRONOME_REPLY_BYTES];
    MetronomeTelemetry readback;
    const MetronomeTelemetry live = ack(&run->engine, &run->command);
    metronome_encode_reply(wire, 1, &live, token);
    assert(metronome_decode_reply(wire, &run->command.settings, token, &readback));
    return readback;
}

static void test_dynamics(void)
{
    PracticeRun run = practice_start(METRONOME_ANALYSIS_DYNAMICS);
    practice_until(&run, 9000);
    MetronomeAnalysisTelemetry data = practice_poll(&run, 1).analysis;
    assert(!data.signal && !data.count);
    practice_feed(&run, 192, 42000, 1);
    data = practice_poll(&run, 2).analysis;
    assert(data.signal && !data.count); /* Signal detected, no finished peak yet. */
    practice_feed(&run, 5000, 0, 1);
    data = practice_poll(&run, 3).analysis;
    assert(!data.signal && data.count == 1 && data.levels[0]);
    const uint8_t soft = data.levels[0];

    /* An isolated ringing note produces one entry, not one per envelope peak. */
    practice_feed(&run, 6000, 650000, 1);
    data = practice_poll(&run, 4).analysis;
    assert(data.count == 2 && data.levels[0] == soft && data.levels[1] > soft);
    uint8_t expected[10] = {soft, data.levels[1]};
    for (unsigned int i = 2; i < 10; ++i)
    {
        practice_until(&run, run.frame + 5500);
        practice_feed(&run, 900, 60000 * (int32_t)i, 1);
        if (i == 6)
            continue; /* Lose this poll (no renewal and no reply to consume). */
        data = practice_poll(&run, (uint16_t)(i + 3u)).analysis;
        assert(data.count == (i < 8 ? i + 1u : 8u));
        expected[i] = data.levels[data.count - 1u];
        if (i == 7)
        {
            expected[6] = data.levels[6];
            assert(expected[5] <= expected[6] && expected[6] <= expected[7]);
        }
    }
    assert(memcmp(data.levels, expected + 2, sizeof(data.levels)) == 0);

    /* Drop a block during peak collection. Do not append the truncated note
     * or invent a new onset when the next valid audio starts. */
    practice_until(&run, run.frame + 5000);
    practice_feed(&run, 128, 600000, 1);
    practice_feed(&run, 128, 0, 0);
    practice_feed(&run, 6000, 600000, 1);
    data = practice_poll(&run, 99).analysis;
    assert(memcmp(data.levels, expected + 2, sizeof(data.levels)) == 0);

    run.command = metronome_publish(run.command, &run.command.settings, 1);
    assert(practice_poll(&run, 100).state == METRONOME_PENDING);
    practice_feed(&run, 6000, 400000, 1); /* Already ringing at restart. */
    data = practice_poll(&run, 101).analysis;
    assert(!data.count && data.signal);
    practice_until(&run, run.frame + 5000);
    practice_feed(&run, 800, 400000, 1);
    assert(practice_poll(&run, 102).analysis.count == 1);
}

static void test_picking(void)
{
    PracticeRun run = practice_start(METRONOME_ANALYSIS_PICKING);
    const uint32_t speed = 137u * 2u;
    const uint8_t classified[] = {METRONOME_ATTACK_EARLY, METRONOME_ATTACK_ON_TIME, METRONOME_ATTACK_LATE};
    const int32_t offsets[] = {-2400, 0, 2400};
    practice_feed(&run, 2000, 300000, 1); /* Initial downbeat is unscored during priming. */
    assert(!practice_poll(&run, 0).analysis.hits);
    for (unsigned int i = 0; i < 3; ++i)
    {
        uint32_t beat = expected_onset(i + 1u, speed);
        practice_until(&run, (uint32_t)((int32_t)beat + offsets[i]));
        practice_feed(&run, 600, 400000, 1);
        MetronomeAnalysisTelemetry data = practice_poll(&run, (uint16_t)(i + 1u)).analysis;
        assert(data.timing == classified[i] && !data.missed && !data.extra);
        assert(data.hits == (i == 0 ? 0 : 1));
    }
    /* Miss a whole pulse, then make an extra attack between pulses. */
    practice_until(&run, expected_onset(4, speed) + 3600u);
    practice_feed(&run, 600, 300000, 1);
    MetronomeAnalysisTelemetry data = practice_poll(&run, 4).analysis;
    assert(data.timing == METRONOME_ATTACK_EXTRA && data.hits == 1 && data.missed == 1 && data.extra == 1);

    /* Two strikes in one pulse window. Omit a renewal between the two and
     * discard the reply after the first; the second report contains totals. */
    uint32_t beat = expected_onset(5, speed);
    practice_until(&run, beat - 2300u);
    practice_feed(&run, 224, 400000, 1);
    (void)practice_poll(&run, 5);
    practice_feed(&run, 3950, 0, 1);
    practice_feed(&run, 600, 500000, 1);
    data = practice_poll(&run, 7).analysis;
    assert(data.timing == METRONOME_ATTACK_EXTRA && data.hits == 1 && data.missed == 1 && data.extra == 2);

    beat = expected_onset(6, speed);
    practice_until(&run, beat - 128u);
    practice_feed(&run, 256, 700000, 0);
    practice_until(&run, beat + 3200u);
    data = practice_poll(&run, 8).analysis;
    assert(data.hits == 1 && data.missed == 1 && data.extra == 2); /* No fabricated miss. */

    MetronomeSettings stop = run.command.settings;
    stop.config &= ~METRONOME_ENABLED;
    run.command = metronome_publish(run.command, &stop, 0);
    practice_feed(&run, 4000, 400000, 1);
    MetronomeTelemetry idle = practice_poll(&run, 9);
    assert(idle.state == METRONOME_IDLE && !idle.analysis.hits && !idle.analysis.missed && !idle.analysis.extra);
    assert(!run.engine.analysis.window && !run.engine.analysis.detector.signal_hold);
}

static void test_picking_tolerance(void)
{
    const struct
    {
        uint16_t bpm;
        uint8_t subdivision;
        int16_t offset_ms;
        uint8_t timing;
    } cases[] = {
        {120, 0, -35, METRONOME_ATTACK_ON_TIME}, {120, 0, 35, METRONOME_ATTACK_ON_TIME},
        {120, 1, -35, METRONOME_ATTACK_ON_TIME}, {120, 1, 35, METRONOME_ATTACK_ON_TIME},
        {120, 2, -35, METRONOME_ATTACK_ON_TIME}, {120, 2, 35, METRONOME_ATTACK_ON_TIME},
        {120, 3, -35, METRONOME_ATTACK_ON_TIME}, {120, 3, 35, METRONOME_ATTACK_ON_TIME},
        {250, 3, -19, METRONOME_ATTACK_ON_TIME}, {250, 3, 19, METRONOME_ATTACK_ON_TIME},
        {250, 3, -23, METRONOME_ATTACK_EARLY}, {250, 3, 23, METRONOME_ATTACK_LATE},
        {250, 3, 30, METRONOME_ATTACK_EXTRA} /* Between two independent scoring windows. */
    };
    for (unsigned int i = 0; i < sizeof(cases) / sizeof(cases[0]); ++i)
    {
        PracticeRun run = {0};
        const MetronomeSettings settings = {
            .config = metronome_pack_config(cases[i].bpm, cases[i].subdivision, 1, 1, 0, 1),
            .analysis = METRONOME_ANALYSIS_PICKING
        };
        run.command = metronome_publish(run.command, &settings, 1);
        const uint32_t speed = cases[i].bpm * (cases[i].subdivision + 1u);
        const int32_t offset = (int32_t)METRONOME_SAMPLE_RATE * cases[i].offset_ms / 1000;
        practice_until(&run, (uint32_t)((int32_t)expected_onset(1, speed) + offset));
        practice_feed(&run, 224, 400000, 1);
        const MetronomeAnalysisTelemetry data = practice_poll(&run, 1).analysis;
        assert(data.timing == cases[i].timing);
        assert(data.hits == (cases[i].timing == METRONOME_ATTACK_ON_TIME));
        assert(data.missed == (cases[i].timing == METRONOME_ATTACK_EXTRA));
        assert(data.extra == (cases[i].timing == METRONOME_ATTACK_EXTRA));
    }
}

static void test_analysis_wire(void)
{
    PracticeRun run = practice_start(METRONOME_ANALYSIS_DYNAMICS);
    uint8_t request[METRONOME_REQUEST_BYTES], reply[METRONOME_REPLY_BYTES], restart;
    uint16_t token;
    MetronomeSettings decoded;
    metronome_encode_request(request, &run.command.settings, 1, 23);
    assert(metronome_decode_request(request, &decoded, &restart, &token));
    assert(decoded.analysis == METRONOME_ANALYSIS_DYNAMICS && token == 23 && restart);
    request[17] = METRONOME_PATTERN_SILENT_CLICK;
    assert(!metronome_decode_request(request, &decoded, &restart, &token));

    practice_feed(&run, 1400, 0, 1);
    practice_feed(&run, 1000, 400000, 1);
    MetronomeTelemetry live = ack(&run.engine, &run.command), readback;
    const uint8_t fields[][2] = {{16, 1}, {20, 1}, {24, 1}, {28, METRONOME_ATTACK_EXTRA},
                                 {29, 2}, {30, 9}, {31, 0}, {31, 128}, {32, 127}};
    assert(live.analysis.count == 1);
    for (unsigned int i = 0; i < sizeof(fields) / sizeof(fields[0]); ++i)
    {
        metronome_encode_reply(reply, 1, &live, 23);
        reply[fields[i][0]] = fields[i][1];
        assert(!metronome_decode_reply(reply, &run.command.settings, 23, &readback));
    }

    practice_feed(&run, METRONOME_LEASE_SAMPLES, 0, 1);
    live = practice_poll(&run, 24);
    assert(live.state == METRONOME_EXPIRED && !live.analysis.count && !run.engine.analysis.data.count);
    run.command = metronome_publish(run.command, &run.command.settings, 0);
    practice_feed(&run, 4000, 400000, 1);
    assert(practice_poll(&run, 25).state == METRONOME_EXPIRED);
    assert(!run.engine.lease_samples && !run.engine.analysis.data.count);
}

/* A phase-continuous synthetic input; channel 1 is deliberately different.
 * Renewals may be irregular without resetting capture or changing its base. */
static void bend_feed(PracticeRun *run, double *phase, double from, double to, double harmonic,
                      unsigned int blocks, uint8_t valid, uint8_t mute)
{
    uint32_t noise = 0x984652afu;
    for (unsigned int block = 0; block < blocks; ++block)
    {
        int32_t in[2 * FRAMES], out[2 * FRAMES];
        for (unsigned int i = 0; i < FRAMES; ++i)
        {
            double hz = from + (to - from) * (block * FRAMES + i) / (blocks * FRAMES);
            *phase += hz * (6.283185307179586 / METRONOME_SAMPLE_RATE);
            if (*phase >= 6.283185307179586)
                *phase -= 6.283185307179586;
            noise ^= noise << 13;
            noise ^= noise >> 17;
            noise ^= noise << 5;
            double signal = hz > 0 ? 420000.0 * (sin(*phase) + harmonic * sin(2 * *phase + 0.6) +
                                                  0.18 * sin(3 * *phase)) : 0;
            if (hz < 0) /* Broadband, above the silence gate, not periodic. */
                signal = ((int32_t)(noise & 0x7fffu) - 16384) * 70;
            in[i * 2u] = (int32_t)signal + (int32_t)(noise & 511u) - 256;
            in[i * 2u + 1u] = i & 1u ? 2500000 : 0;
            out[i * 2u] = -123456;
            out[i * 2u + 1u] = 234567;
        }
        metronome_process_block(&run->engine, &run->command, out, valid ? in : NULL, FRAMES, mute);
        for (unsigned int i = 0; i < FRAMES; ++i)
            assert(out[2 * i] == -123456 && out[2 * i + 1] == 234567); /* Never click or alter audio. */
        run->frame += FRAMES;
    }
}

static void assert_bend(PracticeRun *run, uint16_t base, int cents, int result)
{
    MetronomeBendTelemetry bend = practice_poll(run, 31).bend;
    assert(bend.status == METRONOME_BEND_TRACKING && bend.base_decihz == base);
    assert(bend.cents >= cents - 5 && bend.cents <= cents + 5);
    assert(metronome_bend_result(bend.cents, METRONOME_BEND_DEFAULT_TARGET) == result);
}

static void test_bends(void)
{
    const double notes[] = {73.42, 82.41, 110.0, 196.0, 329.63, 440.0, 880.0, 1160.0};
    for (unsigned int i = 0; i < sizeof(notes) / sizeof(notes[0]); ++i)
    {
        PracticeRun run = practice_start(METRONOME_ANALYSIS_BENDS);
        double phase = 0.1;
        /* Dominant octave harmonic on the low and middle strings. */
        bend_feed(&run, &phase, notes[i], notes[i], i < 6 ? 4.5 : 0.0, 55, 1, 0);
        MetronomeBendTelemetry data = practice_poll(&run, 30).bend;
        assert(!data.base_decihz && data.status == METRONOME_BEND_CAPTURING);
        bend_feed(&run, &phase, notes[i], notes[i], i < 6 ? 4.5 : 0.0, 30, 1, 0);
        data = practice_poll(&run, 31).bend;
        assert(data.status == METRONOME_BEND_TRACKING);
        assert(fabs(data.base_decihz / 10.0 - notes[i]) < notes[i] * 0.0025);
    }

    PracticeRun run = practice_start(METRONOME_ANALYSIS_BENDS);
    double phase = 0;
    bend_feed(&run, &phase, -1, -1, 0, 85, 1, 0);
    MetronomeBendTelemetry data = practice_poll(&run, 32).bend;
    assert(data.status == METRONOME_BEND_UNRELIABLE && !data.base_decihz);
    bend_feed(&run, &phase, 196, 275, 1, 100, 1, 0);
    assert(!practice_poll(&run, 33).bend.base_decihz); /* Moving pitch is not a base. */
    const double note = 196.0;
    bend_feed(&run, &phase, note, note, 1, 100, 1, 0);
    uint16_t base = practice_poll(&run, 34).bend.base_decihz;
    assert(base >= 1957 && base <= 1963);
    assert_bend(&run, base, 0, -1);

    const int steps[] = {-40, 100, 200, 260};
    const int results[] = {-1, -1, 0, 1};
    double previous = note;
    for (unsigned int i = 0; i < sizeof(steps) / sizeof(steps[0]); ++i)
    {
        double hz = note * exp2(steps[i] / 1200.0);
        run.command = metronome_publish(run.command, &run.command.settings, 0);
        for (unsigned int step = 0; step < 4; ++step)
        {
            double lo = previous + (hz - previous) * step / 4.0;
            double hi = previous + (hz - previous) * (step + 1u) / 4.0;
            bend_feed(&run, &phase, lo, hi, 1, 30, 1, 0);
            data = practice_poll(&run, 35).bend;
            assert(data.base_decihz == base);
            if (i == 2 && step == 2) /* Already following the bend, not just its endpoint. */
                assert(data.status == METRONOME_BEND_TRACKING && data.cents > 125 && data.cents < 185);
        }
        bend_feed(&run, &phase, hz, hz, 1, 45, 1, 0);
        assert_bend(&run, base, steps[i], results[i]);
        previous = hz;
    }
    assert(metronome_bend_result(184, 200) == -1 && metronome_bend_result(185, 200) == 0);
    assert(metronome_bend_result(215, 200) == 0 && metronome_bend_result(216, 200) == 1);

    bend_feed(&run, &phase, previous, previous, 0, 1, 0, 0);
    data = practice_poll(&run, 36).bend;
    assert(data.status == METRONOME_BEND_INVALID && !data.cents && data.base_decihz == base);
    bend_feed(&run, &phase, previous, previous, 0, 2, 1, 0);
    data = practice_poll(&run, 37).bend;
    assert(data.status == METRONOME_BEND_UNRELIABLE && !data.cents && data.base_decihz == base);
    bend_feed(&run, &phase, previous, previous, 0, 50, 1, 0);
    assert_bend(&run, base, 260, 1);
    bend_feed(&run, &phase, 0, 0, 0, 15, 1, 0);
    data = practice_poll(&run, 38).bend;
    assert(data.status == METRONOME_BEND_SILENT && !data.cents && data.base_decihz == base);
    bend_feed(&run, &phase, -1, -1, 0, 55, 1, 0);
    data = practice_poll(&run, 39).bend;
    assert(data.status == METRONOME_BEND_UNRELIABLE && !data.cents && data.base_decihz == base);
    bend_feed(&run, &phase, note, note, 0, 1, 1, 1);
    assert(practice_poll(&run, 40).bend.status == METRONOME_BEND_INVALID);

    /* Explicit restart (Recapture) rejects old snapshots, including on the
     * first ACK, then locks a completely different note without leaving Bends. */
    run.command = metronome_publish(run.command, &run.command.settings, 1);
    assert(practice_poll(&run, 41).state == METRONOME_PENDING);
    bend_feed(&run, &phase, 0, 0, 0, 12, 1, 0);
    data = practice_poll(&run, 42).bend;
    assert(!data.base_decihz && !data.cents);
    bend_feed(&run, &phase, 110, 110, 3, 100, 1, 0);
    data = practice_poll(&run, 43).bend;
    assert(data.status == METRONOME_BEND_TRACKING && data.base_decihz == 1100);
    bend_feed(&run, &phase, 0, 0, 0, METRONOME_LEASE_SAMPLES / 64u, 1, 0);
    assert(practice_poll(&run, 44).state == METRONOME_EXPIRED && !run.engine.bend.data.base_decihz);
    run.command = metronome_publish(run.command, &run.command.settings, 0);
    bend_feed(&run, &phase, 110, 110, 0, 85, 1, 0);
    assert(practice_poll(&run, 45).state == METRONOME_EXPIRED && !run.engine.bend.lag);
    run.command = metronome_publish(run.command, &run.command.settings, 1);
    bend_feed(&run, &phase, 110, 110, 0, 85, 1, 0);
    assert(practice_poll(&run, 46).bend.base_decihz == 1100);
    MetronomeSettings stop = run.command.settings;
    stop.config &= ~METRONOME_ENABLED;
    run.command = metronome_publish(run.command, &stop, 0);
    bend_feed(&run, &phase, 110, 110, 0, 1, 1, 0);
    assert(practice_poll(&run, 47).state == METRONOME_IDLE && !run.engine.bend.data.base_decihz);
}

static void test_bend_wire(void)
{
    PracticeRun run = practice_start(METRONOME_ANALYSIS_BENDS);
    uint8_t request[METRONOME_REQUEST_BYTES], reply[METRONOME_REPLY_BYTES], restart;
    uint16_t token;
    MetronomeSettings decoded;
    metronome_encode_request(request, &run.command.settings, 1, 50);
    assert(metronome_decode_request(request, &decoded, &restart, &token));
    assert(decoded.analysis == METRONOME_ANALYSIS_BENDS && token == 50 && restart);
    request[16] = 3;
    assert(!metronome_decode_request(request, &decoded, &restart, &token));
    request[16] = METRONOME_WIRE_VERSION;
    request[20] = METRONOME_ANALYSIS_PALM + 1;
    assert(!metronome_decode_request(request, &decoded, &restart, &token));

    double phase = 0;
    bend_feed(&run, &phase, 220, 220, 0, 85, 1, 0);
    MetronomeTelemetry live = ack(&run.engine, &run.command), readback;
    live.bend.cents = -71;
    metronome_encode_reply(reply, 1, &live, 50);
    assert(metronome_decode_reply(reply, &run.command.settings, 50, &readback));
    assert(readback.bend.cents == -71 && readback.bend.base_decihz == live.bend.base_decihz);
    assert(!metronome_decode_reply(reply, &run.command.settings, 51, &readback));
    const uint8_t malformed[][2] = {{14, 3}, {39, 0}, {39, 6}, {39, METRONOME_BEND_SILENT},
                                    {40, 16}, {43, 15}, {44, 16}, {47, 15}, {29, 1}};
    for (unsigned int i = 0; i < sizeof(malformed) / sizeof(malformed[0]); ++i)
    {
        metronome_encode_reply(reply, 1, &live, 50);
        reply[malformed[i][0]] = malformed[i][1];
        assert(!metronome_decode_reply(reply, &run.command.settings, 50, &readback));
    }
    live.bend.base_decihz = 0;
    assert(!metronome_valid_telemetry(&run.command.settings, &live));
    live.bend.cents = 0;
    live.bend.status = METRONOME_BEND_CAPTURING;
    assert(metronome_valid_telemetry(&run.command.settings, &live));
    decoded = run.command.settings;
    decoded.analysis = METRONOME_ANALYSIS_NONE;
    assert(!metronome_valid_telemetry(&decoded, &live));
}

/* Mimic the foreground Stop boundary: take the last completed audio
 * snapshot, publish before replying, and keep the result for a retry. */
static MetronomeTelemetry stats_stop(PracticeRun *run, MetronomeTelemetry cached, uint16_t token)
{
    const MetronomeSnapshot snapshot = metronome_snapshot(&run->engine);
    MetronomeSettings stop = run->command.settings;
    stop.config &= ~METRONOME_ENABLED;
    MetronomeTelemetry final = metronome_stop_telemetry(&snapshot, &run->command, &stop, &cached);
    run->command = metronome_publish(run->command, &stop, 0);
    uint8_t wire[METRONOME_REPLY_BYTES];
    metronome_encode_reply(wire, 1, &final, token);
    assert(metronome_decode_reply(wire, &stop, token, &final));
    return final;
}

static void test_statistics_clock(void)
{
    PracticeStatistics stats = {0};
    PracticeRun run = {0};
    MetronomeSettings settings = {.config = metronome_pack_config(120, 0, 1, 0, 0, 1)};
    for (uint32_t id = 1; id <= 4; ++id)
    {
        settings.take_id = id;
        run.command = metronome_publish(run.command, &settings, 1);
        practice_stats_begin(&stats, id, settings.analysis);
        /* No run poll seen by the MCU; each take is only 0.25 seconds. */
        play_muted(&run.engine, &run.command, METRONOME_SAMPLE_RATE / 4u);
        const MetronomeTelemetry final = stats_stop(&run, metronome_no_telemetry(0), 1);
        assert(final.take.state == METRONOME_TAKE_CLOSED && final.take.frames == METRONOME_SAMPLE_RATE / 4u);
        int32_t out[2] = {0};
        metronome_mix(&run.engine, &run.command, out, 1, 0);
        assert(out[0] == 0 && out[1] == 0 && !run.engine.lease_samples);
        /* First reply lost; retry after the DSP has consumed Stop. */
        const MetronomeTelemetry retry = stats_stop(&run, final, 2);
        assert(retry.take.state == final.take.state && retry.take.frames == final.take.frames);
        practice_stats_receive(&stats, id, &retry, 200);
        practice_stats_receive(&stats, id, &retry, 200);
    }
    assert(stats.summary.frames == METRONOME_SAMPLE_RATE && !stats.summary.bars && !stats.summary.partial);

    const uint32_t bar = METRONOME_SAMPLE_RATE * 2u; /* 120 BPM, 4/4. */
    settings.take_id++;
    settings.training.lead_in = 1;
    settings.training.duration_minutes = 1;
    run.command = metronome_publish(run.command, &settings, 1);
    practice_stats_begin(&stats, settings.take_id, settings.analysis);
    MetronomeTelemetry live = play_muted(&run.engine, &run.command, bar);
    assert(live.state == METRONOME_LEAD_IN && !live.take.frames && !live.take.bars);
    live = play_muted(&run.engine, &run.command, 1);
    assert(live.state == METRONOME_PRACTICE && live.take.frames == 1 && !live.take.bars);
    practice_stats_receive(&stats, settings.take_id, &live, 200);
    live = play_muted(&run.engine, &run.command, 30u * bar - 1u);
    assert(live.state == METRONOME_COMPLETE && live.take.state == METRONOME_TAKE_COMPLETE);
    assert(live.take.frames == 30u * bar && live.take.bars == 30u); /* No next downbeat needed. */
    /* The completion poll was lost; Back/Stop still confirms it. */
    const MetronomeTelemetry completed = stats_stop(&run, metronome_no_telemetry(0), 3);
    assert(completed.take.state == METRONOME_TAKE_COMPLETE);
    practice_stats_receive(&stats, settings.take_id, &completed, 200);
    practice_stats_receive(&stats, settings.take_id, &live, 200);
    assert(stats.summary.frames == METRONOME_SAMPLE_RATE + 30u * bar && stats.summary.bars == 30u);

    settings.take_id++;
    settings.training = (MetronomeTraining){0};
    settings.pattern.mode = METRONOME_PATTERN_SILENT_CLICK;
    run.command = metronome_publish(run.command, &settings, 1);
    live = play_muted(&run.engine, &run.command, 5u * bar - 1u);
    assert(live.cycle_step == 5 && live.take.bars == 4 && live.take.frames == 5u * bar - 1u);
    live = play_muted(&run.engine, &run.command, 1);
    assert(live.cycle_step == 5 && live.take.bars == 5 && live.take.frames == 5u * bar);
    settings.take_id++;
    settings.pattern = (MetronomePattern){.mode = METRONOME_PATTERN_BURSTS, .burst_index = 1, .rest_index = 1};
    run.command = metronome_publish(run.command, &settings, 1);
    live = play_muted(&run.engine, &run.command, 2u * bar);
    assert(!metronome_pattern_audible(&settings.pattern, live.cycle_step));
    assert(live.take.bars == 2 && live.take.frames == 2u * bar);

    settings.take_id++;
    settings.pattern = (MetronomePattern){0};
    settings.analysis = METRONOME_ANALYSIS_BENDS;
    run.command = metronome_publish(run.command, &settings, 1);
    live = play_muted(&run.engine, &run.command, 2u * bar);
    assert(!live.take.bars && live.take.frames == 2u * bar);
}

static void test_statistics_results(void)
{
    PracticeStatistics stats = {0};
    PracticeRun run = practice_start(METRONOME_ANALYSIS_PICKING);
    practice_stats_begin(&stats, 0, METRONOME_ANALYSIS_PICKING);
    const uint32_t tick = expected_onset(1, 137u * 2u);
    practice_until(&run, tick);
    practice_feed(&run, 600, 400000, 1);
    const MetronomeTelemetry first = practice_poll(&run, 1);
    assert(first.analysis.hits == 1);
    practice_stats_receive(&stats, 0, &first, 200);
    practice_stats_receive(&stats, 0, &first, 200);
    assert(stats.summary.frames == first.take.frames && !stats.summary.picking_valid);
    /* No response delivered for two renewals; final counters are absolute. */
    practice_until(&run, expected_onset(2, 137u * 2u) + 3600u);
    (void)practice_poll(&run, 2);
    practice_feed(&run, 600, 400000, 1);
    const MetronomeTelemetry later = practice_poll(&run, 3);
    practice_stats_receive(&stats, 99, &later, 200); /* Wrong take. */
    assert(stats.summary.frames == first.take.frames);
    const MetronomeTelemetry final = stats_stop(&run, metronome_no_telemetry(0), 4);
    practice_stats_receive(&stats, 0, &final, 200);
    practice_stats_receive(&stats, 0, &first, 200);
    assert(stats.summary.frames == run.frame && stats.summary.picking_valid);
    assert(stats.summary.hits == 1 && stats.summary.missed == 1 && stats.summary.extra == 1);

    MetronomeSettings settings = run.command.settings;
    settings.config |= METRONOME_ENABLED;
    settings.take_id = 1;
    run.command = metronome_publish(run.command, &settings, 1);
    practice_stats_begin(&stats, 1, settings.analysis);
    const uint64_t before = stats.summary.frames;
    practice_feed(&run, FRAMES, 0, 0);
    const MetronomeTelemetry empty = stats_stop(&run, metronome_no_telemetry(0), 5);
    practice_stats_receive(&stats, 1, &empty, 200);
    assert(stats.summary.frames == before + FRAMES && stats.summary.hits == 1);

    settings.take_id = 2;
    run.command = metronome_publish(run.command, &settings, 1);
    practice_stats_begin(&stats, 2, settings.analysis);
    practice_feed(&run, FRAMES * 2u, 0, 0);
    const MetronomeTelemetry confirmed = practice_poll(&run, 6);
    practice_stats_receive(&stats, 2, &confirmed, 200);
    practice_stats_receive(&stats, 0, &first, 200); /* Old take. */
    /* Simulate an older prefix of the same take, and ignore it as well. */
    MetronomeTelemetry older = confirmed;
    older.take.frames = FRAMES;
    practice_stats_receive(&stats, 2, &older, 200);
    practice_feed(&run, LEASE_FRAMES, 0, 0);
    const MetronomeTelemetry expired = stats_stop(&run, metronome_no_telemetry(0), 7);
    assert(expired.take.state == METRONOME_TAKE_EXPIRED);
    practice_stats_receive(&stats, 2, &expired, 200);
    assert(stats.summary.frames == before + 3u * FRAMES && stats.summary.partial && stats.summary.hits == 1);

    run = practice_start(METRONOME_ANALYSIS_BENDS);
    practice_stats_begin(&stats, 3, METRONOME_ANALYSIS_BENDS);
    const MetronomeSettings preserved = settings;
    MetronomeTelemetry bend = stats_stop(&run, metronome_no_telemetry(0), 8);
    assert(bend.take.state == METRONOME_TAKE_CLOSED && !bend.take.frames); /* Start had not reached audio. */
    practice_stats_receive(&stats, 3, &bend, 200);
    assert(!stats.summary.bend_target);
    run = practice_start(METRONOME_ANALYSIS_BENDS);
    practice_stats_begin(&stats, 4, METRONOME_ANALYSIS_BENDS);
    double phase = 0;
    bend_feed(&run, &phase, 220, 220, 0, 85, 1, 0);
    bend_feed(&run, &phase, 247, 247, 0, 65, 1, 0);
    const MetronomeTelemetry tracked = practice_poll(&run, 9);
    assert(tracked.bend.status == METRONOME_BEND_TRACKING);
    assert(metronome_bend_result(tracked.bend.cents, 200) == 0);
    bend_feed(&run, &phase, 247, 247, 0, 1, 0, 0);
    assert(practice_poll(&run, 10).bend.status == METRONOME_BEND_INVALID);
    bend = stats_stop(&run, metronome_no_telemetry(0), 11);
    assert(bend.take.state == METRONOME_TAKE_CLOSED && bend.bend.cents == tracked.bend.cents);
    practice_stats_receive(&stats, 4, &bend, 200);
    practice_stats_receive(&stats, 4, &bend, 300);
    assert(stats.summary.bend_target == 200 && stats.summary.bend_cents == tracked.bend.cents);
    run = practice_start(METRONOME_ANALYSIS_BENDS);
    practice_stats_begin(&stats, 5, METRONOME_ANALYSIS_BENDS);
    bend_feed(&run, &phase, 220, 220, 0, 1, 0, 0);
    bend = stats_stop(&run, metronome_no_telemetry(0), 12);
    assert(bend.take.state == METRONOME_TAKE_CLOSED && bend.bend.status == METRONOME_BEND_OFF);
    practice_stats_receive(&stats, 5, &bend, 300);
    assert(stats.summary.bend_target == 200);
    /* Both Stop replies lost: the received prefix survives, a late final
     * cannot repopulate the result after abandonment or reset. */
    const uint64_t confirmed_frames = stats.summary.frames;
    practice_stats_begin(&stats, 6, METRONOME_ANALYSIS_BENDS);
    const MetronomeTelemetry prefix = {.take = {FRAMES, 0, METRONOME_TAKE_ACTIVE}};
    practice_stats_receive(&stats, 6, &prefix, 300);
    practice_stats_abandon(&stats);
    practice_stats_receive(&stats, 6, &bend, 300);
    assert(stats.summary.frames == confirmed_frames + FRAMES && stats.summary.bend_target == 200);
    practice_stats_reset(&stats);
    practice_stats_receive(&stats, 5, &bend, 300);
    assert(!stats.open && !stats.summary.frames && !stats.summary.bars && !stats.summary.partial);
    assert(!stats.summary.picking_valid && !stats.summary.bend_target);
    assert(metronome_same_settings(&settings, &preserved));
}

static void test_statistics_wire(void)
{
    const MetronomeSettings settings = {.config = metronome_pack_config(137, 1, 1, 1, 0, 1),
                                        .take_id = UINT32_MAX};
    uint8_t request[METRONOME_REQUEST_BYTES], wire[METRONOME_REPLY_BYTES], restart;
    uint16_t token;
    MetronomeSettings decoded;
    metronome_encode_request(request, &settings, 1, 15);
    assert(metronome_decode_request(request, &decoded, &restart, &token));
    assert(restart && token == 15 && metronome_same_settings(&settings, &decoded));
    assert(request[21] == 0x7f && request[25] == 0x0f);
    request[25] = 0x10;
    assert(!metronome_decode_request(request, &decoded, &restart, &token));
    request[25] = 0x0f;
    request[16] = 4;
    assert(!metronome_decode_request(request, &decoded, &restart, &token));
    const MetronomeTelemetry data = {.position = 0, .bpm = 137, .state = METRONOME_PRACTICE,
                                    .take = {UINT64_MAX, UINT32_MAX, METRONOME_TAKE_ACTIVE}};
    MetronomeTelemetry readback;
    metronome_encode_reply(wire, 1, &data, 15);
    assert(metronome_decode_reply(wire, &settings, 15, &readback));
    assert(readback.take.frames == UINT64_MAX && readback.take.bars == UINT32_MAX);
    const uint8_t malformed[][2] = {{14, 4}, {48, METRONOME_TAKE_CLOSED}, {48, METRONOME_TAKE_NONE},
                                    {48, 0x7f}, {49, 0x80}, {58, 2}, {63, 0x10}};
    for (unsigned int i = 0; i < sizeof(malformed) / sizeof(*malformed); ++i)
    {
        metronome_encode_reply(wire, 1, &data, 15);
        wire[malformed[i][0]] = malformed[i][1];
        assert(!metronome_decode_reply(wire, &settings, 15, &readback));
    }
}

static void test_mode_timer_and_cue(void)
{
    const struct { uint8_t pattern, analysis, ramp; } modes[] = {
        {0, 0, 0}, {0, 0, METRONOME_RAMP_MEASURES}, {METRONOME_PATTERN_BURSTS, 0, 0},
        {0, METRONOME_ANALYSIS_PICKING, 0}, {0, 0, 0}, {METRONOME_PATTERN_SILENT_CLICK, 0, 0},
        {0, METRONOME_ANALYSIS_BENDS, 0}, {0, METRONOME_ANALYSIS_DYNAMICS, 0}
    };
    int32_t cue[(METRONOME_CUE_FRAMES + 4u) * 2u];
    const uint32_t deadline = METRONOME_MINUTE_SAMPLES;
    for (unsigned int i = 0; i < sizeof(modes) / sizeof(*modes); ++i)
    {
        PracticeRun run = {0};
        MetronomeSettings settings = {.config = metronome_pack_config(120, 0, 1, 0, 0, 1),
            .training = {.duration_minutes = 1}, .pattern = {.mode = modes[i].pattern},
            .analysis = modes[i].analysis, .take_id = i + 1u, .volume = i % METRONOME_VOLUME_COUNT};
        if (modes[i].ramp)
            settings.training = (MetronomeTraining){.mode = modes[i].ramp, .step = 3, .interval = 4, .duration_minutes = 1};
        assert(metronome_valid_request(&settings, 1));
        run.command = metronome_publish(run.command, &settings, 1);
        MetronomeTelemetry live = play_muted(&run.engine, &run.command, deadline - 2u);
        assert(live.take.frames == deadline - 2u && live.remaining_seconds == 1);
        if (modes[i].analysis == METRONOME_ANALYSIS_PICKING)
            run.engine.analysis.data.hits = 7; /* Already scored before the deadline. */
        if (modes[i].analysis == METRONOME_ANALYSIS_BENDS)
            run.engine.last_bend = (MetronomeBendTelemetry){2200, 199, METRONOME_BEND_TRACKING};
        memset(cue, 0, sizeof(cue));
        /* Cross the deadline inside a callback; the cue must start immediately
         * afterwards, not on the next poll, even in otherwise silent Bends. */
        metronome_mix(&run.engine, &run.command, cue, METRONOME_CUE_FRAMES + 4u, 0);
        assert(!run.engine.cue_left && !run.engine.lease_samples);
        live = practice_poll(&run, 12);
        assert(live.state == METRONOME_COMPLETE && live.take.frames == deadline);
        for (unsigned int frame = 2; frame < METRONOME_CUE_FRAMES + 4u; ++frame)
        {
            assert(cue[frame * 2u] == cue[frame * 2u + 1u]);
            if ((frame >= 2 + METRONOME_CUE_NOTE && frame < 2 + METRONOME_CUE_NOTE + METRONOME_CUE_GAP) ||
                frame >= 2 + METRONOME_CUE_FRAMES)
                assert(cue[frame * 2u] == 0);
        }
        assert(cue[3 * 2] != 0 && cue[(3 + METRONOME_CUE_NOTE + METRONOME_CUE_GAP) * 2u] != 0);
        if (settings.analysis == METRONOME_ANALYSIS_BENDS)
        {
            assert(!live.take.bars && live.bend.status == METRONOME_BEND_TRACKING && live.bend.cents == 199);
            assert(cue[0] == 0 && cue[2] == 0); /* No regular Bends pulse. */
        }
        const MetronomeTelemetry final = stats_stop(&run, metronome_no_telemetry(0), 13);
        assert(final.take.state == METRONOME_TAKE_COMPLETE);
        if (settings.analysis == METRONOME_ANALYSIS_PICKING)
            assert(live.analysis.hits == 7 && final.analysis.hits == 7);
        if (settings.analysis == METRONOME_ANALYSIS_BENDS)
            assert(final.bend.cents == 199);
    }
}

static void test_live_volume(void)
{
    MetronomeEngine engines[METRONOME_VOLUME_COUNT] = {0};
    int32_t out[METRONOME_VOLUME_COUNT][FRAMES * 2u] = {{0}};
    MetronomeSettings settings = {.config = metronome_pack_config(120, 0, 1, 1, 0, 1),
                                  .training.duration_minutes = 1, .take_id = 18};
    MetronomeCommand commands[METRONOME_VOLUME_COUNT];
    const MetronomeCommand start = metronome_publish((MetronomeCommand){0}, &settings, 1);
    for (unsigned int level = 0; level < METRONOME_VOLUME_COUNT; ++level)
    {
        metronome_mix(&engines[level], &start, out[level], FRAMES, 0);
        settings.volume = level;
        commands[level] = metronome_publish(start, &settings, 0);
        assert(commands[level].revision == start.revision);
        memset(out[level], 0, sizeof(out[level]));
        metronome_mix(&engines[level], &commands[level], out[level], FRAMES, 0);
        assert(engines[level].active_frames == FRAMES * 2u);
        assert(engines[level].practice_left == METRONOME_MINUTE_SAMPLES - FRAMES * 2u);
        for (unsigned int n = 0; n < FRAMES * 2u; ++n)
            assert(out[level][n] == out[0][n] * (int32_t)(1u << level));
    }
    uint8_t wire[METRONOME_REQUEST_BYTES], restart;
    uint16_t token;
    MetronomeSettings decoded;
    metronome_encode_request(wire, &settings, 0, 8);
    assert(metronome_decode_request(wire, &decoded, &restart, &token) && metronome_same_settings(&decoded, &settings));
    wire[26] = METRONOME_VOLUME_COUNT;
    assert(!metronome_decode_request(wire, &decoded, &restart, &token));
    wire[26] = 0;
    wire[16] = 6;
    assert(!metronome_decode_request(wire, &decoded, &restart, &token));

    /* A timed end is distinct from Stop/expiry. A muted cue advances and
     * cannot play late upon unmuting; an explicit Stop cancels it. */
    MetronomeEngine *engine = &engines[0];
    engine->practice_left = 1;
    memset(out[0], 0, sizeof(out[0]));
    metronome_mix(engine, &commands[0], out[0], FRAMES, 1);
    assert(engine->cue_left == METRONOME_CUE_FRAMES - (FRAMES - 1u));
    assert(memcmp(out[0], (int32_t[FRAMES * 2u]){0}, sizeof(out[0])) == 0);
    settings.config &= ~METRONOME_ENABLED;
    commands[0] = metronome_publish(commands[0], &settings, 0);
    metronome_mix(engine, &commands[0], out[0], FRAMES, 0);
    assert(!engine->cue_left && memcmp(out[0], (int32_t[FRAMES * 2u]){0}, sizeof(out[0])) == 0);
}

static void test_attack_count_in(void)
{
    const uint8_t modes[] = {METRONOME_ANALYSIS_PICKING, METRONOME_ANALYSIS_DYNAMICS};
    const uint32_t beat = METRONOME_SAMPLE_RATE / 2u, bar = 4u * beat;
    for (unsigned int i = 0; i < sizeof(modes); ++i)
    {
        PracticeRun run = {0};
        MetronomeSettings settings = {.config = metronome_pack_config(120, 0, 1, 1, 0, 1),
            .training = {.duration_minutes = 1, .lead_in = 1}, .analysis = modes[i], .volume = 4};
        uint8_t wire[METRONOME_REQUEST_BYTES], restart;
        uint16_t token;
        MetronomeSettings decoded;
        metronome_encode_request(wire, &settings, 1, 123);
        assert(metronome_decode_request(wire, &decoded, &restart, &token) && restart && token == 123);
        assert(decoded.training.lead_in == 1 && decoded.volume == 4);
        run.command = metronome_publish(run.command, &settings, 1);
        int32_t out[FRAMES * 2u] = {0};
        metronome_mix(&run.engine, &run.command, out, FRAMES, 0);
        run.frame = FRAMES;
        assert(out[4] != 0 && out[4] == out[5]); /* The preparatory click is audible. */
        practice_until(&run, beat);
        practice_feed(&run, 1300, 650000, 1); /* Ignore a strong attack during count-in. */
        practice_until(&run, bar - 17u);
        MetronomeTelemetry data = practice_poll(&run, 124);
        assert(data.state == METRONOME_LEAD_IN && data.lead_in_bar == 1 && data.remaining_seconds == 60);
        assert(!data.take.frames && !data.take.bars && !data.analysis.signal);
        assert(!run.engine.analysis.data.hits && !run.engine.analysis.data.missed && !run.engine.analysis.data.extra);
        assert(!run.engine.analysis.data.count && !run.engine.analysis.detector.background);
        const MetronomeSnapshot snapshot = metronome_snapshot(&run.engine);
        MetronomeSettings stopped = settings;
        stopped.config &= ~METRONOME_ENABLED;
        const MetronomeTelemetry empty = metronome_no_telemetry(0);
        const MetronomeTelemetry final_in_count = metronome_stop_telemetry(&snapshot, &run.command, &stopped, &empty);
        assert(final_in_count.take.state == METRONOME_TAKE_CLOSED && !final_in_count.take.frames);
        assert(metronome_valid_telemetry(&stopped, &final_in_count));

        /* One callback straddles the downbeat. Put loud input only in the
         * count-in portion to detect accidentally analysing the old PCM. */
        int32_t mixed[FRAMES * 2u] = {0}, in[FRAMES * 2u] = {0};
        for (unsigned int frame = 0; frame < 17u; ++frame)
            in[2u * frame] = 650000;
        metronome_process_block(&run.engine, &run.command, mixed, in, FRAMES, 0);
        run.frame += FRAMES;
        data = practice_poll(&run, 125);
        assert(data.state == METRONOME_PRACTICE && data.position == 0 && data.take.frames == FRAMES - 17u);
        assert(data.remaining_seconds == 60 && !data.analysis.signal);
        assert(!run.engine.analysis.detector.sum && run.engine.analysis.recovery ==
            PRACTICE_START_CELLS * PRACTICE_CELL_SAMPLES - (FRAMES - 17u));
        practice_until(&run, bar + beat);
        practice_feed(&run, 950, 650000, 1);
        data = practice_poll(&run, 126);
        assert(!data.analysis.missed && !data.analysis.extra);
        if (modes[i] == METRONOME_ANALYSIS_PICKING)
            assert(data.analysis.hits == 1 && data.analysis.timing == METRONOME_ATTACK_ON_TIME);
        else
            assert(data.analysis.count == 1 && data.analysis.levels[0]);

        settings.analysis = METRONOME_ANALYSIS_BENDS;
        assert(!metronome_valid_request(&settings, 1));
        settings.analysis = modes[i];
        settings.training.mode = METRONOME_RAMP_MEASURES;
        settings.training.step = settings.training.interval = 1;
        assert(!metronome_valid_request(&settings, 1));
    }
}

static void test_palm_mute_clock(uint8_t bpm, uint8_t subdivision, uint8_t meter, uint8_t beats,
                                 uint8_t accent, uint8_t sound, uint8_t lead, uint8_t practice_bars)
{
    const MetronomeSettings settings = {.config = metronome_pack_config(bpm, subdivision, meter, accent, sound, 1),
        .analysis = METRONOME_ANALYSIS_PALM, .training.lead_in = lead, .take_id = 1, .volume = METRONOME_VOLUME_DEFAULT};
    MetronomeSettings decoded;
    uint8_t wire[METRONOME_REQUEST_BYTES], restart;
    uint16_t token;
    metronome_encode_request(wire, &settings, 1, 11);
    assert(metronome_decode_request(wire, &decoded, &restart, &token));
    assert(restart && token == 11 && metronome_same_settings(&decoded, &settings));

    PracticeRun run = {0};
    PracticeStatistics stats = {0};
    run.command = metronome_publish(run.command, &decoded, restart);
    practice_stats_begin(&stats, decoded.take_id, decoded.analysis);
    const MetronomeTelemetry pending = practice_poll(&run, 12);
    assert(pending.state == METRONOME_PENDING && metronome_palm_step(&decoded, &pending) == METRONOME_POSITION_INVALID);
    const unsigned int speed = bpm * (subdivision + 1u), pulses_per_bar = beats * (subdivision + 1u);
    const uint32_t lead_pulses = lead * pulses_per_bar;
    const uint32_t practice_start = expected_onset(lead_pulses, speed);
    const uint32_t end = expected_onset((lead + practice_bars) * pulses_per_bar, speed);
    uint32_t onset = 0, pulse = 0, next = expected_onset(1, speed), renew = 0;
    while (run.frame < end)
    {
        int32_t out[FRAMES * 2u] = {0};
        const uint32_t remaining = end - run.frame;
        uint32_t count = remaining < FRAMES ? remaining : FRAMES;
        /* Poll on the last rendered frame before each pulse AND on its onset. */
        if (run.frame == next)
            count = 1;
        else if (next - run.frame < count)
            count = next - run.frame;
        if (run.frame >= renew)
        {
            run.command = metronome_publish(run.command, &decoded, 0);
            renew = run.frame + 21u * FRAMES;
        }
        metronome_mix(&run.engine, &run.command, out, count, 0);
        for (uint32_t j = 0; j < count; ++j)
        {
            if (run.frame + j == next)
            {
                onset = next;
                next = expected_onset(++pulse + 1u, speed);
            }
            const uint32_t age = run.frame + j - onset;
            const unsigned int tone = accent && pulse % pulses_per_bar == 0 ? BELL : sound;
            const int32_t sample = age < TICK_FRAMES ? tones[tone][2u * age] : 0;
            const int32_t tick = sample * (1 << settings.volume);
            assert(out[2u * j] == tick && out[2u * j + 1u] == tick);
        }
        run.frame += count;
        const MetronomeTelemetry live = practice_poll(&run, 13);
        const int in_count = run.frame <= practice_start;
        assert(live.state == (in_count ? METRONOME_LEAD_IN : METRONOME_PRACTICE));
        assert(live.position == pulse % pulses_per_bar && live.lead_in_bar == (in_count ? pulse / pulses_per_bar + 1u : 0));
        assert(!live.analysis.hits && !live.analysis.missed && !live.analysis.extra && !live.calibration.state);
        assert(live.take.frames == (in_count ? 0u : run.frame - practice_start));
        if (in_count)
        {
            assert(live.palm == METRONOME_PALM_NONE && !live.take.bars);
            assert(metronome_palm_step(&decoded, &live) == METRONOME_POSITION_INVALID);
        }
        else
        {
            const uint32_t practice_pulse = pulse - lead_pulses;
            assert(live.take.bars == (practice_pulse + (run.frame == next)) / pulses_per_bar);
            assert(metronome_palm_step(&decoded, &live) == practice_pulse % METRONOME_PALM_STEPS);
        }
        practice_stats_receive(&stats, decoded.take_id, &live, 200);
    }
    const MetronomeTelemetry final = stats_stop(&run, metronome_no_telemetry(0), 14);
    assert(final.position == METRONOME_POSITION_INVALID && final.take.state == METRONOME_TAKE_CLOSED);
    assert(metronome_palm_step(&decoded, &final) == METRONOME_POSITION_INVALID);
    practice_stats_receive(&stats, decoded.take_id, &final, 200);
    assert(stats.summary.frames == end - practice_start && stats.summary.bars == practice_bars && !stats.open);
    assert(!stats.summary.picking_valid && !stats.summary.bend_target && !stats.summary.partial);
}

static MetronomeTelemetry picking_calibrate(const int *offsets, unsigned int count, unsigned int dropouts,
                                            unsigned int duplicates, unsigned int not_ready_after)
{
    const MetronomeSettings settings = {.config = metronome_pack_config(METRONOME_PICK_CAL_BPM, 0, 1, 1, 0, 1),
        .analysis = METRONOME_ANALYSIS_PICKING, .calibration = METRONOME_CAL_PICKING};
    PracticeRun run = {0};
    run.command = metronome_publish(run.command, &settings, 1);
    assert(metronome_valid_request(&settings, 1));
    /* The second click is still warm-up, even if an isolated hit follows it. */
    practice_until(&run, expected_onset(1, METRONOME_PICK_CAL_BPM));
    practice_feed(&run, 900u, 240000, 1);
    for (unsigned int i = 0; i < count; ++i)
    {
        const int32_t tick = (int32_t)expected_onset(i + PRACTICE_CAL_PICK_WARMUP, METRONOME_PICK_CAL_BPM);
        if (dropouts & (1u << i))
        {
            practice_until(&run, (uint32_t)tick - 330u * METRONOME_SAMPLE_RATE / 1000u);
            practice_feed(&run, 64u, 0, 0);
        }
        practice_until(&run, (uint32_t)(tick + offsets[i] * (int32_t)METRONOME_SAMPLE_RATE / 1000));
        practice_feed(&run, 900u, 240000, 1);
        if (duplicates & (1u << i))
        {
            practice_until(&run, (uint32_t)tick + 270u * METRONOME_SAMPLE_RATE / 1000u);
            practice_feed(&run, 900u, 240000, 1);
        }
        practice_until(&run, (uint32_t)tick + 430u * METRONOME_SAMPLE_RATE / 1000u);
        const MetronomeTelemetry live = practice_poll(&run, 1);
        if (i < not_ready_after)
            assert(live.calibration.state == METRONOME_CAL_COLLECTING);
        assert(!live.take.frames && !live.take.bars && !live.analysis.hits && !live.analysis.missed && !live.analysis.extra);
    }
    const uint32_t deadline = expected_onset(PRACTICE_CAL_PICK_BEATS, METRONOME_PICK_CAL_BPM);
    practice_until(&run, deadline - 1u);
    assert(practice_poll(&run, 2).calibration.state != METRONOME_CAL_REJECTED);
    practice_until(&run, deadline);
    const MetronomeTelemetry live = practice_poll(&run, 2);
    assert(!live.take.frames && !live.take.bars);
    const MetronomeTelemetry stopped = stats_stop(&run, metronome_no_telemetry(0), 3);
    assert(stopped.take.state == METRONOME_TAKE_CLOSED && !stopped.take.frames && !stopped.take.bars);
    assert(!stopped.calibration.state && !stopped.analysis.hits && !stopped.analysis.missed && !stopped.analysis.extra);
    run.command = metronome_publish(run.command, &settings, 1);
    assert(practice_poll(&run, 4).state == METRONOME_PENDING);
    practice_feed(&run, 2000, 0, 1);
    assert(practice_poll(&run, 5).calibration.count == 0);
    return live;
}

static void test_picking_calibration(void)
{
    const int late[] = {27, -105, 72, 40, 62, 190, 50, 30, 70};
    const int early[] = {-73, -29, -50, 175, -42, -61, -70, -155, -30};
    const int uneven[] = {5, 65, -100, 120, 45, -45, -66, -22, 23};
    const int bimodal[] = {-57, 55, -58, 60, -54, 59, -58, 57, -55};
    const int out_of_range[] = {73, 72, 81, 80, 77, 73, 79, 78, 70};
    MetronomeTelemetry live = picking_calibrate(late, 9, 0, 0, 8);
    assert(live.calibration.state == METRONOME_CAL_READY && abs(live.calibration.value - 50) <= 1);
    live = picking_calibrate(early, 9, 0, 0, 8);
    assert(live.calibration.state == METRONOME_CAL_READY && abs(live.calibration.value + 50) <= 1);
    live = picking_calibrate(uneven, 9, 0, 0, 9);
    assert(live.calibration.state == METRONOME_CAL_REJECTED && !live.calibration.value && live.calibration.count == 9);
    live = picking_calibrate(bimodal, 9, 0, 0, 9);
    assert(live.calibration.state == METRONOME_CAL_REJECTED && !live.calibration.value && live.calibration.count == 9);
    live = picking_calibrate(out_of_range, 9, 0, 0, 9);
    assert(live.calibration.state == METRONOME_CAL_REJECTED && !live.calibration.value && live.calibration.count == 9);

    /* Four early far-off attacks survive in the denominator, not in the fit.
     * After 12 good buckets the fit passes; the two spoiled buckets don't vote. */
    const int recovery[] = {-155, 180, 51, 49, -120, 50, 50, 130, 53, 27, 73, 50, 48, 50, 49, 51, 50, 50};
    live = picking_calibrate(recovery, 18, 1u << 2, 1u << 3, 17);
    assert(live.calibration.state == METRONOME_CAL_READY && abs(live.calibration.value - 50) <= 1);
    live = picking_calibrate(late, 9, 1u << 2, 1u << 3, 9);
    assert(live.calibration.state == METRONOME_CAL_REJECTED && !live.calibration.value && live.calibration.count == 7);

    const MetronomeSettings settings = {.config = metronome_pack_config(METRONOME_PICK_CAL_BPM, 0, 1, 0, 0, 1),
        .analysis = METRONOME_ANALYSIS_PICKING, .calibration = METRONOME_CAL_PICKING};
    PracticeRun run = {0};
    run.command = metronome_publish(run.command, &settings, 1);
    practice_until(&run, expected_onset(PRACTICE_CAL_PICK_WARMUP, METRONOME_PICK_CAL_BPM) + 10u);
    practice_feed(&run, 800u, 200000, 1);
    practice_feed(&run, 64u, 0, 0); /* Do not accept the interrupted bucket. */
    practice_until(&run, expected_onset(PRACTICE_CAL_PICK_BEATS, METRONOME_PICK_CAL_BPM));
    live = practice_poll(&run, 6);
    assert(live.calibration.state == METRONOME_CAL_REJECTED && !live.calibration.value && !live.take.frames);
    assert(!live.calibration.count && !run.engine.calibration.hits);
    play_muted(&run.engine, &run.command, 1);
    int32_t tail[METRONOME_LEASE_SAMPLES * 2u] = {0};
    metronome_mix(&run.engine, &run.command, tail, METRONOME_LEASE_SAMPLES, 1);
    live = practice_poll(&run, 7);
    assert(live.state == METRONOME_EXPIRED && !live.calibration.state && !live.calibration.count);
}

static void test_picking_offset_only_scores(void)
{
    for (int offset = -50; offset <= 50; offset += 100)
    {
        MetronomeEngine base = {0}, aligned = {0}, guide = {0};
        MetronomeSettings settings = {.config = metronome_pack_config(72, 0, 1, 1, 2, 1),
            .analysis = METRONOME_ANALYSIS_PICKING, .training.lead_in = 1, .volume = 2};
        MetronomeCommand control = metronome_publish((MetronomeCommand){0}, &settings, 1);
        settings.picking_offset_ms = (int8_t)offset;
        MetronomeCommand corrected = metronome_publish((MetronomeCommand){0}, &settings, 1);
        settings.picking_offset_ms = 0;
        settings.training.lead_in = 0;
        settings.calibration = METRONOME_CAL_PICKING;
        MetronomeCommand calibration = metronome_publish((MetronomeCommand){0}, &settings, 1);
        const uint32_t note = (uint32_t)((int32_t)expected_onset(5, 72) + offset * 441 / 10);
        for (uint32_t frame = 0; frame < note + 600; frame += FRAMES)
        {
            int32_t in[FRAMES * 2u] = {0};
            int32_t a[FRAMES * 2u] = {0}, b[FRAMES * 2u] = {0}, c[FRAMES * 2u] = {0};
            for (unsigned int i = 0; i < FRAMES; ++i)
                if (frame + i >= note && frame + i < note + 400u)
                    in[2u * i] = ((frame + i) % 192u < 96 ? 200000 : -200000);
            if (!(frame % (FRAMES * 21u)))
            {
                control = metronome_publish(control, &control.settings, 0);
                corrected = metronome_publish(corrected, &corrected.settings, 0);
                calibration = metronome_publish(calibration, &calibration.settings, 0);
            }
            metronome_process_block(&base, &control, a, in, FRAMES, 0);
            metronome_process_block(&aligned, &corrected, b, in, FRAMES, 0);
            metronome_process_block(&guide, &calibration, c, in, FRAMES, 0);
            assert(memcmp(a, b, sizeof(a)) == 0 && memcmp(a, c, sizeof(a)) == 0);
            const MetronomeTelemetry x = ack(&base, &control), y = ack(&aligned, &corrected);
            assert(x.position == y.position && x.state == y.state && x.lead_in_bar == y.lead_in_bar);
            assert(x.take.frames == y.take.frames && x.take.bars == y.take.bars);
        }
        assert(base.analysis.data.timing == (offset < 0 ? METRONOME_ATTACK_EARLY : METRONOME_ATTACK_LATE));
        assert(!base.analysis.data.hits && aligned.analysis.data.hits == 1);
        assert(aligned.analysis.data.timing == METRONOME_ATTACK_ON_TIME);
    }
}

static void test_picking_offset_take_edges(void)
{
    const uint32_t sixty_ms = 60u * METRONOME_SAMPLE_RATE / 1000u;
    for (unsigned int play_notes = 0; play_notes <= 1; ++play_notes)
    {
        PracticeRun run = {0};
        const MetronomeSettings settings = {.config = metronome_pack_config(120, 3, 1, 0, 0, 1),
            .analysis = METRONOME_ANALYSIS_PICKING, .picking_offset_ms = -60, .training.duration_minutes = 1};
        assert(metronome_valid_request(&settings, 1));
        run.command = metronome_publish(run.command, &settings, 1);
        if (play_notes)
        {
            practice_until(&run, expected_onset(479, 480) - sixty_ms);
            practice_feed(&run, 600, 400000, 1); /* Offset applies to the last rendered pulse. */
            practice_until(&run, METRONOME_MINUTE_SAMPLES - sixty_ms);
            practice_feed(&run, 600, 400000, 1); /* Physical pulse 480 is at the excluded deadline. */
        }
        practice_until(&run, METRONOME_MINUTE_SAMPLES);
        const MetronomeTelemetry final = practice_poll(&run, 1);
        assert(final.state == METRONOME_COMPLETE && final.take.frames == METRONOME_MINUTE_SAMPLES);
        /* The launch window ended before the take; the second was primed. */
        assert(final.analysis.hits == play_notes && final.analysis.missed == 478u - play_notes);
        assert(final.analysis.extra == play_notes);
    }

    PracticeRun run = {0};
    const MetronomeSettings settings = {.config = metronome_pack_config(250, 3, 1, 0, 0, 1),
        .analysis = METRONOME_ANALYSIS_PICKING, .picking_offset_ms = 60,
        .training = {.duration_minutes = 1, .lead_in = 1}};
    assert(metronome_valid_request(&settings, 1));
    run.command = metronome_publish(run.command, &settings, 1);
    const uint32_t start = expected_onset(16, 1000), end = start + METRONOME_MINUTE_SAMPLES;
    /* Past detector priming but still inside the displaced final count-in
     * window, were it incorrectly allowed to overlap the take. */
    practice_until(&run, start + (PRACTICE_START_CELLS + 1u) * PRACTICE_CELL_SAMPLES);
    practice_feed(&run, 500, 400000, 1);
    MetronomeTelemetry live = practice_poll(&run, 2);
    assert(!live.analysis.hits && !live.analysis.missed && live.analysis.extra == 1);
    /* The shift puts the last real click's center at the excluded deadline,
     * but its window must still match attacks before the deadline. */
    practice_until(&run, end - 10u * METRONOME_SAMPLE_RATE / 1000u);
    practice_feed(&run, 350, 400000, 1);
    practice_until(&run, end);
    live = practice_poll(&run, 3);
    assert(live.state == METRONOME_COMPLETE && live.take.frames == METRONOME_MINUTE_SAMPLES);
    assert(live.analysis.hits == 1 && live.analysis.missed == 999 && live.analysis.extra == 1);
}

static PracticeRun palm_start(uint8_t stage, uint8_t muted_max, uint8_t open_min)
{
    PracticeRun run = {0};
    /* The silent reference stages must work on an alternate grid too. */
    const MetronomeSettings settings = {.config = metronome_pack_config(137, 1, 2, 0, 2, 1),
        .analysis = METRONOME_ANALYSIS_PALM, .calibration = stage, .palm_muted_max = muted_max,
        .palm_open_min = open_min};
    assert(metronome_valid_request(&settings, 1));
    run.command = metronome_publish(run.command, &settings, 1);
    return run;
}

typedef struct
{
    int amplitude;
    double decay_ms, phase;
} PalmStroke;

static double palm_pcm(PalmStroke stroke, unsigned int age)
{
    const double ms = 1000.0 * age / METRONOME_SAMPLE_RATE;
    const double phase = 6.28318530718 * 82.4 * age / METRONOME_SAMPLE_RATE + stroke.phase;
    const double brightness = stroke.amplitude < 80000 ? 0.75 : 1.0;
    const double build = ms < 0.65 ? ms / 0.65 : 1.0;
    /* Low E with asymmetric crests, a brief pick transient, and progressively
     * faster decay of upper partials. Strength also changes the spectrum. */
    return stroke.amplitude * build * exp(-ms / stroke.decay_ms) *
        (0.63 * cos(phase) + brightness * (0.38 * cos(2 * phase + 1) * exp(-ms / 85) +
         0.28 * cos(3 * phase - 0.4) * exp(-ms / 36) + 0.17 * cos(4 * phase + 0.7) * exp(-ms / 16) +
         0.11 * cos(11 * phase) * exp(-ms / 2)));
}

static void palm_audio(PracticeRun *run, uint32_t frames, PalmStroke first, unsigned int retrigger, PalmStroke second)
{
    unsigned int age = 0;
    while (frames)
    {
        int32_t in[FRAMES * 2u], out[FRAMES * 2u] = {0};
        const uint32_t count = frames > FRAMES ? FRAMES : frames;
        for (unsigned int i = 0; i < count; ++i, ++age)
        {
            const double sum = palm_pcm(first, age) + (age >= retrigger ? palm_pcm(second, age - retrigger) : 0);
            in[i * 2u] = (int32_t)sum + (int)(age * 317u % 1519u) - 759;
            in[i * 2u + 1u] = 1000000;
        }
        metronome_process_block(&run->engine, &run->command, out, in, count, 0);
        if (run->command.settings.calibration == METRONOME_CAL_PALM_MUTED ||
            run->command.settings.calibration == METRONOME_CAL_PALM_OPEN)
            for (unsigned int i = 0; i < count * 2u; ++i)
                assert(out[i] == 0); /* Reference takes have no click. */
        frames -= count;
        run->frame += count;
    }
}

static void test_picking_calibration_retriggers(void)
{
    const MetronomeSettings settings = {.config = metronome_pack_config(METRONOME_PICK_CAL_BPM, 0, 1, 1, 0, 1),
        .analysis = METRONOME_ANALYSIS_PICKING, .calibration = METRONOME_CAL_PICKING};
    const unsigned int separation = 20u * METRONOME_SAMPLE_RATE / 1000u;
    for (unsigned int doubled = 0; doubled <= 1; ++doubled)
    {
        PracticeRun run = {0};
        run.command = metronome_publish(run.command, &settings, 1);
        for (unsigned int beat = PRACTICE_CAL_PICK_WARMUP; beat < PRACTICE_CAL_PICK_BEATS; ++beat)
        {
            const unsigned int tick = expected_onset(beat, METRONOME_PICK_CAL_BPM);
            const int amplitude = beat % 2u ? 35000 : 180000;
            const double phase = 0.39 * (beat - PRACTICE_CAL_PICK_WARMUP);
            const PalmStroke first = {amplitude, 180, phase};
            const PalmStroke second = {doubled ? amplitude : 0, 160,
                phase + 6.28318530718 * 82.4 * separation / METRONOME_SAMPLE_RATE};
            practice_until(&run, tick - separation);
            /* The first stroke is still ringing when a second, distinct rise
             * arrives at the tick, inside the ordinary onset lockout. */
            palm_audio(&run, 5000u, first, separation, second);
        }
        practice_until(&run, expected_onset(PRACTICE_CAL_PICK_BEATS, METRONOME_PICK_CAL_BPM));
        const MetronomeCalibrationTelemetry result = practice_poll(&run, 1).calibration;
        if (doubled)
            assert(result.state == METRONOME_CAL_REJECTED && !result.count && !result.value);
        else /* A natural low-E attack build and harmonic crests aren't duplicates. */
            assert(result.state == METRONOME_CAL_READY && result.count == METRONOME_PICK_CAL_SAMPLES &&
                   abs(result.value + 20) <= 2);
    }
}

static void palm_note(PracticeRun *run, uint32_t frames, int amplitude, double decay_ms)
{
    palm_audio(run, frames, (PalmStroke){amplitude, decay_ms, 0.35}, frames, (PalmStroke){0});
}

static int16_t palm_reference(uint8_t stage, const double decay[METRONOME_PALM_CAL_STRIKES], uint8_t expected_state)
{
    static const int strength[] = {21500, 115000, 320000, 48000, 235000};
    PracticeRun run = palm_start(stage, 0, 0);
    for (unsigned int i = 0; i < METRONOME_PALM_CAL_STRIKES; ++i)
    {
        practice_until(&run, run.frame + 24000u);
        palm_audio(&run, 16000u, (PalmStroke){strength[i], decay[i], 0.12 + 0.17 * i}, 16000u, (PalmStroke){0});
        const MetronomeTelemetry live = practice_poll(&run, 1);
        const uint8_t last = i + 1u == METRONOME_PALM_CAL_STRIKES;
        const unsigned int progress = last ? METRONOME_PALM_CAL_SAMPLES : i ? 2u : 1u;
        assert(live.calibration.count == progress && !live.take.frames && !live.take.bars && !live.palm);
        assert(!live.analysis.hits && !live.analysis.missed && !live.analysis.extra);
        assert(live.calibration.state == (last ? expected_state : METRONOME_CAL_COLLECTING));
    }
    const int16_t value = practice_poll(&run, 2).calibration.value;
    const MetronomeTelemetry stopped = stats_stop(&run, metronome_no_telemetry(0), 3);
    assert(stopped.take.state == METRONOME_TAKE_CLOSED && !stopped.take.frames && !stopped.take.bars);
    assert(!stopped.calibration.state && !stopped.calibration.count);
    return value;
}

static void test_palm_classification(void)
{
    /* One mislabeled strike per stage is trimmed; two take away the
     * repeatable majority. Same-articulation stages must not form a pair. */
    const double muted[] = {8, 11, 9, 8, 180}, open[] = {175, 150, 140, 180, 8}, mixed[] = {8, 115, 9, 160, 11};
    const uint8_t muted_max = (uint8_t)palm_reference(METRONOME_CAL_PALM_MUTED, muted, METRONOME_CAL_READY);
    const uint8_t open_min = (uint8_t)palm_reference(METRONOME_CAL_PALM_OPEN, open, METRONOME_CAL_READY);
    assert(metronome_valid_palm_reference(muted_max, open_min));
    const uint8_t overlapping = (uint8_t)palm_reference(METRONOME_CAL_PALM_OPEN, muted, METRONOME_CAL_READY);
    assert(!metronome_valid_palm_reference(muted_max, overlapping));
    assert(!palm_reference(METRONOME_CAL_PALM_MUTED, mixed, METRONOME_CAL_REJECTED));

    PracticeRun run = palm_start(METRONOME_CAL_NONE, muted_max, open_min);
    const struct { double decay; int amplitude; uint8_t classification; } cases[] = {
        {8, 21500, METRONOME_PALM_MUTED}, {8, 300000, METRONOME_PALM_MUTED},
        {165, 21500, METRONOME_PALM_OPEN}, {165, 300000, METRONOME_PALM_OPEN},
        {28, 120000, METRONOME_PALM_UNCLASSIFIED}
    };
    for (unsigned int i = 0; i < sizeof(cases) / sizeof(*cases); ++i)
    {
        practice_until(&run, run.frame + 16000u);
        palm_note(&run, 16000, cases[i].amplitude, cases[i].decay);
        const MetronomeTelemetry live = practice_poll(&run, 1);
        assert(live.palm == cases[i].classification && !live.analysis.hits && !live.analysis.missed && !live.analysis.extra);
    }

    /* A ringing low E has high crests at different phases. Confirm that
     * isolated soft and normal notes survive the isolation guard anyway. */
    for (unsigned int i = 0; i < 16u; ++i)
    {
        practice_until(&run, run.frame + 24000u);
        palm_audio(&run, 16000u, (PalmStroke){i % 2u ? 35000 : 280000, 180, 0.39 * i}, 16000u, (PalmStroke){0});
        assert(practice_poll(&run, 2).palm == METRONOME_PALM_OPEN);
    }

    /* Same ringing first note and cell alignment, with and without a weaker
     * ~19 ms retrigger. Its raw rise clears the shared gate but not the old
     * one-cell 4/3 crest gate; the elevation persists across cells. */
    for (unsigned int doubled = 0; doubled <= 1; ++doubled)
    {
        PracticeRun subtle = palm_start(METRONOME_CAL_NONE, muted_max, open_min);
        practice_until(&subtle, 16000u);
        palm_audio(&subtle, 5500u, (PalmStroke){130000, 180, 4.9}, 850u,
                   (PalmStroke){doubled ? 85000 : 0, 160, 2.1});
        assert(practice_poll(&subtle, 1).palm == (doubled ? METRONOME_PALM_UNCLASSIFIED : METRONOME_PALM_OPEN));
    }

    const unsigned int retriggers[] = {300, 850, 1850}; /* ~7, 19, and 42 ms. */
    for (unsigned int i = 0; i < sizeof(retriggers) / sizeof(*retriggers); ++i)
    {
        practice_until(&run, run.frame + 16000u);
        /* Superimpose the second stroke on the first, before and after the
         * shared onset lockout. Later hits need not be stronger to retrigger. */
        palm_audio(&run, 5000u, (PalmStroke){180000, i == 0 ? 180 : 8, 0.35}, retriggers[i],
                   (PalmStroke){i == 0 ? 800000 : 180000, 160, 0.2});
        assert(practice_poll(&run, 2).palm == METRONOME_PALM_UNCLASSIFIED);
    }
    practice_until(&run, run.frame + 16000u);
    const unsigned int ring_retrigger = 1850u;
    const double ring_phase = 6.28318530718 * 82.4 * ring_retrigger / METRONOME_SAMPLE_RATE + 0.35;
    palm_audio(&run, 5500u, (PalmStroke){180000, 180, 0.35}, ring_retrigger, (PalmStroke){180000, 180, ring_phase});
    assert(practice_poll(&run, 3).palm == METRONOME_PALM_UNCLASSIFIED);

    practice_until(&run, run.frame + 16000u);
    palm_note(&run, 950u, 150000, 110.0);
    practice_feed(&run, 64, 0, 0);
    practice_until(&run, run.frame + 4500u);
    assert(practice_poll(&run, 4).palm == METRONOME_PALM_UNCLASSIFIED);
    palm_note(&run, 4000u, 6500, 160.0); /* Too weak for a useful ratio. */
    assert(practice_poll(&run, 5).palm == METRONOME_PALM_UNCLASSIFIED);
    practice_until(&run, run.frame + 16000u);
    palm_note(&run, 4000u, 150000, 160.0);
    assert(practice_poll(&run, 5).palm == METRONOME_PALM_OPEN);
    int32_t audio[FRAMES * 2u] = {0};
    metronome_process_block(&run.engine, &run.command, audio, audio, FRAMES, 1);
    assert(practice_poll(&run, 6).palm == METRONOME_PALM_UNCLASSIFIED);
    assert(stats_stop(&run, metronome_no_telemetry(0), 7).palm == METRONOME_PALM_NONE);

    run = palm_start(METRONOME_CAL_PALM_MUTED, 0, 0);
    practice_until(&run, run.frame + 13000u);
    palm_audio(&run, 5000u, (PalmStroke){150000, 8, 0.35}, 850u, (PalmStroke){150000, 145, 0.2});
    assert(!practice_poll(&run, 7).calibration.count);
    const uint32_t deadline = PRACTICE_CAL_PALM_SECONDS * METRONOME_SAMPLE_RATE;
    practice_until(&run, deadline - 1u);
    assert(practice_poll(&run, 8).calibration.state == METRONOME_CAL_COLLECTING);
    practice_until(&run, deadline);
    const MetronomeCalibrationTelemetry cal = practice_poll(&run, 8).calibration;
    assert(cal.state == METRONOME_CAL_REJECTED && !cal.count && !cal.value);
}

static void test_palm_raw_rise_spacing(uint16_t spacing)
{
    PracticePalm palm = {.since_rise = spacing};
    const unsigned int blocked = 20u + spacing, allowed = blocked + spacing + 1u;
    uint8_t ratio;
    for (unsigned int i = 0; i <= allowed + PRACTICE_PALM_GUARD; ++i)
    {
        /* Both fresh rises are inside the shared 49-cell onset lockout.
         * The first cancels the capture, the second is seen while idle. */
        const uint8_t rise = i == 0 || i == 20 || i == 40 || i == blocked || i == allowed;
        const PracticeEnvelope cell = {.ready = 1, .amplitude = rise ? 400u : 60u, .rise = rise};
        const uint8_t captured = practice_palm_cell(&palm, cell, spacing, &ratio);
        assert(captured == (i == allowed + PRACTICE_PALM_GUARD));
    }
}

static void test_palm_marginal_rise_requires_continuation(void)
{
    for (unsigned int sustained = 0; sustained <= 1; ++sustained)
    {
        PracticePalm palm = {.since_rise = PRACTICE_PALM_GUARD};
        uint8_t ratio;
        for (unsigned int i = 0; i <= PRACTICE_PALM_GUARD; ++i)
        {
            /* At ~19 ms the raw rise is 480 against a recent crest of 400.
             * One such cell is insufficient; the next need not be a raw
             * rise as long as it is still distinctly above the old crest. */
            uint32_t amplitude = i % 17u == 0 ? 400u : 120u;
            if (i == 26u)
                amplitude = 480u;
            if (i == 27u && sustained)
                amplitude = 450u;
            const PracticeEnvelope cell = {.ready = 1, .amplitude = amplitude, .rise = i == 0 || i == 26u};
            const uint8_t captured = practice_palm_cell(&palm, cell, PRACTICE_PALM_GUARD, &ratio);
            assert(captured == (!sustained && i == PRACTICE_PALM_GUARD));
        }
    }
}

static void test_calibration_wire(void)
{
    uint8_t request[METRONOME_REQUEST_BYTES], reply[METRONOME_REPLY_BYTES], restart;
    uint16_t token;
    MetronomeSettings decoded;
    MetronomeTelemetry readback;
    MetronomeSettings settings = {.config = metronome_pack_config(120, 2, 1, 0, 0, 1),
        .analysis = METRONOME_ANALYSIS_PICKING, .picking_offset_ms = -60};
    metronome_encode_request(request, &settings, 1, 55);
    assert(request[27] == 0 && request[28] == 4 && request[29] == 0 && request[30] == 0);
    assert(metronome_decode_request(request, &decoded, &restart, &token));
    assert(token == 55 && restart && metronome_same_settings(&settings, &decoded));
    request[16] = 7; /* A v7 frame must not silently acquire a calibration field. */
    assert(!metronome_decode_request(request, &decoded, &restart, &token));
    request[16] = 8;
    request[28] = 3;
    assert(!metronome_decode_request(request, &decoded, &restart, &token));
    request[28] = 125;
    assert(!metronome_decode_request(request, &decoded, &restart, &token));
    settings.picking_offset_ms = 60;
    metronome_encode_request(request, &settings, 1, 55);
    assert(request[28] == 124 && metronome_decode_request(request, &decoded, &restart, &token));
    assert(decoded.picking_offset_ms == 60);
    request[27] = METRONOME_CAL_PICKING;
    assert(!metronome_decode_request(request, &decoded, &restart, &token));
    request[28] = 64;
    assert(!metronome_decode_request(request, &decoded, &restart, &token)); /* Wrong grid for calibration. */

    settings = (MetronomeSettings){.config = metronome_pack_config(72, 0, 1, 0, 0, 1),
        .analysis = METRONOME_ANALYSIS_PICKING, .calibration = METRONOME_CAL_PICKING};
    metronome_encode_request(request, &settings, 1, 55);
    assert(metronome_decode_request(request, &decoded, &restart, &token));
    assert(metronome_same_settings(&settings, &decoded));
    request[11] = 1;
    assert(!metronome_decode_request(request, &decoded, &restart, &token));
    MetronomeTelemetry live = {.position = 0, .bpm = 72, .state = METRONOME_PRACTICE, .take.state = METRONOME_TAKE_ACTIVE,
        .calibration = {.value = -49, .state = METRONOME_CAL_READY, .count = METRONOME_PICK_CAL_SAMPLES}};
    metronome_encode_reply(reply, 1, &live, 55);
    assert(reply[64] == 0 && reply[65] == METRONOME_CAL_READY && reply[66] == 9 && reply[67] == 15 && reply[68] == 0);
    assert(metronome_decode_reply(reply, &settings, 55, &readback) && readback.calibration.value == -49);
    reply[14] = 7;
    assert(!metronome_decode_reply(reply, &settings, 55, &readback));
    reply[14] = 8;
    reply[66] = 8;
    assert(!metronome_decode_reply(reply, &settings, 55, &readback));
    reply[66] = 9;
    reply[16] = 1; /* No scoring data in calibration. */
    assert(!metronome_decode_reply(reply, &settings, 55, &readback));
    reply[16] = 0;
    reply[49] = 1; /* No credited frames in calibration. */
    assert(!metronome_decode_reply(reply, &settings, 55, &readback));

    live.calibration = (MetronomeCalibrationTelemetry){.state = METRONOME_CAL_COLLECTING, .count = 8};
    metronome_encode_reply(reply, 1, &live, 55);
    assert(metronome_decode_reply(reply, &settings, 55, &readback) && readback.calibration.count == 8);
    reply[66] = 9; /* Collection cannot report the quality/completion marker. */
    assert(!metronome_decode_reply(reply, &settings, 55, &readback));
    reply[65] = METRONOME_CAL_REJECTED;
    assert(metronome_decode_reply(reply, &settings, 55, &readback) && readback.calibration.count == 9);
    reply[66] = 8; /* Insufficient attacks without a new wire state. */
    assert(metronome_decode_reply(reply, &settings, 55, &readback) && readback.calibration.count == 8);

    settings = (MetronomeSettings){.config = metronome_pack_config(137, 1, 2, 0, 2, 1),
        .analysis = METRONOME_ANALYSIS_PALM, .calibration = METRONOME_CAL_PALM_OPEN};
    metronome_encode_request(request, &settings, 1, 56);
    assert(metronome_decode_request(request, &decoded, &restart, &token));
    assert(metronome_same_settings(&settings, &decoded));
    live.bpm = 137;
    live.calibration = (MetronomeCalibrationTelemetry){.value = 127, .state = METRONOME_CAL_READY, .count = 3};
    metronome_encode_reply(reply, 1, &live, 56);
    assert(reply[67] == 63 && reply[68] == 1);
    assert(metronome_decode_reply(reply, &settings, 56, &readback) && readback.calibration.value == 127);
    reply[68] = 0x80;
    assert(!metronome_decode_reply(reply, &settings, 56, &readback));

    settings.calibration = 0;
    settings.palm_muted_max = 16;
    settings.palm_open_min = 60;
    metronome_encode_request(request, &settings, 1, 57);
    assert(request[29] == 16 && request[30] == 60 && metronome_decode_request(request, &decoded, &restart, &token));
    assert(metronome_same_settings(&settings, &decoded));
    request[30] = 26; /* References are too close. */
    assert(!metronome_decode_request(request, &decoded, &restart, &token));
    request[30] = 60;
    request[20] = METRONOME_ANALYSIS_DYNAMICS; /* References are only for Palm Mute. */
    assert(!metronome_decode_request(request, &decoded, &restart, &token));
    live.calibration = (MetronomeCalibrationTelemetry){0};
    live.palm = METRONOME_PALM_OPEN;
    metronome_encode_reply(reply, 1, &live, 57);
    assert(reply[64] == METRONOME_PALM_OPEN && metronome_decode_reply(reply, &settings, 57, &readback));
    assert(readback.palm == METRONOME_PALM_OPEN);
    reply[64] = METRONOME_PALM_OPEN + 1;
    assert(!metronome_decode_reply(reply, &settings, 57, &readback));
    reply[64] = METRONOME_PALM_OPEN;
    settings.palm_muted_max = settings.palm_open_min = 0;
    assert(!metronome_decode_reply(reply, &settings, 57, &readback));
    reply[64] = METRONOME_PALM_UNCLASSIFIED;
    assert(metronome_decode_reply(reply, &settings, 57, &readback));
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
    test_training_wire();
    const unsigned int bursts[] = {4, 6, 8, 16}, rests[] = {2, 4, 8, 16};
    for (uint8_t on = 0; on < 4; ++on)
        for (uint8_t off = 0; off < 4; ++off)
            test_pattern_samples((MetronomePattern){METRONOME_PATTERN_BURSTS, on, off},
                                 1, 3, 4, bursts[on], rests[off]);
    const MetronomePattern silent = {.mode = METRONOME_PATTERN_SILENT_CLICK};
    test_pattern_samples(silent, 0, 0, 3, 4, 4);
    test_pattern_samples(silent, 1, 2, 4, 4, 4);
    test_pattern_samples(silent, 2, 3, 6, 4, 4);
    test_pattern_transport_and_wire();
    test_measure_ramp();
    test_minute_ramp();
    test_duration_and_training_expiry();
    test_dynamics();
    test_picking();
    test_picking_tolerance();
    test_picking_calibration();
    test_picking_calibration_retriggers();
    test_picking_offset_only_scores();
    test_picking_offset_take_edges();
    test_calibration_wire();
    test_palm_classification();
    test_palm_marginal_rise_requires_continuation();
    test_palm_raw_rise_spacing(PRACTICE_PALM_GUARD);
    test_palm_raw_rise_spacing(PRACTICE_PALM_CAL_SPACING);
    test_analysis_wire();
    test_bends();
    test_bend_wire();
    test_statistics_clock();
    test_statistics_results();
    test_statistics_wire();
    test_mode_timer_and_cue();
    test_live_volume();
    test_attack_count_in();
    test_palm_mute_clock(120, 3, 1, 4, 1, 0, 1, 1); /* Default. */
    test_palm_mute_clock(137, 0, 0, 3, 0, 2, 1, 5); /* 3 pulses/bar, Beep; cursor crosses downbeats. */
    test_palm_mute_clock(173, 2, 0, 3, 1, 1, 2, 3); /* 9 pulses/bar, Wood + bell, fractional count-in. */
    test_palm_mute_clock(137, 2, 2, 6, 0, 1, 0, 3); /* 18 pulses/bar, no count-in. */
    puts("metronome, practice analysis, statistics and protocol tests passed");
    return 0;
}
