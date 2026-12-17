# Practice Lab

Open **Global → Practice Lab** (**General → Lab de práctica** in Spanish). The native 3×3 dashboard and its practice screens use Spanish or English, with English as the fallback.

All nine tiles are available: **Metronome**, **Speed Trainer**, **Speed Bursts**, **Picking Coach**, **Palm Mute**, **Exercises**, **Silent Click**, **Bend Trainer**, and **Dynamics**. Palm Mute sits immediately to the right of Picking Coach. Each mode has its own **Statistics** footer button instead of a dashboard-wide summary. Practice Lab does not change stock tuner behavior or assign footswitches.

## Shared controls

The eight click modes share the same metronome transport and start stopped. Bend Trainer also starts stopped but has no click. The power-on defaults for the click are **120 BPM**, **Quarter** (fixed **Sixteenth** in Palm Mute), **4/4**, **Click**, and **Accent On**. The controls available in each mode are described below.

| Control | Action |
| --- | --- |
| **−5 / −1 / +1 / +5** | Change the starting tempo from 40 to 250 BPM. BPM always refers to quarter notes. |
| **Meter** | Choose 3/4, 4/4, or 6/4 from a list. The 6/4 bar has six quarter-note beats. |
| **Subdivision** | Choose Quarter, Eighth, Triplet, or Sixteenth (1, 2, 3, or 4 pulses per beat). |
| **Sound** | Choose Click, Wood, or Beep. |
| **First Beat Accent** | Choose Off or On · Bell. With the accent on, a fixed, short Bell replaces the first pulse of each bar. The selected sound plays on all other pulses, including subdivisions of the first beat. |
| **Training** | In Speed Trainer only, edit the ramp, duration and lead-in. Metronome has no ramp controls. |
| **Timer** | Set **1–60 practice minutes** or **Unlimited**, independently in each practice mode. While running, the button shows time left, or elapsed active time when unlimited. |
| **Volume** | Cycle through **0, +6, +12, +18, and +24 dB** relative to the original click, without restarting the current take. The power-on default is **+12 dB**. In Bends this affects the completion cue only. It is still under master volume; use a lower step if a hot preset plus a loud click clips. |
| **Count-in / Cuenta** | In Picking Coach, Palm Mute and Dynamics, choose **0–4 full bars** before practice begins (default **1**). The count-in clicks but does not score, measure attacks, or use practice time. |
| **Statistics / Info** | Open a mode's summary or its one-sentence help without starting or interrupting practice. |
| **Start / Stop** | Start a new run at beat one or stop practice. |

The numbered dots show the beats in the bar; the smaller dots show subdivisions of the current beat. The first beat is marked amber when accent is on. While running, the displayed tempo, lead-in bar, practice countdown and active markers come from the DSP, even while the output is muted. The tempo is shown as `-` and the dots are inactive while waiting for the DSP to apply a new run. The configured starting tempo is not changed by a ramp.

**Back** from any mode stops the click and any active analysis, then returns to Practice Lab. **Back** from Practice Lab returns to Global. Leaving the Global state (for example, to enter the stock tuner) also stops playback, even while the training editor or a selector is open.

Each mode retains its own selections for this power cycle, including after leaving Global. Reopening a mode does not restart playback. Nothing is saved to a preset or to flash.

The click is mixed into both physical output channels under the master volume. At a timed deadline the DSP stops practice and plays one ascending two-note cue (~225 ms), including in Bends; Stop and lease expiry do not play it. The cue does not count as practice time or run analysis. The click and cue respect master mute and are not sent to USB or recorded by the looper. Drum, looper, and preset settings are independent of the metronome.

**DSP link error** means a start, update, poll, or stop could not be confirmed. The controller stops sending run commands and attempts to stop the DSP. Even if the stop command cannot get through, the DSP stops generating the click after one second of audio without a renewal. Tap **Start** to try again.

## Training / Entrenamiento

**Speed Trainer** has the **Training** editor, including the ramp previously also offered in Metronome. Its default ramp is **+3 BPM every 4 completed practice bars**, capped at **250 BPM**. Duration defaults to **Unlimited** in all modes; Speed Trainer also defaults to no lead-in. Duration and lead-in work independently of the ramp.

