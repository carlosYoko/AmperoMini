#ifndef METRONOME_CONFIG_H
#define METRONOME_CONFIG_H

#include <stdint.h>

#define ADDR_SET_METRONOME 0x30030005u
#define METRONOME_BPM_MIN 40
#define METRONOME_BPM_MAX 250
#define METRONOME_REFRESH_MS 30u
#define METRONOME_LEASE_MS 1000u
#define METRONOME_SAMPLE_RATE 44100u

/* Wire word, least-significant nibble first:
 * [15] enabled [14:13] sound [12] accent [11:10] meter [9:8] subdivision [7:0] BPM.
 * The next request byte is 1 for an explicit start (restart even if the DSP
 * never heard a previous stop), 0 for configuration changes/renewal/stop.
 */
#define METRONOME_ACCENT  0x1000u
#define METRONOME_ENABLED 0x8000u

#define METRONOME_SUBDIVISION_COUNT 4u /* quarter, eighth, triplet, sixteenth */
#define METRONOME_METER_COUNT 3u       /* 3/4, 4/4, 6/4 (quarter beats) */
#define METRONOME_VOLUME_COUNT 5u     /* 0 to +24 dB in ~6 dB steps before master. */
#define METRONOME_VOLUME_DEFAULT 2u   /* +12 dB relative to the original click. */
#define METRONOME_SOUND_COUNT 3u       /* Click, Wood, Beep */

/* The byte after ACK is the zero-based pulse within the bar, or no position yet.
 * Keep the sentinel below 0x80 like the other control payload bytes.
 */
#define METRONOME_POSITION_INVALID 0x7fu

static inline uint16_t metronome_pack_config(uint8_t bpm, uint8_t subdivision, uint8_t meter,
                                             uint8_t accent, uint8_t sound, uint8_t enabled)
{
    return (uint16_t)(bpm | ((uint32_t)subdivision << 8) | ((uint32_t)meter << 10) |
                      (accent ? METRONOME_ACCENT : 0u) | ((uint32_t)sound << 13) |
                      (enabled ? METRONOME_ENABLED : 0u));
}

static inline uint8_t metronome_bpm(uint16_t config)
{
    return (uint8_t)config;
}

static inline uint8_t metronome_subdivision(uint16_t config)
{
    return (config >> 8) & 3u;
}

static inline uint8_t metronome_meter(uint16_t config)
{
    return (config >> 10) & 3u;
}

static inline uint8_t metronome_sound(uint16_t config)
{
    return (config >> 13) & 3u;
}

static inline uint8_t metronome_beats(uint8_t meter)
{
    static const uint8_t beats[METRONOME_METER_COUNT] = {3, 4, 6};
    return beats[meter]; /* Caller has validated the setting. */
}

static inline uint8_t metronome_pulses_per_bar(uint16_t config)
{
    return metronome_beats(metronome_meter(config)) * (metronome_subdivision(config) + 1u);
}

static inline uint8_t metronome_valid_config(uint16_t config)
{
    return metronome_bpm(config) >= METRONOME_BPM_MIN && metronome_bpm(config) <= METRONOME_BPM_MAX &&
           metronome_meter(config) < METRONOME_METER_COUNT && metronome_sound(config) < METRONOME_SOUND_COUNT;
}

static inline uint8_t metronome_valid_position(uint16_t config, uint8_t position)
{
    return position == METRONOME_POSITION_INVALID ||
           ((config & METRONOME_ENABLED) && metronome_valid_config(config) &&
            position < metronome_pulses_per_bar(config));
}

enum
{
    METRONOME_RAMP_NONE,
    METRONOME_RAMP_MEASURES,
    METRONOME_RAMP_MINUTES
};

#define METRONOME_RAMP_MEASURES_MAX 16u
#define METRONOME_RAMP_MINUTES_MAX 5u
#define METRONOME_RAMP_STEP_MAX 20u
#define METRONOME_DURATION_MAX 60u /* Minutes; zero means unlimited. */
#define METRONOME_LEAD_IN_MAX 4u

typedef struct
{
    uint8_t mode;
    uint8_t interval;
    uint8_t step;
    uint8_t max_bpm; /* Zero means the device maximum. Never slows the starting tempo. */
    uint8_t duration_minutes;
    uint8_t lead_in;
} MetronomeTraining;

