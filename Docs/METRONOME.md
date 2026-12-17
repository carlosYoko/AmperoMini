# Practice Lab

Open **Global → Practice Lab** (**General → Lab de práctica** in Spanish). The native 3×3 dashboard and its practice screens use Spanish or English, with English as the fallback.

| Available now | Not yet available |
| --- | --- |
| **Metronome**, **Speed Trainer**, **Speed Bursts**, **Exercises**, **Silent Click** | Picking Coach, Bend Trainer, Dynamics, Statistics |

The four future modes appear as disabled tiles labeled **Not yet available** (**Aún no disponible**). They do not open screens, generate audio, or show simulated measurements. Practice Lab does not change stock tuner behavior or assign footswitches.

## Shared controls

The five modes share the same metronome transport and start stopped. The power-on defaults are **120 BPM**, **Quarter**, **4/4**, **Click**, and **Accent On**. The controls available in each mode are described below.

| Control | Action |
| --- | --- |
| **−5 / −1 / +1 / +5** | Change the starting tempo from 40 to 250 BPM. BPM always refers to quarter notes. |
| **Meter** | Choose 3/4, 4/4, or 6/4 from a list. The 6/4 bar has six quarter-note beats. |
| **Subdivision** | Choose Quarter, Eighth, Triplet, or Sixteenth (1, 2, 3, or 4 pulses per beat). |
| **Sound** | Choose Click, Wood, or Beep. |
| **First Beat Accent** | Choose Off or On · Bell. With the accent on, a fixed, short Bell replaces the first pulse of each bar. The selected sound plays on all other pulses, including subdivisions of the first beat. |
| **Training** | Open the staged training editor in Metronome and Speed Trainer. |
| **Start / Stop** | Start a new run at beat one or stop the click. |

The numbered dots show the beats in the bar; the smaller dots show subdivisions of the current beat. The first beat is marked amber when accent is on. While running, the displayed tempo, lead-in bar, practice countdown and active markers come from the DSP, even while the output is muted. The tempo is shown as `-` and the dots are inactive while waiting for the DSP to apply a new run. The configured starting tempo is not changed by a ramp.

**Back** from any mode stops the click and returns to Practice Lab. **Back** from Practice Lab returns to Global. Leaving the Global state (for example, to enter the stock tuner) also stops playback, even while the training editor or a selector is open.

Each mode retains its own selections for this power cycle, including after leaving Global. Reopening a mode does not restart playback. Nothing is saved to a preset or to flash.

The click is mixed quietly into both physical output channels under the master volume. It respects mute and is not sent to USB or recorded by the looper. Drum, looper, and preset settings are independent of the metronome.

**DSP link error** means a start, update, poll, or stop could not be confirmed. The controller stops sending run commands and attempts to stop the DSP. Even if the stop command cannot get through, the DSP stops generating the click after one second of audio without a renewal. Tap **Start** to try again.

## Training / Entrenamiento

Metronome defaults to **No ramp**. Speed Trainer defaults to **+3 BPM every 4 completed practice bars**, capped at **250 BPM**. Both default to **Unlimited** duration and no lead-in. Use the same **Training** editor to adjust all of these settings for the current mode. Duration and lead-in work independently of the ramp.

| Setting | Range and behavior |
| --- | --- |
| **No ramp / By bars / By time** | Keep the starting tempo, increase every **1–16 completed practice bars**, or increase on the first downbeat at or after each **1–5 minute** practice interval. Time intervals are measured from the start of practice, not from the previous increase. |
| **Increase** | **+1–20 BPM** each time. |
| **Max tempo** | **40–250 BPM**, default **250 BPM**. An increase never overshoots the cap. A cap at or below the starting tempo keeps playback at the starting tempo. |
| **Duration** | **1–60 practice minutes**, or **Unlimited**. At the deadline the DSP stops the click and the panel shows **Practice complete**. |
| **Lead-in** | **0–4 full bars** at the starting tempo. Neither the ramp nor the duration counts these bars. |

The training screen previews the selected settings. Use **Apply / Aplicar** to keep changes, or **Back / Atrás** to discard them. Picking a value changes only the draft; **Cancel / Cancelar** in a picker leaves its previous value alone. Editing a draft does not interrupt an active run. Applying a changed plan or changing a metronome setting while running starts a new run at the configured tempo, including any lead-in and full practice duration. An unchanged plan does not restart. After a practice run completes or its lease expires, a new run requires **Start**.

## Speed Bursts / Ráfagas de velocidad

Choose **Burst Pulses** (4, 6, 8, or 16) and **Rest Pulses** (2, 4, 8, or 16). Both default to 4. A pulse is one subdivision, not necessarily a quarter-note beat. **Start** begins with the audible burst, followed by the silent rest, then repeats without resetting the bar clock at burst boundaries. The panel shows the current phase and pulse within it, notes per second (`BPM × pulses per beat ÷ 60`), and the burst length in milliseconds (pulse count × pulse interval). Tempo, meter and subdivision are adjustable; the sound is fixed to Click with the first bar pulse accented whenever that pulse is audible.

## Silent Click / Clic silencioso

**Start** plays four complete bars, suppresses every click for the next four bars, then resumes on the downbeat of the next bar. The beat and subdivision indicators advance through the silence; the status shows **Click** or **Silence** and the current bar within that phase. The four-bar counts follow the selected meter. Tempo, meter, subdivision, sound and accent remain adjustable.