| Setting | Range and behavior |
| --- | --- |
| **No ramp / By bars / By time** | Keep the starting tempo, increase every **1–16 completed practice bars**, or increase on the first downbeat at or after each **1–5 minute** practice interval. Time intervals are measured from the start of practice, not from the previous increase. |
| **Increase** | **+1–20 BPM** each time. |
| **Max tempo** | **40–250 BPM**, default **250 BPM**. An increase never overshoots the cap. A cap at or below the starting tempo keeps playback at the starting tempo. |
| **Duration** | The same per-mode duration as **Timer**. After any lead-in it counts practice time; at the deadline the panel shows **Practice complete**. |
| **Lead-in** | **0–4 full bars** at the starting tempo. Neither the ramp nor the duration counts these bars. |

The training screen previews the selected settings. Use **Apply / Aplicar** to keep changes, or **Back / Atrás** to discard them. Picking a value changes only the draft; **Cancel / Cancelar** in a picker leaves its previous value alone. Editing a draft does not interrupt an active run. Applying a changed plan or changing a metronome setting while running starts a new run at the configured tempo, including any lead-in and full practice duration. An unchanged plan does not restart. After a practice run completes or its lease expires, a new run requires **Start**.

## Speed Bursts / Ráfagas de velocidad

Choose **Burst Pulses** (4, 6, 8, or 16) and **Rest Pulses** (2, 4, 8, or 16). Both default to 4. A pulse is one subdivision, not necessarily a quarter-note beat. **Start** begins with the audible burst, followed by the silent rest, then repeats without resetting the bar clock at burst boundaries. The panel shows the current phase and pulse within it, notes per second (`BPM × pulses per beat ÷ 60`), and the burst length in milliseconds (pulse count × pulse interval). Tempo, meter and subdivision are adjustable; the sound is fixed to Click with the first bar pulse accented whenever that pulse is audible.

## Silent Click / Clic silencioso

**Start** plays four complete bars, suppresses every click for the next four bars, then resumes on the downbeat of the next bar. The beat and subdivision indicators advance through the silence; the status shows **Click** or **Silence** and the current bar within that phase. The four-bar counts follow the selected meter. Tempo, meter, subdivision, sound and accent remain adjustable.

## Exercises / Ejercicios

Use the **Exercise** selector to choose one of seven named six-string tabs. The original three (Chromatic 1-2-3-4, Upper-string run, Wide leap) are still available. The four added drills target different problems in alternate picking rather than assuming one drill works best for everyone:

| Drill | What to practise |
| --- | --- |
| **String crossing / Cruce de cuerdas** | Two notes per string across adjacent strings, then back. Keep the pick travel short during crossings. |
| **3 per string / 3 por cuerda** | An odd number of notes per string alternates the stroke direction at each crossing. |
| **String skipping / Salto de cuerda** | Go between G and high E without hitting the B string. |
| **Position shifts / Cambio de posición** | Shift the fretting hand along one string without breaking the right-hand pulse. |

