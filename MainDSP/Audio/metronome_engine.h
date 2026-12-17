#ifndef METRONOME_ENGINE_H
#define METRONOME_ENGINE_H

#include "practice_attack.h"
#include "practice_bend.h"
#include "practice_calibration.h"
#include "practice_palm.h"

#define METRONOME_MINUTE_SAMPLES (60u * METRONOME_SAMPLE_RATE)
#define METRONOME_LEASE_SAMPLES ((METRONOME_SAMPLE_RATE * METRONOME_LEASE_MS) / 1000u)
#define METRONOME_TICK_SAMPLES 512u
#define METRONOME_CUE_NOTE (METRONOME_SAMPLE_RATE / 10u)
#define METRONOME_CUE_GAP (METRONOME_SAMPLE_RATE / 40u)
#define METRONOME_CUE_FRAMES (2u * METRONOME_CUE_NOTE + METRONOME_CUE_GAP)
#define METRONOME_PCM_LIMIT 8388500

typedef struct
{
    MetronomeSettings settings;
    uint32_t sequence; /* Every accepted packet renews the lease. */
    uint32_t revision; /* Changes even for A/B/A edits between audio blocks. */
    uint32_t start;    /* Only explicit Start can clear a terminal training state. */
} MetronomeCommand;

typedef struct
{
    uint32_t sequence;
    uint32_t revision;
    MetronomeTelemetry data;
    MetronomeBendTelemetry last_bend; /* Not live UI: keep the last valid measurement until close. */
} MetronomeSnapshot;

typedef struct
{
    MetronomeCommand command;
    uint32_t lease_samples;
    uint32_t phase;
    uint32_t practice_left;
    uint32_t timed_elapsed;
    uint32_t timed_target;
    uint32_t timed_interval;
    uint16_t increment;
    uint16_t remaining;
    uint16_t oscillator;
    uint16_t oscillator_step;
    uint16_t bell_partial;
    uint16_t cue_phase, cue_left;
    uint8_t next_pulse;
    uint8_t position;
    uint8_t pulses_per_bar;
    uint8_t cycle_step;
    uint8_t bell;
    uint8_t sound;
    uint8_t bpm;
    uint8_t cap;
    uint8_t lead_in_left;
    uint8_t measures_to_step;
    uint8_t terminal;
    PracticeAnalysis analysis;
    PracticeCalibration calibration;
    PracticePalm palm;
    PracticeBend bend;
    MetronomeBendTelemetry last_bend;
    uint64_t active_frames;
    uint32_t complete_bars;
} MetronomeEngine;

#define METRONOME_OSC_STEP(hz) (((hz) * 65536u + METRONOME_SAMPLE_RATE / 2u) / METRONOME_SAMPLE_RATE)

static inline MetronomeCommand metronome_publish(MetronomeCommand previous, const MetronomeSettings *settings,
                                                 uint8_t restart)
{
    ++previous.sequence;
    if (restart || !metronome_same_take(&previous.settings, settings))
        ++previous.revision;
    if (restart)
        ++previous.start;
    previous.settings = *settings;
    return previous;
}

/* The ISR may not have consumed the command yet. Only accept the preceding
 * sequence for an identical renewal; a different revision must never display
 * an older bar, BPM or terminal state. Unsigned subtraction tolerates rollover. */
static inline MetronomeTelemetry metronome_ack_telemetry(const MetronomeSnapshot *snapshot,
                                                         const MetronomeCommand *requested)
{
    uint16_t config = requested->settings.config;
    if (!(config & METRONOME_ENABLED) || snapshot->revision != requested->revision ||
        requested->sequence - snapshot->sequence > 1u)
        return metronome_no_telemetry(config);
    return snapshot->data;
}

/* Control runs outside the audio ISR. Capture the old snapshot and publish
 * Stop in the same IRQ-masked section: this is the last rendered active block.
 * Renewals may be in flight, but a different revision cannot close this take. */