## Exercises / Ejercicios

Use the **Exercise** selector to display one of the three six-string tablatures from the prototype (exercise 1 by default). Set tempo and subdivision and tap **Start** for a continuous 4/4 accompaniment (Click with downbeat accent). Switching exercises changes only the displayed tablature; it does not restart the click. No note tracking, input analysis or scoring is performed.

The new modes have no Training editor. A changed audio setting starts a fresh DSP run at the first pulse; opening or cancelling a selector does not interrupt playback.

## DSP telemetry and polling

Update both MCU and DSP together. The metronome exchange is now version 2, using the existing 96-byte SPI envelope and checksum. The request carries start/renew/stop settings, the pattern and an exchange token. The matching reply carries the latest scheduled audio block’s state, zero-based pulse in the bar (`0x7f` means unavailable), current BPM, lead-in bar, whole seconds remaining (rounded up) and a one-based pattern position (pulse for bursts, bar for silent click; zero when not applicable). Command revisions reject snapshots from before an explicit Start or a settings change; identical renewals preserve the beat and DSP practice clocks. The DSP counts stereo frames at 44.1 kHz, not MCU poll intervals. It decides whether to emit the tick on the same frame that advances the position; the UI only displays the reported position.

While running, including while an editor or selector is open, the panel starts one exchange every 30 ms, measured from the preceding request start. The two 96-byte packets at nominal 15 MHz take about 0.1 ms on the wire, excluding handshakes and processing. The run exchange has a 12 ms timeout; explicit stop attempts use a longer bounded timeout to allow DSP-side recovery. There are no periodic control packets while stopped. Changes to the position, pattern step or countdown invalidate the dot/status strip. The fastest pulse interval is 60 ms (250 BPM, sixteenths).

## Hardware checkpoint

The user approved the behavior and interface of `B2.2.11` on their pedal. The binary was built from `964e159` and has SHA-256 `47a3e244d79c5ea6de378c7dbb4c580cdaf19cea5a60adeb355b62a49baa2ecf`. Use this as the baseline before adding training modes. This is a local hardware checkpoint, not a published release.

## Host check

From the repository root with a native C99 compiler:

```bash
cc -std=c99 -O2 -Wall -Wextra -Werror -pedantic Tools/tests/test_metronome.c -o /tmp/test_metronome
/tmp/test_metronome
```

This checks timing and position across audio blocks and lease renewals, all three regular tones and the fixed bell, accent placement, mute, stopping, stereo bounds, lease expiry, versioned payloads and stale telemetry rejection. It also checks both ramp modes, the cap, lead-in exclusion, the sample-counted duration deadline and explicit restart after completion/expiry. Pattern coverage checks every burst/rest combination, four audible/four silent bars in all three meters, exact stereo output at the transitions (including the resumed downbeat), uninterrupted pattern and bar position across renewals and mute, pattern edits, stop/restart from a gap and malformed wire fields. Both cores also built in the GNU environment from [BUILD.md](BUILD.md), and `make test` passed all three packer tests. No firmware package was generated or installed for this stage.

## On-device checks still needed

- Open Practice Lab in Spanish, English, and a third language (English fallback). Verify that all nine tile names and status labels fit in the 3×3 grid, and that tapping each of the four unavailable tiles neither acts on Global nor plays a click. Check legibility in each device theme.
- From each available tile, verify the panel title, Start/Stop and its selectors (plus the Training editor where applicable). Check selection highlighting, Cancel, and no tap-through to the screen behind the selector or overlay.
- On a fresh boot, confirm Metronome has no ramp and Speed Trainer increases by 3 BPM on the downbeat after four practice bars, without exceeding 250 BPM. Set different selections in all five modes, including duration and lead-in where applicable. Switch between them and leave/re-enter Global; each mode should retain only its own selections, remain stopped on entry, and reset on power cycle.
- In Speed Bursts, count the click and rest pulses at different subdivisions; check that the phase and counters agree by ear and that the rate and duration update. For example, 120 BPM with four pulses per beat and a four-pulse burst gives 8.0 notes/s and 500 ms.
- In Silent Click, count the four audible and four silent bars at more than one meter and subdivision. Watch the indicators advance in silence and listen for the first click to land on beat one (with the bell when enabled). Repeat with output mute.
- In Exercises, check alignment and legibility of all three six-string tabs. Switch exercise while playing and verify continuous accompaniment; change tempo or subdivision and verify the restarted click. Confirm there is no scoring or analysis.
- While clicking in each mode, use **Back** to return to Practice Lab and verify immediate silence without reopening another screen. Use Lab **Back** to return to Global. Enter the stock tuner while a click is playing and a Training picker is open; verify that the click stops, no discarded draft survives, and no Practice Lab overlay remains when returning to Global.
- While running, change the draft, cancel the picker, and leave via **Back**: the current run should keep its pace and countdown. Apply a changed plan and verify the first lead-in from the DSP, a restart at the starting BPM, and no restart when applying unchanged values.
- Try bar and minute ramps with an increase that would overshoot the cap, and a timed session with a lead-in. Verify the audible downbeats and displayed BPM agree, practice time starts after the lead-in, and completion silences the output and clears the active dots. Repeat with mute on, and leave via Back or the tuner during lead-in/practice.
- Verify link recovery, stop latency and rendering responsiveness on the pedal. The host checks don't exercise the touchscreen, physical SPI link or perceived click volume.
