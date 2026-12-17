# Practice Lab

Open **Global → Practice Lab** (**General → Lab de práctica** in Spanish). The native 3×3 dashboard and its practice screens use Spanish or English, with English as the fallback.

| Available now | Not yet available |
| --- | --- |
| **Metronome**, **Speed Trainer**, **Speed Bursts**, **Picking Coach**, **Exercises**, **Silent Click**, **Bend Trainer**, **Dynamics** | Statistics |

Statistics is a disabled tile labeled **Not yet available** (**Aún no disponible**). It does not open a screen, generate audio, or show simulated measurements. Practice Lab does not change stock tuner behavior or assign footswitches.

## Shared controls

The seven click modes share the same metronome controls and start stopped. Bend Trainer also starts stopped but has no click. The power-on defaults are **120 BPM**, **Quarter**, **4/4**, **Click**, and **Accent On**. The controls available in each mode are described below.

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

**Back** from any mode stops the click and any active analysis, then returns to Practice Lab. **Back** from Practice Lab returns to Global. Leaving the Global state (for example, to enter the stock tuner) also stops playback, even while the training editor or a selector is open.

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

Only Metronome and Speed Trainer have a Training editor. A changed audio setting starts a fresh DSP run at the first pulse; opening or cancelling a selector does not interrupt playback.

## Picking Coach / Técnica de púa

Start the click and play one picked attack per pulse (one per subdivision). The panel shows the latest detected attack's timing and totals for **On time**, **Missed**, and **Extra**. Attack timing uses the DSP's 44.1 kHz click scheduler, not when the MCU reads the result:

- **On time:** within ±12 ms of the scheduled tick (529 frames on either side).
- **Early/Late:** outside that band but within ±26 ms (1,146 frames on either side). It claims the pulse, but is neither an on-time hit nor a miss.
- **Missed:** an uninterrupted window closes without a matched attack. **Extra:** an attack outside any window or an additional attack in a window already claimed. The first detected attack in each window wins; windows do not overlap even at 250 BPM in sixteenths.

There is no inference of pick direction. RX buffering, codec conversion and queued TX output can shift the comparison relative to the click heard at the output. There is no physical latency calibration yet; these are DSP timing bands, not an on-device accuracy claim.

## Dynamics / Dinámica

Start to hear the click and show the relative levels of the last eight detected attacks, oldest first. Empty slots are not measurements. Before the first measured attack, **No signal / Sin señal** means the input is below the gate; **Waiting for attack / Esperando ataque** means signal is present but no attack peak has been measured yet. The attack level uses the largest envelope value in the first ~9 ms on a fixed, quasi-logarithmic scale (1–127); the bars are not normalized per attack. These are relative dry-input values, not calibrated loudness. Changing settings, stopping or restarting clears the take.

## Bend Trainer / Entrenador de bends

Tap **Start / Iniciar**, then pluck and hold **one unbent note** until a base frequency appears. Stretch that same string and use the signed difference in cents from the captured base, not from a tempered note or from a continuously moving reference. The default target is **+200 cents** (one whole tone). The target button cycles through **+100, +200, +300 cents**; it changes only the comparison and is retained in RAM for this power cycle. **Below target / Falta** means less than target −15 cents; **In tune with target / Dentro de la tolerancia** includes both endpoints of **±15 cents** (e.g. +185 through +215); **Above target / Se pasó** means more than target +15 cents. These bands are based on the displayed rounded cents, not a claim of ±15-cent accuracy on the pedal.

**Recapture base / Recapturar base** starts a fresh attempt in place; release the bend and play one unbent note again. The DSP keeps the base through silence and invalid input, but explicitly replaces the live cents with `--` while checking stability, without signal, while the input is unavailable, or when it cannot estimate pitch reliably. An interrupted analysis window is discarded. Stop, Back, lease expiry and explicit recapture clear the attempt; reopening the panel does not resume it. Bend Trainer does not play a click. It is a single-note exercise, not a polyphonic detector; mute other strings.