enum
{
    METRONOME_PATTERN_CONTINUOUS,
    METRONOME_PATTERN_BURSTS,
    METRONOME_PATTERN_SILENT_CLICK
};

#define METRONOME_BURST_OPTION_COUNT 4u
#define METRONOME_AUDIBLE_BARS 4u
#define METRONOME_SILENT_CYCLE_BARS (2u * METRONOME_AUDIBLE_BARS)

typedef struct
{
    uint8_t mode;
    uint8_t burst_index;
    uint8_t rest_index;
} MetronomePattern;

enum
{
    METRONOME_ANALYSIS_NONE,
    METRONOME_ANALYSIS_PICKING,
    METRONOME_ANALYSIS_DYNAMICS,
    METRONOME_ANALYSIS_BENDS,
    METRONOME_ANALYSIS_PALM
};

enum
{
    METRONOME_CAL_NONE,
    METRONOME_CAL_PICKING,
    METRONOME_CAL_PALM_MUTED,
    METRONOME_CAL_PALM_OPEN
};

#define METRONOME_PICK_CAL_BPM 72u
#define METRONOME_PICK_CAL_SAMPLES 9u /* Minimum clean buckets; v8 terminal count. */
#define METRONOME_PICK_OFFSET_MAX_MS 60
#define METRONOME_PALM_CAL_SAMPLES 3u /* v8 terminal count, not the raw strike count. */
#define METRONOME_PALM_CAL_STRIKES 5u
#define METRONOME_PALM_RATIO_MAX 127u
#define METRONOME_PALM_CAL_MIN_GAP 14

static inline uint8_t metronome_valid_palm_reference(uint8_t muted, uint8_t open)
{
    return open <= METRONOME_PALM_RATIO_MAX && (int)open - muted >= METRONOME_PALM_CAL_MIN_GAP;
}

typedef struct
{
    uint16_t config;
    MetronomeTraining training;
    MetronomePattern pattern;
    uint8_t analysis;
    uint32_t take_id; /* MCU keeps this constant through renewals and Stop. */
    uint8_t volume;   /* Click and completion cue level, independent of master. */
    uint8_t calibration;
    int8_t picking_offset_ms; /* Signed detected-onset delay, for matching only. */
    uint8_t palm_muted_max, palm_open_min; /* Both zero until calibrated. */
} MetronomeSettings;

static inline uint8_t metronome_burst_pulses(uint8_t index)
{
    static const uint8_t pulses[METRONOME_BURST_OPTION_COUNT] = {4, 6, 8, 16};
    return pulses[index]; /* Caller has validated the setting. */
}

static inline uint8_t metronome_rest_pulses(uint8_t index)
{
    static const uint8_t pulses[METRONOME_BURST_OPTION_COUNT] = {2, 4, 8, 16};
    return pulses[index];
}

static inline uint8_t metronome_cycle_length(const MetronomePattern *pattern)
{
    if (pattern->mode == METRONOME_PATTERN_BURSTS)
        return metronome_burst_pulses(pattern->burst_index) + metronome_rest_pulses(pattern->rest_index);
    return pattern->mode == METRONOME_PATTERN_SILENT_CLICK ? METRONOME_SILENT_CYCLE_BARS : 0;
}

static inline uint8_t metronome_pattern_audible(const MetronomePattern *pattern, uint8_t cycle_step)
{
    if (pattern->mode == METRONOME_PATTERN_BURSTS)
        return cycle_step <= metronome_burst_pulses(pattern->burst_index);
    return pattern->mode != METRONOME_PATTERN_SILENT_CLICK || cycle_step <= METRONOME_AUDIBLE_BARS;
}

enum
{
    METRONOME_IDLE,
    METRONOME_PENDING, /* The audio ISR has not acknowledged the current settings yet. */
    METRONOME_LEAD_IN,
    METRONOME_PRACTICE,
    METRONOME_COMPLETE,
    METRONOME_EXPIRED
};

enum
{
    METRONOME_ATTACK_NONE,
    METRONOME_ATTACK_EARLY,
    METRONOME_ATTACK_ON_TIME,
    METRONOME_ATTACK_LATE,
    METRONOME_ATTACK_EXTRA
};