The drills are original tabs based on common alternate-picking mechanics; see [Troy Grady’s Alternate Picking Reference](https://troygrady.com/primer/reference/) for why clean string changes can be a separate challenge. Start slowly, alternate down/up strokes, and play one note per subdivision pulse. Raise the tempo only after several clean, even repetitions. The click remains fixed in 4/4 with a downbeat accent. Switching tabs does not restart it. There is no note tracking, analysis or scoring.

A changed timing setting starts a fresh DSP run at the first pulse; opening or cancelling a selector does not interrupt playback. Volume changes keep the current take and timer.

## Picking Coach / Técnica de púa

Start the click, wait for the **Count-in / Cuenta**, and play one picked attack per pulse (one per subdivision). The panel shows the latest detected attack's timing and totals for **On time**, **Missed**, and **Extra**. Attack timing uses the DSP's 44.1 kHz click scheduler, not when the MCU reads the result:

- **On time:** within ±40 ms of the scheduled tick, capped at one third of the interval between subdivision pulses.
- **Early/Late:** outside the on-time band but within ±65 ms, capped at 45% of that interval. It claims the pulse, but is neither an on-time hit nor a miss.
- **Missed:** an uninterrupted window closes without a matched attack. **Extra:** an attack outside any window or an additional attack in a window already claimed. The first detected attack in each window wins.

For example, at 120 BPM in eighth notes the bands are ±40 ms and approximately ±65 ms. At 250 BPM in sixteenths, pulses are 60 ms apart, so the bands shrink to ±20 ms and ±27 ms and leave a gap between windows.

There is no inference of pick direction. RX buffering, codec conversion and queued TX output can shift the comparison relative to the click heard at the output. There is no physical latency calibration yet; these are DSP timing bands, not an on-device accuracy claim.

## Palm Mute

Play only the **open low E (sixth string)**. Use the edge of your picking hand near the bridge for a muted attack (`X`), lift it for an unmuted attack (`O`), and skip the attack on a dot (`.`). Choose one of six one-beat patterns: `X.X.` (default), `XXXX`, `X.XX`, `XX.X`, `.X.X`, or `O.XX`.

The tempo is adjustable (40–250 BPM); the grid is fixed at **4/4 sixteenths**. Start plays a real one-bar count-in by default. After it, the four-symbol pattern repeats on every beat, with the current step highlighted from the DSP's live subdivision. There is no cursor in the count-in or while practice is inactive. The click keeps sounding on every subdivision, including dots, regardless of what you play. Changing the pattern does not restart the clock or timer; changing tempo starts a new take with the configured count-in. Palm Mute does not detect notes or muted attacks and does not score. Its **Statistics** shows active time and complete bars only.

## Dynamics / Dinámica

After the **Count-in / Cuenta**, play to see the relative levels of the last eight detected attacks, oldest first. Empty slots are not measurements. Before the first measured attack, **No signal / Sin señal** means the input is below the gate; **Waiting for attack / Esperando ataque** means signal is present but no attack peak has been measured yet. The attack level uses the largest envelope value in the first ~9 ms on a fixed, quasi-logarithmic scale (1–127); the bars are not normalized per attack. These are relative dry-input values, not calibrated loudness. Changing settings, stopping or restarting clears the take.

## Bend Trainer / Entrenador de bends

Tap **Start / Iniciar**, then pluck and hold **one unbent note** until a base frequency appears. Stretch that same string and use the signed difference in cents from the captured base, not from a tempered note or from a continuously moving reference. The default target is **+200 cents** (one whole tone). The target button cycles through **+100, +200, +300 cents**; it changes only the comparison and is retained in RAM for this power cycle. **Below target / Falta** means less than target −15 cents; **In tune with target / Dentro de la tolerancia** includes both endpoints of **±15 cents** (e.g. +185 through +215); **Above target / Se pasó** means more than target +15 cents. These bands are based on the displayed rounded cents, not a claim of ±15-cent accuracy on the pedal.

**Recapture base / Recapturar base** closes the current attempt and starts a fresh one with the configured duration; release the bend and play one unbent note again. The DSP keeps the base through silence and invalid input, but explicitly replaces the live cents with `--` while checking stability, without signal, while the input is unavailable, or when it cannot estimate pitch reliably. An interrupted analysis window is discarded. Stop, Back, lease expiry and explicit recapture clear the attempt; reopening the panel does not resume it. Bend Trainer does not play a click. It is a single-note exercise, not a polyphonic detector; mute other strings.

The live view shows the captured frequency (tenths of Hz), valid signed delta (whole cents), and measurement status. Statistics saves only the latest valid measurement of a confirmed closed attempt. There is no attempt history, best result, or persisted score.

## Statistics / Estadísticas

Open **Statistics** from a mode's footer for its totals and, where applicable, last confirmed result. Opening the panel does not start or interrupt practice; stop the mode before resetting its totals.

- **Active time and complete bars:** the DSP counts active 44,100 Hz audio frames, not wall time or polls. Counting starts on the first practice downbeat after any lead-in and ends at Stop or the duration deadline. It includes programmed rests and silent bars, and continues while output is muted. Only bars finished within a take count (including one finished on its last rendered frame); partial bars never carry over. Bends adds active time but no bars. The MCU sums frames before formatting the total to milliseconds, so brief takes are not rounded away individually.
- **Picking Coach:** only the latest confirmed closed take with scoring data replaces the result. It shows on-time hits, misses, and extras; an early/late match can be valid data but does not increment those counts. An unfinished scoring window does not produce a miss. No percentage or overall score is shown. Dynamics does not contribute a grade.
- **Bend Trainer:** the DSP keeps the last valid tracked displacement within the attempt, even if the live value subsequently goes blank. On confirmed close the MCU saves that displacement and the target selected at close; the same ±15-cent rule classifies it. A take without a valid measurement leaves the previous result (or **No confirmed result**) unchanged.
- **Closure and link loss:** Stop, Back, exiting Global, edits that restart playback, and Recapture close the old take. A timed completion carries its final totals directly; Stop can also retrieve a completion that was not seen in a poll. Stop is published before replying, without an extra poll or waiting for the audio ISR. If Stop fails, its existing bounded retry can retrieve the same final snapshot. If the end remains unconfirmed or the lease expires, Statistics retains only the prefix confirmed by replies already received and the previous confirmed analysis results; the summary marks that a take ended without confirmation. It does not estimate the missing tail.
- **Reset / Reiniciar:** confirm to clear the selected mode's summary and its unconfirmed-end notice, or cancel to keep them. Summaries survive leaving Practice Lab but are lost on power-off. Reset does not change mode settings, including the timer, volume or bend target.

### Shared dry input

`Drivers/SAI/MainDSP/sai1_edma.c` (`AudioINHandler`) reads zero-based slot **1** of physical codec SAI1 RX, sign-extends the sample to signed 24-bit PCM and mirrors it to both lanes of the guitar buffer. The DSP reads the even entry of each stereo frame from that buffer before input gain, fades, effects, and USB/looper routing. Nothing is written back. The stock tuner is untouched. Only Picking Coach, Dynamics and Bend Trainer read this tap for analysis; only the first two use the attack detector.

The detector uses a DC-corrected mean absolute envelope in 32-frame cells (~0.73 ms), a fixed noise floor (~−66 dBFS of this envelope), and a rise threshold relative to the recent envelope. A ~36 ms lockout suppresses double triggers but may also suppress very closely spaced real attacks. Analysis ignores mute (including zero master volume), fades, underruns and audio backlog. It drops a partial peak across an invalid block and primes for ~36 ms on recovery; interrupted picking windows do not produce misses. Start and timing-setting edits prime for ~23 ms, so the immediate first practice downbeat is not scored. On a run with count-in, the DSP skips the lead-in PCM and starts priming exactly at the first practice frame; no lead-in notes or misses carry over. The click itself follows the existing output path and mute rules.

### Bend estimator and budget

`MainDSP/Audio/practice_bend.h` averages four consecutive dry samples and removes DC with a one-pole estimate at 11,025 Hz. A fixed amplitude floor (about −63 dBFS after DC removal) marks silence after 96 consecutive decimated samples under the floor (~8.7 ms, plus filter decay and polling). It checks candidate periods with a normalized squared difference over a 160-sample window (~14.5 ms) and up to 161 samples of extra history. A low periodicity error is required. Parabolic interpolation refines each local minimum, and the shortest minimum close to the best is selected: requiring a sufficiently deep match rejects many octave-up errors from strong even harmonics, while preferring the shorter of comparable matches suppresses octave-down errors. A missing fundamental, strongly dominant harmonics, noise, out-of-range input and overlapping notes can still make measurements ambiguous. The supported estimate range is **70–1,200 Hz** (covers standard low E at ~82 Hz and dropped D at ~73 Hz). Capture requires three consecutive reliable estimates within **8 cents peak-to-peak** and freezes their mean; subsequent estimates never update it.

The fixed ring (1,024 floats) keeps the analysis window intact while the DSP checks at most **8 lags × 160 comparisons per 64-frame block**. At the end of each scan there are two bounded passes over cached scores (no PCM search) and at most one `log2f`. The ring, score cache and small state take about **4.7 KiB**; gap/stop resets do not erase the arrays. The pitch work is off outside a running Bends attempt. At 44.1 kHz a block is ~1.45 ms, a scan is 20 blocks (~29 ms), and a clean, already steady note can lock after roughly **115 ms of DSP input** (29 ms to fill history plus three scans). For sustained tracking, updates are ~29 ms apart and observe the window from the start of the scan; allow up to about **120 ms** for a pitch change to be measured with an entirely fresh window and reported (29 ms of history, up to 29 ms until the next scan, 29 ms for that scan and up to 30 ms of polling), but excluding codec, SPI stalls and GUI paint latency. Starting with an attack or an unstable bend can take longer. These are sample-count estimates, not CPU or end-to-end hardware measurements.

## DSP telemetry and polling

**Protocol v7: pair a v7 MCU with a v7 DSP.** Earlier versions, including v6, are incompatible. The 96-byte SPI envelope, checksum and unrelated commands are unchanged. The 27-byte request keeps its layout: offset 11 accepts lead-in for Picking and Dynamics as well as rhythmic training, including the continuous click with no ramp or analysis used by Palm Mute; offsets 21–25 hold the 32-bit take ID; offset 26 accepts volume indices 0–4 (each adds about 6 dB above the original level). Start uses the explicit restart flag and a new ID; renewals, volume changes and Stop reuse that take's ID. A volume change does not change the take revision.

The reply stays at 64 bytes, with live pulses, BPM, lead-in, countdown, pattern position, picking counters, dynamics history and bend fields. Confirmed Stop and timed completion use the analysis fields for final picking counters/latest timing or the last valid bend (no dynamics history, no live position). Offset 48 is the take state (0 none, 1 active, 2 closed by Stop, 3 duration completed, 4 lease expired). Offsets 49–58 carry 64-bit active frames, and 59–63 carry 32-bit complete bars. The new integers use low-group-first base 128 so each byte stays below `0x80`. The frame/bar fields are absolute for one take and are zero in pending and expired replies.

Live replies use coherent completed audio blocks. Revisions reject old snapshots, and the echoed request token matches the reply to its request and take ID. In the DSP foreground, one short IRQ-masked section reads the last completed block and publishes Stop, so the next block cannot add to the stopped take. The DSP retains one Stop reply for a retry (not a history). The MCU credits only increases above that take's previous confirmed frames and bars, then consumes a confirmed final once. Duplicate or missing replies do not double count or roll back stats. Unchanged renewals preserve the clock and live analysis; missing a Dynamics poll does not keep old entries from leaving the rolling history.

While running, including while an editor or selector is open, the panel starts one exchange every 30 ms, measured from the preceding request start. The two 96-byte packets at nominal 15 MHz take about 0.1 ms on the wire, excluding handshakes and processing. The run exchange has a 12 ms timeout; explicit stop attempts use a longer bounded timeout to allow DSP-side recovery. In the analysis modes an unchanged renewal is retried once after 75 ms to allow the DSP SPI timeout/reset to clear. The attack screens retain their previous history during this retry; Bends hides the previous live reading and shows **Waiting for DSP**. A second failure or an ambiguous Start stops the take. Recapture and audio-setting edits close the old take first; if Stop fails or completion/expiry beat the edit, they do not automatically start another one. Any lease expiry clears live analysis and requires another explicit Start. There are no periodic control packets while stopped. Changes to the position, pattern step or countdown invalidate the dot/status strip. The fastest pulse interval is 60 ms (250 BPM, sixteenths).

## Hardware checkpoint

The user approved the behavior and interface of `B2.2.11` on their pedal. The binary was built from `964e159` and has SHA-256 `47a3e244d79c5ea6de378c7dbb4c580cdaf19cea5a60adeb355b62a49baa2ecf`. Use this as the baseline before adding training modes. This is a local hardware checkpoint, not a published release.

## Host check

From the repository root with a native C99 compiler:

```bash
cc -std=c99 -O2 -Wall -Wextra -Werror -pedantic -fsanitize=undefined \
  -fno-sanitize-recover=all Tools/tests/test_metronome.c -lm -o /tmp/test_metronome
/tmp/test_metronome
```

This checks timing and position across audio blocks and lease renewals, all three regular tones and the fixed bell, accent placement, mute, stopping, stereo bounds, lease expiry, versioned payloads and stale telemetry rejection. It also checks both ramp modes, the cap, lead-in exclusion, the sample-counted duration deadline and explicit restart after completion/expiry. Pattern coverage checks every burst/rest combination, four audible/four silent bars in all three meters, exact stereo output at the transitions (including the resumed downbeat), uninterrupted pattern and bar position across renewals and mute, pattern edits, stop/restart from a gap and malformed wire fields. Analysis coverage includes sub-floor noise, codec slot selection in the DSP block interface, isolated and ringing notes, soft vs. strong attacks, empty and rolling history, early/on-time/late matches, missed and extra attacks, one match per pulse, invalid blocks, stop/restart and lease expiry. The suite also checks synthetic bend capture from 73.42 to 1160 Hz (including a dominant second harmonic), refusal to lock to moving pitch or noise, gradual bends without base drift, a negative displacement, undershoot, +200 cents, overshoot, tolerance endpoints, silence, invalid blocks, mute, recapture, expiry and unchanged stereo output. Statistics coverage includes subsecond takes, lead-in exclusion, bars in silent/rest phases and at the exact completion frame, no bars for Bends, Stop and completion snapshots, a lost Stop reply and retry, duplicate/stale/skipped replies, lease expiry and unconfirmed closure, empty takes, last valid bend after invalid input, and reset isolated from settings. Wire coverage includes v7 round trips, v6/v4/v3 rejection, malformed fields and stale tokens/revisions. A count-in test also checks that Picking and Dynamics exclude practice time and attacks up to the exact first practice frame, even when it falls inside a callback. A separate Palm Mute clock test verifies v7 accepts a plain one-bar count-in, with continuous audible subdivision ticks, the practice position and time starting on the following downbeat, and no scoring data. The shared timer tests cover completion across the original eight modes, the two-part cue at the exact deadline, no extra time credited for the cue, and final picking/bend telemetry. Volume tests check the stereo gain steps without resetting the timer and cue cancellation/mute. These are host snapshots, not tests of the physical SPI bus.

The full native C suite passed with GCC 14 and UBSan. Both cores compiled and linked using `ampero-mini-gnu:noble` as in [BUILD.md](BUILD.md), with the tracked plus unignored working-tree files streamed into the container (not `git archive HEAD`, which excludes the uncommitted changes). `make test` passed all three Python packer unit tests. These host checks do not install firmware.

## On-device checks still needed

- Open Practice Lab in Spanish, English, and a third language (English fallback). Verify all nine tiles open the matching screen, with legible labels in every theme. Check Start/Stop and selectors in each mode (plus Training where applicable). Check selection highlighting, Cancel, and no tap-through.
- On a fresh boot, confirm **Metronome** has no Training editor and **Speed Trainer** increases by 3 BPM on the downbeat after four practice bars without exceeding 250 BPM. Set different selections in all nine practice modes (including the bend target, and duration/lead-in where applicable). Switch between them and leave/re-enter Global; each mode should retain only its own selections, remain stopped on entry, and reset on power cycle.
- In Speed Bursts, count the click and rest pulses at different subdivisions; check that the phase and counters agree by ear and that the rate and duration update. For example, 120 BPM with four pulses per beat and a four-pulse burst gives 8.0 notes/s and 500 ms.
- In Silent Click, count the four audible and four silent bars at more than one meter and subdivision. Watch the indicators advance in silence and listen for the first click to land on beat one (with the bell when enabled). Repeat with output mute.
- In Exercises, check alignment and legibility of all seven six-string tabs and the two-column selector in ES/EN. Switch exercise while playing and verify continuous accompaniment; change tempo or subdivision and verify the restarted click. Confirm there is no scoring or analysis.
- While clicking in each mode, use **Back** to return to Practice Lab and verify immediate silence without reopening another screen. Use Lab **Back** to return to Global. Enter the stock tuner while a click is playing and a Training picker is open; verify that the click stops, no discarded draft survives, and no Practice Lab overlay remains when returning to Global.
- While running, change the draft, cancel the picker, and leave via **Back**: the current run should keep its pace and countdown. Apply a changed plan and verify the first lead-in from the DSP, a restart at the starting BPM, and no restart when applying unchanged values.
- Try bar and minute ramps with an increase that would overshoot the cap, and a timed session with a lead-in. Verify the audible downbeats and displayed BPM agree, practice time starts after the lead-in, and completion silences the output and clears the active dots. Repeat with mute on, and leave via Back or the tuner during lead-in/practice.
- Confirm the dry tap on the pedal: pluck the guitar with effects bypassed and engaged, then feed USB/looper/drums alone with the guitar disconnected. Only the physical guitar input should produce attacks.
- Measure the physical input/output offset with a loopback or simultaneous recording of a known transient and the audible click. Check for fixed bias and jitter across presets and decide whether a calibration offset is needed before trusting the timing bands on hardware.
- In **Picking Coach**, check on-time, missed and extra counts against played examples, then Stop or use Back and compare the latest result in Statistics. In **Dynamics**, check the noise gate, sensitivity, eight-attack order and level differences with different guitars and pickup levels, quiet notes, sustained chords and rapid repeated strokes. Test preset changes and mute/unmute for spurious attacks or misses. Confirm Dynamics does not create a score in Statistics.
- Check for audible cuts and measure DSP headroom with heavy presets, looper and USB active, comparing analysis off and all three analysis modes. Confirm the stock tuner still behaves the same.
- In Bend Trainer, check base stability and octave errors on real strings from different pickups and levels, low strings, noisy input and palm muting. Compare settled displacement against an external tuner/reference; record the string and screen together to measure visual latency and verify that loss of signal and Recapture hide old values. Check noise-floor sensitivity, heavy presets for audio dropouts, RAM-only target behavior, and Stop/Back while a note is ringing.
- In **Palm Mute**, verify all six pattern buttons and the live cursor in ES/EN. Check the default count-in lasts a full 4/4 bar with no highlighted step, the first practice downbeat highlights the first symbol, and the cursor wraps each beat and clears on Stop, completion or link loss. Also check for skipped highlights at 250 BPM. Confirm that dots still click, changing the pattern mid-run does not reset the clock, and the footer summary reports only practice time and complete bars.
- In **Statistics**, verify that opening a mode's footer summary (including on a fresh boot) starts no click or analysis and shows no invented picking/bend results. Compare accumulated time/bar counts after short takes, a timed completion, lead-in-only Stop, a Silent Click silence block, a Speed Bursts rest, and Bends (time only). Compare the stored bend after release/Recapture with the last valid measurement, then confirm a take without a valid measurement does not overwrite it. Exercise Stop, Back, switching modes and an audio-setting edit while active. Cancel Reset and verify the summary remains; confirm Reset and verify all mode settings remain. Leave and re-enter Global, then power cycle to check the RAM-only lifetime.
- Check Picking and Dynamics with the default one-bar count-in, zero and four; play during the count-in and verify no hits, misses or levels appear until practice starts. In each mode, set a short timer, open Info and Statistics while it runs, and verify that the countdown continues during both. Compare all five volume steps during a take (including a high-output preset at the highest steps), then confirm the click stops at zero and the cue plays once (also in Bends), without a cue on manual Stop. Repeat under mute. Reset one mode and verify the others' stats are unchanged.
- Simulate a stalled/missing SPI reply and a lost Stop ACK. Verify the summary never duplicates a take, marks an unconfirmed end if both Stop replies are lost, and keeps the previous confirmed analysis results. Check Stop/Back latency, clarity of the link status, and rendering responsiveness. Host checks do not exercise the touchscreen, physical SPI link, audio headroom, or perceived click volume.