The current attempt exposes the captured frequency (tenths of Hz), live signed delta (whole cents, only when valid), and measurement status; the MCU also has the selected target and derives below/within/above. These fields are available as inputs for a future Statistics screen while the attempt is active. There is no attempt history, best result, or persisted score.

### Shared dry input

`Drivers/SAI/MainDSP/sai1_edma.c` (`AudioINHandler`) reads zero-based slot **1** of physical codec SAI1 RX, sign-extends the sample to signed 24-bit PCM and mirrors it to both lanes of the guitar buffer. The DSP reads the even entry of each stereo frame from that buffer before input gain, fades, effects, and USB/looper routing. Nothing is written back. The stock tuner is untouched. Only Picking Coach, Dynamics and Bend Trainer read this tap for analysis; only the first two use the attack detector.

The detector uses a DC-corrected mean absolute envelope in 32-frame cells (~0.73 ms), a fixed noise floor (~−66 dBFS of this envelope), and a rise threshold relative to the recent envelope. A ~36 ms lockout suppresses double triggers but may also suppress very closely spaced real attacks. Analysis ignores mute (including zero master volume), fades, underruns and audio backlog. It drops a partial peak across an invalid block and primes for ~36 ms on recovery; interrupted picking windows do not produce misses. Start and audio-setting edits prime for ~23 ms, so the immediate first downbeat is not scored. The click itself follows the existing output path and mute rules.

### Bend estimator and budget

`MainDSP/Audio/practice_bend.h` averages four consecutive dry samples and removes DC with a one-pole estimate at 11,025 Hz. A fixed amplitude floor (about −63 dBFS after DC removal) marks silence after 96 consecutive decimated samples under the floor (~8.7 ms, plus filter decay and polling). It checks candidate periods with a normalized squared difference over a 160-sample window (~14.5 ms) and up to 161 samples of extra history. A low periodicity error is required. Parabolic interpolation refines each local minimum, and the shortest minimum close to the best is selected: requiring a sufficiently deep match rejects many octave-up errors from strong even harmonics, while preferring the shorter of comparable matches suppresses octave-down errors. A missing fundamental, strongly dominant harmonics, noise, out-of-range input and overlapping notes can still make measurements ambiguous. The supported estimate range is **70–1,200 Hz** (covers standard low E at ~82 Hz and dropped D at ~73 Hz). Capture requires three consecutive reliable estimates within **8 cents peak-to-peak** and freezes their mean; subsequent estimates never update it.

The fixed ring (1,024 floats) keeps the analysis window intact while the DSP checks at most **8 lags × 160 comparisons per 64-frame block**. At the end of each scan there are two bounded passes over cached scores (no PCM search) and at most one `log2f`. The ring, score cache and small state take about **4.7 KiB**; gap/stop resets do not erase the arrays. The pitch work is off outside a running Bends attempt. At 44.1 kHz a block is ~1.45 ms, a scan is 20 blocks (~29 ms), and a clean, already steady note can lock after roughly **115 ms of DSP input** (29 ms to fill history plus three scans). For sustained tracking, updates are ~29 ms apart and observe the window from the start of the scan; allow up to about **120 ms** for a pitch change to be measured with an entirely fresh window and reported (29 ms of history, up to 29 ms until the next scan, 29 ms for that scan and up to 30 ms of polling), but excluding codec, SPI stalls and GUI paint latency. Starting with an attack or an unstable bend can take longer. These are sample-count estimates, not CPU or end-to-end hardware measurements.

## DSP telemetry and polling