#define METRONOME_ATTACK_HISTORY 8u
#define METRONOME_ATTACK_LEVEL_MAX 127u

typedef struct
{
    uint16_t hits;   /* On-time attacks only. */
    uint16_t missed;
    uint16_t extra;
    uint8_t timing;
    uint8_t signal;
    uint8_t count;
    uint8_t levels[METRONOME_ATTACK_HISTORY]; /* Oldest first, zero if unused. */
} MetronomeAnalysisTelemetry;

enum
{
    METRONOME_BEND_OFF,
    METRONOME_BEND_INVALID,
    METRONOME_BEND_SILENT,
    METRONOME_BEND_UNRELIABLE,
    METRONOME_BEND_CAPTURING,
    METRONOME_BEND_TRACKING
};

#define METRONOME_BEND_MIN_HZ 70u
#define METRONOME_BEND_MAX_HZ 1200u
#define METRONOME_BEND_CENTS_MAX 5000
#define METRONOME_BEND_TOLERANCE 15
#define METRONOME_BEND_DEFAULT_TARGET 200u

typedef struct
{
    uint16_t base_decihz; /* Zero until captured. Remains frozen during the attempt. */
    int16_t cents;       /* Present only in TRACKING; otherwise zero. */
    uint8_t status;
} MetronomeBendTelemetry;

static inline int metronome_bend_result(int cents, int target)
{
    return cents < target - METRONOME_BEND_TOLERANCE ? -1 : cents > target + METRONOME_BEND_TOLERANCE;
}

enum
{
    METRONOME_TAKE_NONE,
    METRONOME_TAKE_ACTIVE,
    METRONOME_TAKE_CLOSED,
    METRONOME_TAKE_COMPLETE,
    METRONOME_TAKE_EXPIRED
};

typedef struct
{
    uint64_t frames;
    uint32_t bars;
    uint8_t state;
} MetronomeTake;

enum
{
    METRONOME_PALM_NONE, /* No attack yet (or input unavailable). */
    METRONOME_PALM_UNCLASSIFIED,
    METRONOME_PALM_MUTED,
    METRONOME_PALM_OPEN
};

enum
{
    METRONOME_CAL_IDLE,
    METRONOME_CAL_COLLECTING,
    METRONOME_CAL_READY,
    METRONOME_CAL_REJECTED
};

typedef struct
{
    int16_t value; /* Ready only: signed ms, or an endpoint of a palm reference. */
    uint8_t state;
    uint8_t count; /* Saturates below completion during collection; terminal count on a quality refusal. */
} MetronomeCalibrationTelemetry;

typedef struct
{
    uint16_t remaining_seconds;
    uint8_t position;
    uint8_t state;
    uint8_t bpm;
    uint8_t lead_in_bar; /* One-based, nonzero only during lead-in. */
    uint8_t cycle_step;  /* One-based pulse (bursts) or bar (silent click); 0 if not applicable. */
    MetronomeAnalysisTelemetry analysis;
    MetronomeBendTelemetry bend;
    MetronomeTake take;
    uint8_t palm;
    MetronomeCalibrationTelemetry calibration;
} MetronomeTelemetry;

static inline uint8_t metronome_same_take(const MetronomeSettings *a, const MetronomeSettings *b)
{
    return a->config == b->config && a->training.mode == b->training.mode &&
           a->training.interval == b->training.interval && a->training.step == b->training.step &&
           a->training.max_bpm == b->training.max_bpm &&
           a->training.duration_minutes == b->training.duration_minutes && a->training.lead_in == b->training.lead_in &&
           a->pattern.mode == b->pattern.mode && a->pattern.burst_index == b->pattern.burst_index &&
           a->pattern.rest_index == b->pattern.rest_index && a->analysis == b->analysis &&
           a->take_id == b->take_id && a->calibration == b->calibration &&
           a->picking_offset_ms == b->picking_offset_ms && a->palm_muted_max == b->palm_muted_max &&
           a->palm_open_min == b->palm_open_min;
}

static inline uint8_t metronome_same_settings(const MetronomeSettings *a, const MetronomeSettings *b)
{
    return metronome_same_take(a, b) && a->volume == b->volume;
}

static inline uint8_t metronome_has_ramp_or_lead(const MetronomeTraining *training)
{
    return training->mode != METRONOME_RAMP_NONE || training->lead_in;
}