static inline MetronomeTelemetry metronome_stop_telemetry(const MetronomeSnapshot *snapshot,
                                                          const MetronomeCommand *previous,
                                                          const MetronomeSettings *stop,
                                                          const MetronomeTelemetry *cached)
{
    MetronomeTelemetry result = metronome_no_telemetry(stop->config);
    MetronomeSettings stopped = previous->settings;
    stopped.config &= (uint16_t)~METRONOME_ENABLED;
    if (!metronome_same_take(&stopped, stop))
        return result;
    if (!(previous->settings.config & METRONOME_ENABLED))
        return *cached; /* Retry after a lost ACK, even after audio consumes Stop. */
    if (snapshot->revision != previous->revision)
    {
        /* Stop superseded a Start before it reached audio. No frames of
         * this take were rendered; do not copy any older take's result. */
        result.take.state = METRONOME_TAKE_CLOSED;
        return result;
    }
    result.take = snapshot->data.take;
    if (result.take.state == METRONOME_TAKE_ACTIVE)
    {
        result.take.state = METRONOME_TAKE_CLOSED;
        if (stopped.analysis == METRONOME_ANALYSIS_PICKING)
        {
            result.analysis = snapshot->data.analysis;
            result.analysis.signal = 0;
        }
        if (stopped.analysis == METRONOME_ANALYSIS_BENDS)
            result.bend = snapshot->last_bend;
    }
    else if (result.take.state == METRONOME_TAKE_COMPLETE)
    {
        result.analysis = snapshot->data.analysis;
        result.bend = snapshot->data.bend;
    }
    return result;
}

static inline void metronome_set_bpm(MetronomeEngine *engine, uint16_t config, uint8_t bpm)
{
    engine->bpm = bpm;
    engine->increment = bpm * (metronome_subdivision(config) + 1u);
}

static inline uint8_t metronome_uses_attacks(uint8_t mode)
{
    return mode == METRONOME_ANALYSIS_PICKING || mode == METRONOME_ANALYSIS_DYNAMICS ||
           mode == METRONOME_ANALYSIS_PALM;
}

static inline void metronome_receive(MetronomeEngine *engine, const MetronomeCommand *command)
{
    static const uint16_t steps[] = {METRONOME_OSC_STEP(1950u), METRONOME_OSC_STEP(610u), METRONOME_OSC_STEP(1190u)};
    const MetronomeTraining *training = &command->settings.training;
    uint16_t config = command->settings.config;

    if (command->sequence == engine->command.sequence)
        return;
    if (command->start != engine->command.start)
    {
        engine->terminal = 0;
        engine->cue_left = 0;
    }
    if (!(config & METRONOME_ENABLED))
        engine->cue_left = 0;
    if (!engine->lease_samples || command->revision != engine->command.revision)
    {
        const uint8_t previous = engine->command.settings.analysis;
        if (previous == METRONOME_ANALYSIS_BENDS || command->settings.analysis == METRONOME_ANALYSIS_BENDS)
        {
            practice_bend_reset(&engine->bend);
            engine->last_bend = (MetronomeBendTelemetry){0};
        }
        if (metronome_uses_attacks(previous))
            engine->analysis = (PracticeAnalysis){0};
        if (previous == METRONOME_ANALYSIS_PALM || command->settings.analysis == METRONOME_ANALYSIS_PALM)
            engine->palm = (PracticePalm){.since_rise = PRACTICE_PALM_CAL_SPACING};
        if (engine->command.settings.calibration || command->settings.calibration)
            engine->calibration = (PracticeCalibration){0};
    }

    if (!(config & METRONOME_ENABLED) || engine->terminal)
    {
        engine->lease_samples = 0;
    }
    else
    {
        if (engine->lease_samples == 0 || command->revision != engine->command.revision)
        {
            metronome_set_bpm(engine, config, metronome_bpm(config));
            engine->pulses_per_bar = metronome_pulses_per_bar(config);
            engine->phase = METRONOME_MINUTE_SAMPLES; /* Immediate downbeat on start or edit. */
            if (metronome_uses_attacks(command->settings.analysis))
                practice_prime(&engine->analysis, PRACTICE_START_CELLS);
            if (command->settings.calibration)
            {
                engine->calibration.data.state = METRONOME_CAL_COLLECTING;
                engine->calibration.left = command->settings.calibration == METRONOME_CAL_PICKING ?
                    PRACTICE_CAL_PICK_BEATS * METRONOME_MINUTE_SAMPLES / METRONOME_PICK_CAL_BPM :
                    PRACTICE_CAL_PALM_SECONDS * METRONOME_SAMPLE_RATE;
            }
            engine->next_pulse = 0;
            engine->position = METRONOME_POSITION_INVALID;
            engine->cycle_step = 0;
            engine->active_frames = 0;
            engine->complete_bars = 0;
            engine->sound = metronome_sound(config);
            engine->oscillator_step = steps[engine->sound];
            engine->lead_in_left = training->lead_in;
            engine->practice_left = training->duration_minutes * METRONOME_MINUTE_SAMPLES;
            engine->cap = training->max_bpm ? training->max_bpm : METRONOME_BPM_MAX;
            engine->measures_to_step = training->interval;
            engine->timed_interval = training->interval * METRONOME_MINUTE_SAMPLES;
            engine->timed_elapsed = 0;
            engine->timed_target = training->mode == METRONOME_RAMP_MINUTES && engine->bpm < engine->cap ?
                                   engine->timed_interval : 0;
        }
        engine->lease_samples = METRONOME_LEASE_SAMPLES;
    }
    engine->command = *command;
}