**Protocol v4: update MCU and DSP together.** The metronome exchanges reject mixed versions, including v3 with v4. The 96-byte SPI envelope, checksum and unrelated commands are unchanged. The 21-byte request retains the analysis selector at offset 20 (Bends = 3); Start and Recapture use the existing explicit restart flag. The reply grows from 39 to 48 bytes. Offsets 16–27 retain the three saturating 16-bit counters (on time, missed, extra); 28–30 retain latest timing, signal-present flag, and history count; 31–38 retain the eight fixed-scale levels (zero for unused slots). Offset 39 is bend status (0 off, 1 invalid input, 2 silence, 3 unreliable, 4 checking stability, 5 tracking); 40–43 are base frequency in tenths of Hz (0 if absent); 44–47 carry cents biased by 8192 (8192 if absent or zero). Multi-nibble fields are low nibble first. Bends leaves the attack fields empty; other modes and inactive/pending replies leave the bend fields empty.

The matching reply carries the DSP’s last completed-block snapshot, including the beat position and analysis together. The base fields still carry the zero-based pulse in the bar (`0x7f` means unavailable), current BPM, lead-in bar, whole seconds remaining (rounded up), and one-based pattern position (pulse for bursts, bar for silent click; zero otherwise). Command revisions reject snapshots from before an explicit Start or settings change, and the reply echoes a request token. Identical renewals preserve the sample clock, counters and history. The MCU does not reconstruct results from individual polls; older bars can leave the rolling history normally, but missed polls do not change the take.

While running, including while an editor or selector is open, the panel starts one exchange every 30 ms, measured from the preceding request start. The two 96-byte packets at nominal 15 MHz take about 0.1 ms on the wire, excluding handshakes and processing. The run exchange has a 12 ms timeout; explicit stop attempts use a longer bounded timeout to allow DSP-side recovery. In the analysis modes an unchanged renewal is retried once after 75 ms to allow the DSP SPI timeout/reset to clear. The attack screens retain their previous history during this retry; Bends hides the previous live reading and shows **Waiting for DSP**. A second failure or an ambiguous Start, Recapture or settings change stops the take. If the DSP lease expires, analysis clears and it requires another explicit Start. There are no periodic control packets while stopped. Changes to the position, pattern step or countdown invalidate the dot/status strip. The fastest pulse interval is 60 ms (250 BPM, sixteenths).

## Hardware checkpoint

The user approved the behavior and interface of `B2.2.11` on their pedal. The binary was built from `964e159` and has SHA-256 `47a3e244d79c5ea6de378c7dbb4c580cdaf19cea5a60adeb355b62a49baa2ecf`. Use this as the baseline before adding training modes. This is a local hardware checkpoint, not a published release.

## Host check

From the repository root with a native C99 compiler:

```bash
cc -std=c99 -O2 -Wall -Wextra -Werror -pedantic -fsanitize=undefined \
  -fno-sanitize-recover=all Tools/tests/test_metronome.c -lm -o /tmp/test_metronome
/tmp/test_metronome
```

This checks timing and position across audio blocks and lease renewals, all three regular tones and the fixed bell, accent placement, mute, stopping, stereo bounds, lease expiry, versioned payloads and stale telemetry rejection. It also checks both ramp modes, the cap, lead-in exclusion, the sample-counted duration deadline and explicit restart after completion/expiry. Pattern coverage checks every burst/rest combination, four audible/four silent bars in all three meters, exact stereo output at the transitions (including the resumed downbeat), uninterrupted pattern and bar position across renewals and mute, pattern edits, stop/restart from a gap and malformed wire fields. Analysis coverage includes sub-floor noise, codec slot selection in the DSP block interface, isolated and ringing notes, soft vs. strong attacks, empty and rolling history, early/on-time/late matches, missed and extra attacks, one match per pulse, invalid blocks, stop/restart and lease expiry. The v4 suite also checks synthetic bend capture from 73.42 to 1160 Hz (including a dominant second harmonic), refusal to lock to moving pitch or noise, gradual bends without base drift, a negative displacement, undershoot, +200 cents, overshoot, tolerance endpoints, silence, invalid blocks, mute, recapture, expiry and unchanged stereo output. Wire coverage includes v4 round trips, v3 rejection, malformed fields, stale revisions and skipped polls at the snapshot level, not on the physical SPI bus.