static inline uint8_t metronome_has_training(const MetronomeTraining *training)
{
    return metronome_has_ramp_or_lead(training) || training->duration_minutes;
}

static inline uint8_t metronome_valid_training(const MetronomeTraining *training)
{
    if (training->duration_minutes > METRONOME_DURATION_MAX || training->lead_in > METRONOME_LEAD_IN_MAX)
        return 0;
    if (training->mode == METRONOME_RAMP_NONE)
        return !training->interval && !training->step && !training->max_bpm;
    if (training->mode != METRONOME_RAMP_MEASURES && training->mode != METRONOME_RAMP_MINUTES)
        return 0;
    return training->interval >= 1u &&
           training->interval <= (training->mode == METRONOME_RAMP_MEASURES ?
                                  METRONOME_RAMP_MEASURES_MAX : METRONOME_RAMP_MINUTES_MAX) &&
           training->step >= 1u && training->step <= METRONOME_RAMP_STEP_MAX &&
           (!training->max_bpm || (training->max_bpm >= METRONOME_BPM_MIN && training->max_bpm <= METRONOME_BPM_MAX));
}

static inline uint8_t metronome_valid_pattern(const MetronomeSettings *settings)
{
    const MetronomePattern *pattern = &settings->pattern;
    if (pattern->mode == METRONOME_PATTERN_BURSTS)
        return !metronome_has_ramp_or_lead(&settings->training) &&
               pattern->burst_index < METRONOME_BURST_OPTION_COUNT && pattern->rest_index < METRONOME_BURST_OPTION_COUNT;
    return !pattern->burst_index && !pattern->rest_index &&
           (pattern->mode == METRONOME_PATTERN_CONTINUOUS ||
            (pattern->mode == METRONOME_PATTERN_SILENT_CLICK && !metronome_has_ramp_or_lead(&settings->training)));
}

static inline uint8_t metronome_valid_feedback_settings(const MetronomeSettings *settings)
{
    const uint8_t mode = settings->analysis, cal = settings->calibration;
    if (settings->picking_offset_ms && (mode != METRONOME_ANALYSIS_PICKING || cal ||
        settings->picking_offset_ms < -METRONOME_PICK_OFFSET_MAX_MS ||
        settings->picking_offset_ms > METRONOME_PICK_OFFSET_MAX_MS))
        return 0;
    if ((settings->palm_muted_max || settings->palm_open_min) && (mode != METRONOME_ANALYSIS_PALM || cal ||
        !metronome_valid_palm_reference(settings->palm_muted_max, settings->palm_open_min)))
        return 0;
    if (!cal)
        return 1;
    if (metronome_has_training(&settings->training))
        return 0;
    if (cal == METRONOME_CAL_PICKING)
        return mode == METRONOME_ANALYSIS_PICKING && metronome_bpm(settings->config) == METRONOME_PICK_CAL_BPM &&
               !metronome_subdivision(settings->config);
    return mode == METRONOME_ANALYSIS_PALM && (cal == METRONOME_CAL_PALM_MUTED || cal == METRONOME_CAL_PALM_OPEN);
}

static inline uint8_t metronome_valid_request(const MetronomeSettings *settings, uint8_t restart)
{
    return metronome_valid_config(settings->config) && metronome_valid_training(&settings->training) &&
           metronome_valid_pattern(settings) && settings->analysis <= METRONOME_ANALYSIS_PALM &&
           metronome_valid_feedback_settings(settings) &&
           settings->volume < METRONOME_VOLUME_COUNT &&
           (!settings->analysis || (settings->pattern.mode == METRONOME_PATTERN_CONTINUOUS &&
                                    settings->training.mode == METRONOME_RAMP_NONE &&
                                    (settings->analysis != METRONOME_ANALYSIS_BENDS || !settings->training.lead_in))) &&
           restart <= 1u && (!restart || (settings->config & METRONOME_ENABLED));
}

static inline MetronomeTelemetry metronome_no_telemetry(uint16_t config)
{
    MetronomeTelemetry empty = {.position = METRONOME_POSITION_INVALID,
        .state = (config & METRONOME_ENABLED) ? METRONOME_PENDING : METRONOME_IDLE};
    return empty;
}

