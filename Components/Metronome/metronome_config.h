#ifndef METRONOME_CONFIG_H
#define METRONOME_CONFIG_H

#include <stdint.h>

#define ADDR_SET_METRONOME 0x30030005u
#define METRONOME_BPM_MIN 40
#define METRONOME_BPM_MAX 250
#define METRONOME_REFRESH_MS 30u
#define METRONOME_LEASE_MS 1000u

/* Wire word, least-significant nibble first:
 * [15] enabled [14:13] sound [12] accent [11:10] meter [9:8] subdivision [7:0] BPM.
 * The next request byte is 1 for an explicit start (restart even if the DSP
 * never heard a previous stop), 0 for configuration changes/renewal/stop.
 */
#define METRONOME_ACCENT  0x1000u
#define METRONOME_ENABLED 0x8000u

#define METRONOME_SUBDIVISION_COUNT 4u /* quarter, eighth, triplet, sixteenth */
#define METRONOME_METER_COUNT 3u       /* 3/4, 4/4, 6/4 (quarter beats) */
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

#endif
