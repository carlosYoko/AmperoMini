#ifndef METRONOME_CONFIG_H
#define METRONOME_CONFIG_H

#include <stdint.h>

#define ADDR_SET_METRONOME 0x30030005u
#define METRONOME_BPM_MIN 40
#define METRONOME_BPM_MAX 250
#define METRONOME_REFRESH_MS 250u
#define METRONOME_LEASE_MS 1000u

/* Wire word, least-significant nibble first:
 * [15] enabled [14:13] sound [12] accent [11:10] meter [9:8] subdivision [7:0] BPM.
 */
#define METRONOME_ACCENT  0x1000u
#define METRONOME_ENABLED 0x8000u

#define METRONOME_SUBDIVISION_COUNT 4u /* quarter, eighth, triplet, sixteenth */
#define METRONOME_METER_COUNT 3u       /* 3/4, 4/4, 6/4 (quarter beats) */
#define METRONOME_SOUND_COUNT 3u       /* Click, Wood, Beep */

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

static inline uint8_t metronome_valid_config(uint16_t config)
{
    return metronome_bpm(config) >= METRONOME_BPM_MIN && metronome_bpm(config) <= METRONOME_BPM_MAX &&
           metronome_meter(config) < METRONOME_METER_COUNT && metronome_sound(config) < METRONOME_SOUND_COUNT;
}

#endif