static inline uint8_t metronome_valid_analysis(uint8_t mode, const MetronomeAnalysisTelemetry *data)
{
    if (mode != METRONOME_ANALYSIS_PICKING && (data->hits || data->missed || data->extra || data->timing))
        return 0;
    if (data->timing > METRONOME_ATTACK_EXTRA || data->signal > (mode != METRONOME_ANALYSIS_NONE) ||
        data->count > (mode == METRONOME_ANALYSIS_DYNAMICS ? METRONOME_ATTACK_HISTORY : 0u))
        return 0;
    for (unsigned int i = 0; i < METRONOME_ATTACK_HISTORY; ++i)
    {
        if (i < data->count ? (!data->levels[i] || data->levels[i] > METRONOME_ATTACK_LEVEL_MAX) : data->levels[i])
            return 0;
    }
    return 1;
}

static inline uint8_t metronome_valid_bend(uint8_t active, const MetronomeBendTelemetry *bend)
{
    if (!active)
        return !bend->status && !bend->base_decihz && !bend->cents;
    if (!bend->status || bend->status > METRONOME_BEND_TRACKING ||
        (bend->base_decihz && (bend->base_decihz < 10u * METRONOME_BEND_MIN_HZ ||
                               bend->base_decihz > 10u * METRONOME_BEND_MAX_HZ)))
        return 0;
    if (bend->status == METRONOME_BEND_TRACKING)
        return bend->base_decihz && bend->cents >= -METRONOME_BEND_CENTS_MAX &&
               bend->cents <= METRONOME_BEND_CENTS_MAX;
    return !bend->cents && (bend->status != METRONOME_BEND_CAPTURING || !bend->base_decihz);
}

static inline uint8_t metronome_valid_feedback(const MetronomeSettings *settings, const MetronomeTelemetry *data)
{
    const MetronomeCalibrationTelemetry *cal = &data->calibration;
    const uint8_t active = data->state == METRONOME_PRACTICE;
    if (data->palm && (!active || settings->analysis != METRONOME_ANALYSIS_PALM || settings->calibration ||
        data->palm > METRONOME_PALM_OPEN || (data->palm >= METRONOME_PALM_MUTED && !settings->palm_open_min)))
        return 0;
    if (!settings->calibration || !active)
        return !cal->state && !cal->count && !cal->value;
    const uint8_t picking = settings->calibration == METRONOME_CAL_PICKING;
    const uint8_t samples = picking ? METRONOME_PICK_CAL_SAMPLES : METRONOME_PALM_CAL_SAMPLES;
    if (cal->state == METRONOME_CAL_COLLECTING)
        return cal->count < samples && !cal->value;
    if (cal->state == METRONOME_CAL_REJECTED)
        return cal->count <= samples && !cal->value;
    return cal->state == METRONOME_CAL_READY && cal->count == samples && (picking ?
           (cal->value >= -METRONOME_PICK_OFFSET_MAX_MS && cal->value <= METRONOME_PICK_OFFSET_MAX_MS) :
           (cal->value >= 0 && cal->value <= (int)METRONOME_PALM_RATIO_MAX));
}

