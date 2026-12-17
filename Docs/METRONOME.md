# Metronome

Open **Global → Metronome** (**General → Metrónomo** when the system language is Spanish). The panel and menu entry use Spanish or English, with English as the fallback. **Back** uses the device’s usual localized label. The metronome starts off. The power-on settings are **120 BPM**, **Quarter**, **4/4**, **Click**, and **Accent On**.

| Control | Action |
| --- | --- |
| **−5 / −1 / +1 / +5** | Change tempo from 40 to 250 BPM. BPM always refers to quarter notes. |
| **Meter** | Cycle through 3/4, 4/4, and 6/4. The 6/4 bar has six quarter-note beats. |
| **Subdivision** | Cycle through Quarter, Eighth, Triplet, and Sixteenth (1, 2, 3, or 4 pulses per beat). |
| **Sound** | Cycle through Click, Wood, and Beep. |
| **First Beat Accent** | Replace the first pulse of each bar with a fixed, short Bell. The selected sound plays on all other pulses, including subdivisions of the first beat. With accent off, the selected sound plays on every pulse. |
| **Start / Stop** | Start at beat one or stop the click. Changing a setting while running starts a new bar. |

The numbered dots show the beats in the bar; the smaller dots show the subdivisions of the current beat. The first beat is marked amber when accent is on. The active markers follow the DSP’s scheduled position, including while the output is muted. They have no active position while stopped or while the DSP has not yet scheduled the new bar.

**Back** stops the click and returns to Global. Leaving the Global state (for example, entering the tuner) also stops it. Reopening retains the selections for this power cycle but does not restart playback. Nothing is saved to a preset or to flash.

The click is mixed quietly into both physical output channels under the master volume. It respects mute and is not sent to USB or recorded by the looper. Drum, looper, and preset settings are independent of the metronome.

**DSP link error** means a start, update, poll, or stop could not be confirmed. The controller stops sending run commands and attempts to stop the DSP. Even if the stop command cannot get through, the DSP stops generating the click after one second of audio without a renewal. Tap **Start** to try again.

## DSP position and polling

The existing control exchange renews the lease and returns the zero-based pulse within the bar in the byte after ACK (`0x7f` means unavailable). The position comes from the audio ISR’s latest scheduled block; a command stamp prevents a start or setting change from displaying a position from the old bar. Identical renewals do not move the beat. The MCU checks the ACK and the pulse range for the current meter and subdivision. Update both MCU and DSP together.

While running, the panel starts one exchange every 30 ms, measured from the preceding request start. The two 96-byte packets at nominal 15 MHz take about 0.1 ms on the wire, excluding handshakes and processing. The run exchange has a 12 ms timeout; explicit stop attempts use a longer bounded timeout to allow DSP-side recovery. There are no periodic control packets while stopped. Position changes invalidate only the dot strip. The fastest pulse interval is 60 ms (250 BPM, sixteenths); touchscreen rendering and observed update latency still need hardware verification.

## Hardware checkpoint

The user approved the behavior and interface of `B2.2.11` on their pedal. The binary was built from `964e159` and has SHA-256 `47a3e244d79c5ea6de378c7dbb4c580cdaf19cea5a60adeb355b62a49baa2ecf`. Use this as the baseline before adding training modes. This is a local hardware checkpoint, not a published release.

## Host check

From the repository root with a native C99 compiler:

```bash
cc -std=c99 -O2 -Wall -Wextra -Werror -pedantic Tools/tests/test_metronome.c -o /tmp/test_metronome
/tmp/test_metronome
```

This checks timing and position across audio blocks and lease renewals, all three regular tones and the fixed two-partial Bell, accent placement, mute, stopping, stereo bounds, stale-position rejection, and link-loss expiry. It does not check the touchscreen, SPI on hardware, or perceived click volume.