The full native C suite passed with GCC 14 and UBSan. Both cores compiled and linked using `ampero-mini-gnu:noble` as in [BUILD.md](BUILD.md), with the tracked plus unignored working-tree files streamed into the container (not `git archive HEAD`, which excludes the uncommitted changes). `make test` passed all three Python packer unit tests; `make pack` was not run and no firmware package was generated or installed.

## On-device checks still needed

- Open Practice Lab in Spanish, English, and a third language (English fallback). Verify that all nine tile names and status labels fit in the 3×3 grid, and that tapping the unavailable Statistics tile neither acts on Global nor plays a click. Check legibility in each device theme.
- From each available tile, verify the panel title, Start/Stop and its selectors (plus the Training editor where applicable). Check selection highlighting, Cancel, and no tap-through to the screen behind the selector or overlay.
- On a fresh boot, confirm Metronome has no ramp and Speed Trainer increases by 3 BPM on the downbeat after four practice bars, without exceeding 250 BPM. Set different selections in all seven modes, including duration and lead-in where applicable. Switch between them and leave/re-enter Global; each mode should retain only its own selections, remain stopped on entry, and reset on power cycle.
- In Speed Bursts, count the click and rest pulses at different subdivisions; check that the phase and counters agree by ear and that the rate and duration update. For example, 120 BPM with four pulses per beat and a four-pulse burst gives 8.0 notes/s and 500 ms.
- In Silent Click, count the four audible and four silent bars at more than one meter and subdivision. Watch the indicators advance in silence and listen for the first click to land on beat one (with the bell when enabled). Repeat with output mute.
- In Exercises, check alignment and legibility of all three six-string tabs. Switch exercise while playing and verify continuous accompaniment; change tempo or subdivision and verify the restarted click. Confirm there is no scoring or analysis.
- While clicking in each mode, use **Back** to return to Practice Lab and verify immediate silence without reopening another screen. Use Lab **Back** to return to Global. Enter the stock tuner while a click is playing and a Training picker is open; verify that the click stops, no discarded draft survives, and no Practice Lab overlay remains when returning to Global.
- While running, change the draft, cancel the picker, and leave via **Back**: the current run should keep its pace and countdown. Apply a changed plan and verify the first lead-in from the DSP, a restart at the starting BPM, and no restart when applying unchanged values.
- Try bar and minute ramps with an increase that would overshoot the cap, and a timed session with a lead-in. Verify the audible downbeats and displayed BPM agree, practice time starts after the lead-in, and completion silences the output and clears the active dots. Repeat with mute on, and leave via Back or the tuner during lead-in/practice.
- Confirm the dry tap on the pedal: pluck the guitar with effects bypassed and engaged, then feed USB/looper/drums alone with the guitar disconnected. Only the physical guitar input should produce attacks.
- Measure the physical input/output offset with a loopback or simultaneous recording of a known transient and the audible click. Check for fixed bias and jitter across presets and decide whether a calibration offset is needed before trusting the timing bands on hardware.
- Check the noise gate, sensitivity and bar ordering with different guitars and pickup levels, quiet notes, sustained chords and rapid repeated strokes. Test preset changes and mute/unmute for spurious attacks or misses.
- Check for audible cuts and measure DSP headroom with heavy presets, looper and USB active, comparing analysis off and all three analysis modes. Confirm the stock tuner still behaves the same.
- In Bend Trainer, check base stability and octave errors on real strings from different pickups and levels, low strings, noisy input and palm muting. Compare settled displacement against an external tuner/reference; record the string and screen together to measure visual latency and verify that loss of signal and Recapture hide old values. Check noise-floor sensitivity, heavy presets for audio dropouts, RAM-only target behavior, and Stop/Back while a note is ringing.
- Verify link recovery with a stalled/missing reply, Stop/Back latency and rendering responsiveness on the pedal. The host checks don't exercise the touchscreen, physical SPI link or perceived click volume.