static inline uint8_t metronome_valid_telemetry(const MetronomeSettings *settings, const MetronomeTelemetry *data)
{
    const MetronomeTraining *training = &settings->training;
    const uint8_t enabled = (settings->config & METRONOME_ENABLED) != 0;
    const uint8_t take = data->take.state;
    const uint8_t final = take == METRONOME_TAKE_CLOSED || take == METRONOME_TAKE_COMPLETE;
    const uint8_t mode = settings->calibration || (final && settings->analysis == METRONOME_ANALYSIS_DYNAMICS) ?
        METRONOME_ANALYSIS_NONE :
        ((enabled && data->state == METRONOME_PRACTICE) || final ? settings->analysis : METRONOME_ANALYSIS_NONE);
    const uint8_t expected = data->state == METRONOME_COMPLETE ? METRONOME_TAKE_COMPLETE :
        data->state == METRONOME_EXPIRED ? METRONOME_TAKE_EXPIRED :
        (data->state == METRONOME_PRACTICE || data->state == METRONOME_LEAD_IN) ? METRONOME_TAKE_ACTIVE :
        METRONOME_TAKE_NONE;
    if (take > METRONOME_TAKE_EXPIRED || (enabled ? take != expected : take == METRONOME_TAKE_ACTIVE) ||
        ((take == METRONOME_TAKE_NONE || take == METRONOME_TAKE_EXPIRED || data->state == METRONOME_LEAD_IN) &&
          (data->take.frames || data->take.bars)) ||
        (settings->calibration && (data->take.frames || data->take.bars || take == METRONOME_TAKE_COMPLETE)) ||
        !metronome_valid_feedback(settings, data) ||
        (settings->analysis == METRONOME_ANALYSIS_BENDS && data->take.bars) ||
        (data->take.bars > data->take.frames / (METRONOME_SAMPLE_RATE * 60u * 3u / METRONOME_BPM_MAX)) ||
        !metronome_valid_analysis(mode == METRONOME_ANALYSIS_PICKING || mode == METRONOME_ANALYSIS_DYNAMICS ?
                                  mode : METRONOME_ANALYSIS_NONE,
                                  &data->analysis) ||
        !metronome_valid_bend(mode == METRONOME_ANALYSIS_BENDS && (!final || data->bend.status), &data->bend) ||
        (final && (data->analysis.signal || (data->bend.status && data->bend.status != METRONOME_BEND_TRACKING))))
        return 0;
    if (!(settings->config & METRONOME_ENABLED) || data->state == METRONOME_PENDING)
    {
        return data->state == metronome_no_telemetry(settings->config).state &&
               data->position == METRONOME_POSITION_INVALID && !data->bpm &&
               !data->lead_in_bar && !data->remaining_seconds && !data->cycle_step;
    }
    if (data->bpm < METRONOME_BPM_MIN || data->bpm > METRONOME_BPM_MAX ||
        data->remaining_seconds > 60u * METRONOME_DURATION_MAX)
        return 0;

    /* Terminal telemetry can refer to the end of a run whose settings were
     * edited while the completion/expiry was on its way back to the MCU. */
    if (data->state == METRONOME_COMPLETE || data->state == METRONOME_EXPIRED)
        return data->position == METRONOME_POSITION_INVALID && !data->lead_in_bar && !data->remaining_seconds &&
               !data->cycle_step;

    const uint8_t cycle_length = metronome_cycle_length(&settings->pattern);
    if (data->cycle_step > cycle_length || (cycle_length && !data->cycle_step))
        return 0;

    if (!metronome_valid_position(settings->config, data->position) ||
        data->position == METRONOME_POSITION_INVALID || data->remaining_seconds > 60u * training->duration_minutes)
        return 0;
    if (data->state == METRONOME_LEAD_IN)
        return data->lead_in_bar >= 1u && data->lead_in_bar <= training->lead_in &&
               data->bpm == metronome_bpm(settings->config) &&
               data->remaining_seconds == 60u * training->duration_minutes;
    const uint8_t base = metronome_bpm(settings->config);
    uint8_t cap = training->max_bpm ? training->max_bpm : METRONOME_BPM_MAX;
    if (training->mode == METRONOME_RAMP_NONE || cap < base)
        cap = base;
    return data->state == METRONOME_PRACTICE && !data->lead_in_bar &&
           data->bpm >= base && data->bpm <= cap &&
           (!training->duration_minutes || data->remaining_seconds > 0);
}

/* Payloads start after the existing 17-byte SPI header. Both sides use these
 * helpers so the 96-byte envelope and its checksum remain unchanged. */
#define METRONOME_WIRE_VERSION 8u
#define METRONOME_REQUEST_BYTES 31u
#define METRONOME_REPLY_BYTES 69u
#define METRONOME_OFFSET_WIRE_BIAS 64
#define METRONOME_BEND_WIRE_BIAS 8192 /* Signed cents, offset binary; zero cents = 8192. */

static inline void metronome_write_nibbles(volatile uint8_t *wire, unsigned int count, uint16_t value)
{
    for (unsigned int i = 0; i < count; ++i)
    {
        wire[i] = (uint8_t)(value & 0x0fu);
        value >>= 4;
    }
}

static inline uint8_t metronome_read_nibbles(const volatile uint8_t *wire, unsigned int count, uint16_t *value)
{
    *value = 0;
    for (unsigned int i = 0; i < count; ++i)
    {
        uint8_t nibble = wire[i];
        if (nibble > 0x0fu)
            return 0;
        *value |= (uint16_t)((uint16_t)nibble << (4u * i));
    }
    return 1;
}

