# Metronome

Open **Global → Metronome**. The metronome starts off. The power-on settings are **120 BPM**, **Quarter**, **4/4**, **Click**, and **Accent On**.

| Control | Action |
| --- | --- |
| **−10 / −1 / +1 / +10** | Change tempo from 40 to 250 BPM. BPM always refers to quarter notes. |
| **Note** | Cycle through Quarter, Eighth, Triplet, and Sixteenth (1, 2, 3, or 4 clicks per beat). |
| **Meter** | Cycle through 3/4, 4/4, and 6/4. The 6/4 bar has six quarter-note beats. |
| **Sound** | Cycle through Click, Wood, and Beep. |
| **Accent** | Turn the stronger click on the first beat of each bar on or off. |
| **Start / Stop** | Start at beat one or stop the click. Changing a setting while running starts a new bar. |

**Back** stops the click and returns to Global. Leaving the Global state (for example, entering the tuner) also stops it. Reopening retains the selections for this power cycle but does not restart playback. Nothing is saved to a preset or to flash.

The click is mixed quietly into both physical output channels under the master volume. It respects mute and is not sent to USB or recorded by the looper. Drum, looper, and preset settings are independent of the metronome.

**DSP link error** means the last start, update, or stop could not be confirmed. The controller stops sending run commands and attempts to stop the DSP. Even if the stop command cannot get through, the DSP stops generating the click after one second of audio without a renewal. Tap **Start** to try again.

## Host check

From the repository root with a native C99 compiler:

```bash
cc -std=c99 -O2 -Wall -Wextra -Werror -pedantic Tools/tests/test_metronome.c -o /tmp/test_metronome
/tmp/test_metronome
```

This checks timing across audio blocks, meter and accent, the three tones, mute, stopping, stereo bounds, and link-loss expiry. It does not check the touchscreen, SPI on hardware, or perceived click volume.
