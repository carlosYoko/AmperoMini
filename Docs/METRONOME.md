# Metronome

Open **Global → Metronome** (**General → Metrónomo** when the system language is Spanish). The panel and menu entry use Spanish or English, with English as the fallback. **Back** uses the device’s usual localized label. The metronome starts off. The power-on settings are **120 BPM**, **Quarter**, **4/4**, **Click**, and **Accent On**.

| Control | Action |
| --- | --- |
| **−5 / −1 / +1 / +5** | Change the starting tempo from 40 to 250 BPM. BPM always refers to quarter notes. |
| **Meter** | Choose 3/4, 4/4, or 6/4 from a list. The 6/4 bar has six quarter-note beats. |
| **Subdivision** | Choose Quarter, Eighth, Triplet, or Sixteenth (1, 2, 3, or 4 pulses per beat). |
| **Sound** | Choose Click, Wood, or Beep. |
| **First Beat Accent** | Choose Off or On · Bell. With the accent on, a fixed, short Bell replaces the first pulse of each bar. The selected sound plays on all other pulses, including subdivisions of the first beat. |
| **Training** | Open the staged training editor. |
| **Start / Stop** | Start a new run at beat one or stop the click. |

The numbered dots show the beats in the bar; the smaller dots show subdivisions of the current beat. The first beat is marked amber when accent is on. While running, the displayed tempo, lead-in bar, practice countdown and active markers come from the DSP, even while the output is muted. The tempo is shown as `-` and the dots are inactive while waiting for the DSP to apply a new run. The configured starting tempo is not changed by a ramp.

**Back** stops the click and returns to Global. Leaving the Global state (for example, entering the tuner) also stops it. Reopening retains the selections for this power cycle but does not restart playback. Nothing is saved to a preset or to flash.

The click is mixed quietly into both physical output channels under the master volume. It respects mute and is not sent to USB or recorded by the looper. Drum, looper, and preset settings are independent of the metronome.

**DSP link error** means a start, update, poll, or stop could not be confirmed. The controller stops sending run commands and attempts to stop the DSP. Even if the stop command cannot get through, the DSP stops generating the click after one second of audio without a renewal. Tap **Start** to try again.

## Training / Entrenamiento

Training defaults to **No ramp**, **Unlimited** duration, and no lead-in. Duration and lead-in work independently of the ramp.

| Setting | Range and behavior |
| --- | --- |
| **No ramp / By bars / By time** | Keep the starting tempo, increase every **1–16 completed practice bars**, or increase on the first downbeat at or after each **1–5 minute** practice interval. Time intervals are measured from the start of practice, not from the previous increase. |
| **Increase** | **+1–20 BPM** each time. |
| **Max tempo** | **40–250 BPM**, default **250 BPM**. An increase never overshoots the cap. A cap at or below the starting tempo keeps playback at the starting tempo. |
| **Duration** | **1–60 practice minutes**, or **Unlimited**. At the deadline the DSP stops the click and the panel shows **Practice complete**. |
| **Lead-in** | **0–4 full bars** at the starting tempo. Neither the ramp nor the duration counts these bars. |

The training screen previews the selected settings. Use **Apply / Aplicar** to keep changes, or **Back / Atrás** to discard them. Picking a value changes only the draft; **Cancel / Cancelar** in a picker leaves its previous value alone. Editing a draft does not interrupt an active run. Applying a changed plan or changing a metronome setting while running starts a new run at the configured tempo, including any lead-in and full practice duration. An unchanged plan does not restart. After a practice run completes or its lease expires, a new run requires **Start**.

## DSP telemetry and polling

Update both MCU and DSP together. Their metronome exchange uses a versioned request/reply within the existing 96-byte SPI packet and checksum. The request carries the start/renew/stop settings and an exchange token. The matching reply carries the latest scheduled audio block’s state, zero-based pulse (`0x7f` means unavailable), current BPM, lead-in bar and whole seconds remaining (rounded up). Command revisions reject snapshots from before an explicit Start or a settings change; identical renewals preserve the beat and DSP training clocks. The DSP counts stereo frames at 44.1 kHz, not MCU poll intervals.

While running, including while an editor or selector is open, the panel starts one exchange every 30 ms, measured from the preceding request start. The two 96-byte packets at nominal 15 MHz take about 0.1 ms on the wire, excluding handshakes and processing. The run exchange has a 12 ms timeout; explicit stop attempts use a longer bounded timeout to allow DSP-side recovery. There are no periodic control packets while stopped. Changes to the position or countdown invalidate the dot/status strip. The fastest pulse interval is 60 ms (250 BPM, sixteenths).

## Hardware checkpoint

The user approved the behavior and interface of `B2.2.11` on their pedal. The binary was built from `964e159` and has SHA-256 `47a3e244d79c5ea6de378c7dbb4c580cdaf19cea5a60adeb355b62a49baa2ecf`. Use this as the baseline before adding training modes. This is a local hardware checkpoint, not a published release.

## Host check

From the repository root with a native C99 compiler:

```bash
cc -std=c99 -O2 -Wall -Wextra -Werror -pedantic Tools/tests/test_metronome.c -o /tmp/test_metronome
/tmp/test_metronome
```

This checks timing and position across audio blocks and lease renewals, all three regular tones and the fixed bell, accent placement, mute, stopping, stereo bounds, lease expiry, versioned payloads and stale telemetry rejection. It also checks both ramp modes, the cap, lead-in exclusion, the sample-counted duration deadline and explicit restart after completion/expiry.

## On-device checks still needed

- In Spanish and English, compare the panel, training editor and sound picker with the approved mockup. Open all four direct selectors and verify selection highlighting and Cancel. Verify selecting an option does not tap through to the screen behind it.
- While running, change the draft, cancel the picker, and leave via **Back**: the current run should keep its pace and countdown. Apply a changed plan and verify the first lead-in from the DSP, a restart at the starting BPM, and no restart when applying unchanged values.
- Try bar and minute ramps with an increase that would overshoot the cap, and a timed session with a lead-in. Verify the audible downbeats and displayed BPM agree, practice time starts after the lead-in, and completion silences the output and clears the active dots. Repeat with mute on, and leave via Back or the tuner during lead-in/practice.
- Verify link recovery, stop latency and rendering responsiveness on the pedal. The host checks don't exercise the touchscreen, physical SPI link or perceived click volume.