static inline void metronome_finish_measure(MetronomeEngine *engine)
{
    const MetronomeTraining *training = &engine->command.settings.training;
    uint8_t due = 0;

    if (engine->lead_in_left)
    {
        --engine->lead_in_left;
        return; /* First practice downbeat: no practice measure has finished. */
    }
    if (engine->bpm >= engine->cap)
        return;
    if (training->mode == METRONOME_RAMP_MEASURES && --engine->measures_to_step == 0)
    {
        engine->measures_to_step = training->interval;
        due = 1;
    }
    else if (engine->timed_target && engine->timed_elapsed >= engine->timed_target)
    {
        /* Anchor to elapsed practice time, not the delayed downbeat. 210
         * possible 1 BPM steps at up to 5 minutes fit in uint32_t samples. */
        engine->timed_target += engine->timed_interval;
        due = 1;
    }
    if (due)
    {
        unsigned int next = engine->bpm + training->step;
        metronome_set_bpm(engine, engine->command.settings.config, next < engine->cap ? next : engine->cap);
        if (engine->bpm == engine->cap)
            engine->timed_target = 0;
    }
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
        if (engine->next_pulse == 0 && engine->position != METRONOME_POSITION_INVALID)
            metronome_finish_measure(engine);
        engine->position = engine->next_pulse;
        const MetronomePattern *pattern = &engine->command.settings.pattern;
        /* Advance the pattern on this same sample, before deciding whether to
         * emit a tick. The clock and bar position never pause in a gap. */
        if (pattern->mode == METRONOME_PATTERN_BURSTS ||
            (pattern->mode == METRONOME_PATTERN_SILENT_CLICK && engine->position == 0))
        {
            if (engine->cycle_step == metronome_cycle_length(pattern))
                engine->cycle_step = 0;
            ++engine->cycle_step;
        }
        engine->bell = engine->position == 0 && (engine->command.settings.config & METRONOME_ACCENT);
        const uint8_t cal = engine->command.settings.calibration;
        engine->remaining = engine->command.settings.analysis != METRONOME_ANALYSIS_BENDS &&
                            (cal == METRONOME_CAL_NONE || cal == METRONOME_CAL_PICKING) &&
                            metronome_pattern_audible(pattern, engine->cycle_step) ? METRONOME_TICK_SAMPLES : 0;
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

    /* At most 128 * 512 * 4 at the reference level (~-30 dBFS). The
     * per-mode gain is applied after synthesis, with a saturating mix. */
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

/* One ascending two-note cue after a timed deadline. It is not a pulse,
 * needs no lease renewal, and never advances practice time or analysis. */
static inline void metronome_finish_cue(MetronomeEngine *engine, int32_t *stereo, uint32_t frames, uint8_t muted)
{
    const int32_t scale = 1 << engine->command.settings.volume;
    while (frames-- && engine->cue_left)
    {
        unsigned int age = METRONOME_CUE_FRAMES - engine->cue_left--;
        const uint8_t high = age >= METRONOME_CUE_NOTE + METRONOME_CUE_GAP;
        if (high)
            age -= METRONOME_CUE_NOTE + METRONOME_CUE_GAP;
        if (age < METRONOME_CUE_NOTE)
        {
            if (!age)
                engine->cue_phase = 0;
            const int32_t phase = engine->cue_phase >> 7;
            const int32_t wave = phase < 256 ? phase - 128 : 383 - phase;
            engine->cue_phase += high ? METRONOME_OSC_STEP(880u) : METRONOME_OSC_STEP(660u);
            unsigned int gain = age < METRONOME_CUE_NOTE / 2u ? age : METRONOME_CUE_NOTE - age;
            if (gain > 256u)
                gain = 256u;
            if (!muted)
            {
                const int32_t tick = wave * (int32_t)gain * scale;
                stereo[0] = metronome_mix_sample(stereo[0], tick);
                stereo[1] = metronome_mix_sample(stereo[1], tick);
            }
        }
        stereo += 2;
    }
}

static inline void metronome_process_block(MetronomeEngine *engine, const MetronomeCommand *command,
                                            int32_t *stereo, const volatile int32_t *codec_input,
                                            uint32_t frames, uint8_t muted)
{
    metronome_receive(engine, command);
    const uint32_t output_frames = frames;
    if (frames > engine->lease_samples)
        frames = engine->lease_samples;
    if (!frames)
    {
        if (engine->cue_left)
            metronome_finish_cue(engine, stereo, output_frames, muted);
        return;
    }
    engine->lease_samples -= frames;
    const MetronomeSettings *settings = &engine->command.settings;
    const uint8_t mode = settings->analysis, stage = settings->calibration;
    const int32_t scale = 1 << settings->volume;
    const uint8_t picking = mode == METRONOME_ANALYSIS_PICKING && !stage;
    const uint8_t attacks = metronome_uses_attacks(mode);
    const uint8_t rise_checks = mode == METRONOME_ANALYSIS_PALM || stage == METRONOME_CAL_PICKING;
    PracticeAnalysis *analysis = &engine->analysis;
    PracticeCalibration *cal = &engine->calibration;
    if (muted)
        codec_input = 0;
    if (mode == METRONOME_ANALYSIS_BENDS)
    {
        const uint32_t bend_frames = engine->practice_left && engine->practice_left < frames ?
                                     engine->practice_left : frames;
        practice_bend_block(&engine->bend, muted ? NULL : codec_input, bend_frames);
        if (engine->bend.data.status == METRONOME_BEND_TRACKING)
            engine->last_bend = engine->bend.data;
    }
    if (attacks && !codec_input)
    {
        /* No measurement from this block. Discard a partial peak and prime
         * the detector on resume so a sustained note isn't a new onset. */
        practice_prime(analysis, PRACTICE_REFRACTORY_CELLS);
        if (mode == METRONOME_ANALYSIS_PALM && !engine->lead_in_left)
            practice_palm_interrupt(&engine->palm);
        if (stage == METRONOME_CAL_PICKING)
            cal->pick_rises = (PracticeRise){0};
    }

    /* Phase limits are exact sample distances from the scheduled tick:
     * late uses floor(phase / increment), early uses ceil(distance / increment).
     * No divisions or separate clock per frame. Run settings require a
     * constant tempo for the analysis modes. */
    const uint32_t pulse_frames = picking ? METRONOME_MINUTE_SAMPLES / engine->increment : 0u;
    const int32_t offset_frames = settings->picking_offset_ms * (int32_t)METRONOME_SAMPLE_RATE / 1000;
    const int32_t offset_phase = offset_frames * engine->increment;
    const uint16_t palm_spacing = stage ? PRACTICE_PALM_CAL_SPACING : PRACTICE_PALM_GUARD;
    uint32_t match = (METRONOME_SAMPLE_RATE * PRACTICE_MATCH_MS) / 1000u;
    uint32_t on_time = (METRONOME_SAMPLE_RATE * PRACTICE_ON_TIME_MS) / 1000u;
    /* Keep a gap between adjacent windows at fast subdivisions, and leave
     * room for early/late feedback outside the on-time band. */
    const uint32_t match_cap = pulse_frames * 9u / 20u;
    const uint32_t on_time_cap = pulse_frames / 3u;
    if (match > match_cap)
        match = match_cap;
    if (on_time > on_time_cap)
        on_time = on_time_cap;
    const uint32_t late_end = (match + 1u) * engine->increment;
    const uint32_t late_on_end = (on_time + 1u) * engine->increment;
    const uint32_t early_start = METRONOME_MINUTE_SAMPLES - match * engine->increment;
    const uint32_t early_on_start = METRONOME_MINUTE_SAMPLES - on_time * engine->increment;
    const uint32_t window_reach = match + (uint32_t)(offset_frames < 0 ? -offset_frames : offset_frames);
    const uint32_t prior_frames = engine->active_frames < window_reach ? (uint32_t)engine->active_frames : window_reach;

    uint32_t active_frames = 0, rendered = 0;
    while (frames--)
    {
        const uint8_t first_practice_frame = attacks && engine->lead_in_left == 1 &&
            !engine->next_pulse && engine->position != METRONOME_POSITION_INVALID &&
            engine->phase >= METRONOME_MINUTE_SAMPLES;
        if (first_practice_frame)
            practice_prime(analysis, codec_input ? PRACTICE_START_CELLS : PRACTICE_REFRACTORY_CELLS);
        if (attacks && (!engine->lead_in_left || first_practice_frame) &&
            (!stage || cal->data.state == METRONOME_CAL_COLLECTING))
        {
            uint8_t onset = 0, level = 0;
            PracticeEnvelope cell = {0};
            const uint8_t valid = codec_input && !analysis->recovery;
            const uint8_t refractory = analysis->detector.refractory;
            if (codec_input)
            {
                /* Built-in guitar path uses the even/left codec slot. */
                onset = practice_detect_envelope(&analysis->detector, codec_input[0], &level,
                                                 rise_checks ? &cell : 0);
                if (analysis->recovery)
                    --analysis->recovery;
            }
            if (picking)
            {
                /* Shift only the matching windows. The clock, click, bar
                 * cursor and count-in always use the physical phase below. */
                const int32_t minute = METRONOME_MINUTE_SAMPLES;
                int32_t phase = (int32_t)engine->phase;
                if (phase >= minute)
                    phase -= minute;
                phase -= offset_phase; /* Bounded to at most one pulse at the fastest grid. */
                if (phase < 0)
                    phase += minute;
                else if (phase >= minute)
                    phase -= minute;
                uint8_t timing = METRONOME_ATTACK_NONE;
                const uint8_t early = (uint32_t)phase >= early_start;
                if (early)
                    timing = (uint32_t)phase >= early_on_start ? METRONOME_ATTACK_ON_TIME : METRONOME_ATTACK_EARLY;
                else if ((uint32_t)phase < late_end)
                    timing = (uint32_t)phase < late_on_end ? METRONOME_ATTACK_ON_TIME : METRONOME_ATTACK_LATE;
                /* Test the unshifted pulse, not its window center. Bound the
                 * frame counts before converting to phase units, including
                 * the current frame at the start but excluding the deadline. */
                const uint32_t age = prior_frames + active_frames, left = engine->practice_left;
                if (timing && (age < window_reach || (left && left <= window_reach)))
                {
                    const int32_t distance = (early ? minute : 0) - phase - offset_phase;
                    if ((age < window_reach && distance <= -(int32_t)((age + 1u) * engine->increment)) ||
                        (left && left <= window_reach && distance > (int32_t)((left - 1u) * engine->increment)))
                        timing = METRONOME_ATTACK_NONE;
                }
                practice_score(analysis, timing, valid, onset);
            }
            else if (stage == METRONOME_CAL_PICKING)
            {
                const uint8_t duplicate = valid && cell.ready && practice_cal_pick_duplicate(cal, cell, refractory);
                practice_cal_pick_frame(cal, engine->phase, METRONOME_MINUTE_SAMPLES, engine->increment,
                                        valid, onset, duplicate);
            }
            else if (mode == METRONOME_ANALYSIS_PALM)
            {
                uint8_t ratio;
                if (valid && practice_palm_cell(&engine->palm, cell, palm_spacing, &ratio))
                {
                    if (stage)
                        practice_cal_palm_add(cal, stage, ratio);
                    else
                        engine->palm.latest = practice_palm_class(ratio, settings->palm_muted_max, settings->palm_open_min);
                }
            }
            else if (valid && level)
                practice_append_level(&analysis->data, level);
            if (stage && cal->data.state == METRONOME_CAL_COLLECTING && --cal->left == 0)
                practice_cal_timeout(cal, stage);
        }
        /* Skip lead-in PCM too; if the boundary falls inside this callback
         * the detector must start at the corresponding current sample. */
        if (attacks && codec_input)
            codec_input += 2;
        int32_t tick = metronome_next_sample(engine) * scale;
        if (!muted && tick != 0)
        {
            stereo[0] = metronome_mix_sample(stereo[0], tick);
            stereo[1] = metronome_mix_sample(stereo[1], tick);
        }
        stereo += 2;
        ++rendered;
        /* The first frame at the first practice downbeat counts; lead-in
         * frames do not. The first frame at the deadline is not generated. */
        if (!engine->lead_in_left && !stage)
        {
            ++active_frames;
            /* Count on the last frame of the bar, even if Stop or the
             * duration deadline prevents the following downbeat. */
            if (mode != METRONOME_ANALYSIS_BENDS && engine->next_pulse == 0 &&
                engine->phase >= METRONOME_MINUTE_SAMPLES && engine->complete_bars != UINT32_MAX)
                ++engine->complete_bars;
            if (engine->timed_target)
                ++engine->timed_elapsed;
            if (engine->practice_left && --engine->practice_left == 0)
            {
                engine->terminal = METRONOME_COMPLETE;
                engine->lease_samples = 0;
                engine->cue_left = METRONOME_CUE_FRAMES;
                break;
            }
        }
    }
    engine->active_frames += active_frames;
    if (engine->cue_left)
        metronome_finish_cue(engine, stereo, output_frames - rendered, muted);
    if (mode == METRONOME_ANALYSIS_BENDS && !engine->lease_samples)
        practice_bend_reset(&engine->bend);
    if (attacks)
    {
        if (!engine->lease_samples)
        {
            if (engine->terminal != METRONOME_COMPLETE || mode != METRONOME_ANALYSIS_PICKING)
                engine->analysis = (PracticeAnalysis){0};
            else
                analysis->data.signal = 0;
        }
        else if (!stage && mode != METRONOME_ANALYSIS_PALM)
            analysis->data.signal = analysis->detector.signal_hold != 0;
    }
    if (!engine->lease_samples && !engine->terminal)
        engine->terminal = METRONOME_EXPIRED;
}

static inline void metronome_mix(MetronomeEngine *engine, const MetronomeCommand *command, int32_t *stereo,
                                  uint32_t frames, uint8_t muted)
{
    metronome_process_block(engine, command, stereo, 0, frames, muted);
}

/* Publish once per stereo block, after scheduling its samples. Do not expose
 * the pre-scheduled first pulse or the last pulse of a stopped/expired lease. */
static inline MetronomeSnapshot metronome_snapshot(const MetronomeEngine *engine)
{
    uint16_t config = engine->command.settings.config;
    MetronomeSnapshot snapshot = {engine->command.sequence, engine->command.revision, metronome_no_telemetry(config),
                                 engine->last_bend};
    if (config & METRONOME_ENABLED)
    {
        if (!engine->lease_samples)
        {
            snapshot.data.state = engine->terminal ? engine->terminal : METRONOME_EXPIRED;
            snapshot.data.bpm = engine->bpm;
            if (snapshot.data.state == METRONOME_COMPLETE)
            {
                snapshot.data.take = (MetronomeTake){engine->active_frames, engine->complete_bars,
                                                    METRONOME_TAKE_COMPLETE};
                if (engine->command.settings.analysis == METRONOME_ANALYSIS_PICKING)
                    snapshot.data.analysis = engine->analysis.data;
                if (engine->command.settings.analysis == METRONOME_ANALYSIS_BENDS)
                    snapshot.data.bend = engine->last_bend;
            }
            else
                snapshot.data.take.state = METRONOME_TAKE_EXPIRED;
        }
        else if (engine->position != METRONOME_POSITION_INVALID)
        {
            snapshot.data.state = engine->lead_in_left ? METRONOME_LEAD_IN : METRONOME_PRACTICE;
            snapshot.data.take = (MetronomeTake){engine->active_frames, engine->complete_bars, METRONOME_TAKE_ACTIVE};
            snapshot.data.position = engine->position;
            snapshot.data.cycle_step = engine->cycle_step;
            snapshot.data.bpm = engine->bpm;
            if (engine->command.settings.analysis == METRONOME_ANALYSIS_BENDS)
                snapshot.data.bend = engine->bend.data;
            else if (!engine->lead_in_left)
            {
                if (engine->command.settings.calibration)
                    snapshot.data.calibration = engine->calibration.data;
                else if (engine->command.settings.analysis == METRONOME_ANALYSIS_PALM)
                    snapshot.data.palm = engine->palm.latest;
                else if (metronome_uses_attacks(engine->command.settings.analysis))
                    snapshot.data.analysis = engine->analysis.data;
            }
            snapshot.data.remaining_seconds = (engine->practice_left + METRONOME_SAMPLE_RATE - 1u) /
                                              METRONOME_SAMPLE_RATE;
            if (engine->lead_in_left)
                snapshot.data.lead_in_bar = engine->command.settings.training.lead_in - engine->lead_in_left + 1u;
        }
    }
    return snapshot;
}

#endif