/* Base 128, low group first; all payload bytes remain MIDI-safe. */
static inline void metronome_write_groups(volatile uint8_t *wire, unsigned int count, uint64_t value)
{
    for (unsigned int i = 0; i < count; ++i)
    {
        wire[i] = (uint8_t)(value & 0x7fu);
        value >>= 7;
    }
}

static inline uint8_t metronome_read_groups(const volatile uint8_t *wire, unsigned int count,
                                            uint64_t max, uint64_t *value)
{
    *value = 0;
    for (unsigned int i = count; i > 0; --i)
    {
        uint8_t group = wire[i - 1];
        if (group > 0x7fu || *value > (max >> 7) || (*value == (max >> 7) && group > (max & 0x7fu)))
            return 0;
        *value = (*value << 7) | group;
    }
    return 1;
}

static inline void metronome_encode_request(volatile uint8_t *wire, const MetronomeSettings *settings,
                                           uint8_t restart, uint16_t token)
{
    metronome_write_nibbles(wire, 4, settings->config);
    wire[4] = restart;
    wire[5] = settings->training.mode;
    wire[6] = settings->training.interval;
    wire[7] = settings->training.step;
    metronome_write_nibbles(wire + 8, 2, settings->training.max_bpm);
    wire[10] = settings->training.duration_minutes;
    wire[11] = settings->training.lead_in;
    metronome_write_nibbles(wire + 12, 4, token);
    wire[16] = METRONOME_WIRE_VERSION;
    wire[17] = settings->pattern.mode;
    wire[18] = settings->pattern.burst_index;
    wire[19] = settings->pattern.rest_index;
    wire[20] = settings->analysis;
    metronome_write_groups(wire + 21, 5, settings->take_id);
    wire[26] = settings->volume;
    wire[27] = settings->calibration;
    wire[28] = (uint8_t)(METRONOME_OFFSET_WIRE_BIAS + settings->picking_offset_ms);
    wire[29] = settings->palm_muted_max;
    wire[30] = settings->palm_open_min;
}

static inline uint8_t metronome_decode_request(const volatile uint8_t *wire, MetronomeSettings *settings,
                                              uint8_t *restart, uint16_t *token)
{
    uint16_t max_bpm;
    uint64_t take_id;
    if (wire[16] != METRONOME_WIRE_VERSION || !metronome_read_nibbles(wire, 4, &settings->config) ||
        !metronome_read_nibbles(wire + 8, 2, &max_bpm) || !metronome_read_nibbles(wire + 12, 4, token) ||
        !metronome_read_groups(wire + 21, 5, UINT32_MAX, &take_id))
        return 0;
    *restart = wire[4];
    settings->training.mode = wire[5];
    settings->training.interval = wire[6];
    settings->training.step = wire[7];
    settings->training.max_bpm = (uint8_t)max_bpm;
    settings->training.duration_minutes = wire[10];
    settings->training.lead_in = wire[11];
    settings->pattern.mode = wire[17];
    settings->pattern.burst_index = wire[18];
    settings->pattern.rest_index = wire[19];
    settings->analysis = wire[20];
    settings->take_id = (uint32_t)take_id;
    settings->volume = wire[26];
    settings->calibration = wire[27];
    const uint8_t offset = wire[28];
    if (offset < METRONOME_OFFSET_WIRE_BIAS - METRONOME_PICK_OFFSET_MAX_MS ||
        offset > METRONOME_OFFSET_WIRE_BIAS + METRONOME_PICK_OFFSET_MAX_MS)
        return 0;
    settings->picking_offset_ms = (int8_t)((int)offset - METRONOME_OFFSET_WIRE_BIAS);
    settings->palm_muted_max = wire[29];
    settings->palm_open_min = wire[30];
    return metronome_valid_request(settings, *restart);
}

static inline void metronome_encode_reply(volatile uint8_t *wire, uint8_t ack,
                                         const MetronomeTelemetry *data, uint16_t token)
{
    wire[0] = ack;
    wire[1] = data->position;
    wire[2] = data->state;
    metronome_write_nibbles(wire + 3, 2, data->bpm);
    wire[5] = data->lead_in_bar;
    metronome_write_nibbles(wire + 6, 4, data->remaining_seconds);
    metronome_write_nibbles(wire + 10, 4, token);
    wire[14] = METRONOME_WIRE_VERSION;
    wire[15] = data->cycle_step;
    metronome_write_nibbles(wire + 16, 4, data->analysis.hits);
    metronome_write_nibbles(wire + 20, 4, data->analysis.missed);
    metronome_write_nibbles(wire + 24, 4, data->analysis.extra);
    wire[28] = data->analysis.timing;
    wire[29] = data->analysis.signal;
    wire[30] = data->analysis.count;
    for (unsigned int i = 0; i < METRONOME_ATTACK_HISTORY; ++i)
        wire[31 + i] = data->analysis.levels[i];
    wire[39] = data->bend.status;
    metronome_write_nibbles(wire + 40, 4, data->bend.base_decihz);
    metronome_write_nibbles(wire + 44, 4, (uint16_t)(METRONOME_BEND_WIRE_BIAS + data->bend.cents));
    wire[48] = data->take.state;
    metronome_write_groups(wire + 49, 10, data->take.frames);
    metronome_write_groups(wire + 59, 5, data->take.bars);
    wire[64] = data->palm;
    wire[65] = data->calibration.state;
    wire[66] = data->calibration.count;
    metronome_write_groups(wire + 67, 2, (uint16_t)(METRONOME_OFFSET_WIRE_BIAS + data->calibration.value));
}

static inline uint8_t metronome_decode_reply(const volatile uint8_t *wire, const MetronomeSettings *settings,
                                            uint16_t token, MetronomeTelemetry *data)
{
    uint16_t bpm, echoed_token;
    if (wire[0] != 1u || wire[14] != METRONOME_WIRE_VERSION ||
        !metronome_read_nibbles(wire + 10, 4, &echoed_token) || echoed_token != token ||
        !metronome_read_nibbles(wire + 3, 2, &bpm) || !metronome_read_nibbles(wire + 6, 4, &data->remaining_seconds))
        return 0;
    data->bpm = (uint8_t)bpm;
    data->position = wire[1];
    data->state = wire[2];
    data->lead_in_bar = wire[5];
    data->cycle_step = wire[15];
    if (!metronome_read_nibbles(wire + 16, 4, &data->analysis.hits) ||
        !metronome_read_nibbles(wire + 20, 4, &data->analysis.missed) ||
        !metronome_read_nibbles(wire + 24, 4, &data->analysis.extra))
        return 0;
    data->analysis.timing = wire[28];
    data->analysis.signal = wire[29];
    data->analysis.count = wire[30];
    for (unsigned int i = 0; i < METRONOME_ATTACK_HISTORY; ++i)
        data->analysis.levels[i] = wire[31 + i];
    uint16_t cents;
    data->bend.status = wire[39];
    if (!metronome_read_nibbles(wire + 40, 4, &data->bend.base_decihz) ||
        !metronome_read_nibbles(wire + 44, 4, &cents) ||
        cents < METRONOME_BEND_WIRE_BIAS - METRONOME_BEND_CENTS_MAX ||
        cents > METRONOME_BEND_WIRE_BIAS + METRONOME_BEND_CENTS_MAX)
        return 0;
    data->bend.cents = (int16_t)((int)cents - METRONOME_BEND_WIRE_BIAS);
    uint64_t bars;
    data->take.state = wire[48];
    if (!metronome_read_groups(wire + 49, 10, UINT64_MAX, &data->take.frames) ||
        !metronome_read_groups(wire + 59, 5, UINT32_MAX, &bars))
        return 0;
    data->take.bars = (uint32_t)bars;
    data->palm = wire[64];
    data->calibration.state = wire[65];
    data->calibration.count = wire[66];
    uint64_t value;
    if (!metronome_read_groups(wire + 67, 2, METRONOME_OFFSET_WIRE_BIAS + METRONOME_PALM_RATIO_MAX, &value) ||
        value < METRONOME_OFFSET_WIRE_BIAS - METRONOME_PICK_OFFSET_MAX_MS)
        return 0;
    data->calibration.value = (int16_t)((int)value - METRONOME_OFFSET_WIRE_BIAS);
    return metronome_valid_telemetry(settings, data);
}

#endif
