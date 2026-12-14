# postsaccade_iso

EyeRIS task for reporting the direction of a brief Gabor tilt after a saccade,
with **one Gabor location tested in isolation per run**. The participant fixates
a cross on the left, hears a go tone, and saccades to screen center. At an
assigned delay after the saccade lands, the tested Gabor (central or
peripheral) briefly tilts and reverts; the participant reports the tilt
direction. Run either an adaptive PEST staircase or a fixed contrast.

This task is a clone of `postsaccade2`. Rendering (one full-screen shader adding
the Gabor signal to the 1/f noise texture), gaze checks, timers, recalibration,
audio cues, the PEST helper, event IDs, noise loading, and gamma are unchanged
except as listed below.

## Differences from postsaccade2

1. **`testLocation` setting** (integer, source default `0`): `0` = central
   Gabor, `1` = peripheral Gabor. Applies to PEST and fixed mode. Any other value
   stops the launch. It is printed in the startup console lines and saved as run
   variable `testLocation` and per-trial stream `testLocation`.
2. **One visible Gabor.** The untested location's shader contrast is always 0,
   so it is not drawn. The tested Gabor keeps its position, contrast, tilt angle,
   tilt duration, and jitter setting. The untested Gabor's random walk never runs.
3. **Central saccade target when testing the periphery.** With
   `testLocation=1`, a solid black square at screen center is the saccade target.
   Its side is `targetSquareSize` (default 20 arcmin), slightly larger than the
   15-arcmin left fixation cross. It is not shown during recalibration (only the
   black recalibration cross, plus the red gaze cross when tracking, is at
   center). When Y starts the trial, the left fixation cross appears and the
   center switches from the recalibration cross to the square in the same frame.
   The square stays up through the trial and the inter-trial interval and is
   removed when the next recalibration begins.
   With `testLocation=0` the central Gabor is the target, as before. Gaze windows are unchanged: 45 arcmin
   at the left cross, 30 arcmin at center.
4. **No location judgment.** After the tilt response (or its timeout) the trial
   is saved. No location outlines or location buttons.
5. **Conditions.** Shuffled balanced blocks of two (CCW, CW) at the tested
   location. `trialCondition` codes are unchanged: 1 center/CCW, 2 center/CW,
   3 periphery/CCW, 4 periphery/CW.
6. **Delays.** `pestDelayFraction` source default is now `0.75`. In PEST mode,
   exactly `round(staircaseTrialsPerLocation * pestDelayFraction)` of the
   planned trials fall in the tested location's middle delay bin. Fixed mode
   draws uniform integer delays from 0 to
   `500 - waitDuration - orientationDuration` ms. The 500 ms
   saccade-to-prompt interval is unchanged.
7. **One PEST track.** Only the tested location's staircase exists.
   The `staircase...PerLocation` keys now describe that single location. The run
   ends at the first even trial number at or after `staircaseTrialsPerLocation`
   once the track has finished (valid-response target or eligible-attempt limit
   reached). The hard ceiling is `staircaseMaxAttemptsPerLocation`, rounded up to
   an even number. The contrast key matching `testLocation` is used:
   `pestCenterContrast`/`fixedCenterContrast` for 0,
   `pestPeripheralContrast`/`fixedPeripheralContrast` for 1.
8. **Recording.** All postsaccade2 stream and variable names and types are kept.
   Untested-location contrast fields are 0 (the value the shader used).
9. **Console.** Every line describes only the tested location.

## Build and launch

Build the `postsaccade_iso` target in the lab EyeRIS/CLion environment (Linux
EyeRIS SDK required). The build installs the plugin and `assets/` into the EyeRIS
jobs directory, replacing the previous install. Keep recordings elsewhere.

Set properties in the Insight protocol's `default_configuration.custom` for the
job `postsaccade_iso`. **Saved protocol values override C++ defaults**
(`include/postsaccade_iso_configuration.hpp`). Before confirming the first
recalibration, check the startup lines: test location, mode, contrast, delay
range, and trial counts.

### PEST (calibration) example

```json
{
  "debug": false,
  "testLocation": 1,
  "contrastCalibration": true,
  "gaborCPD": 8.0,
  "noiseBackgroundContrast": 0.3,
  "pestPeripheralContrast": "1.0",
  "pestMinContrast": "0.0",
  "pestMaxContrast": "1.0",
  "pestDelayFraction": 0.75,
  "staircaseTrialsPerLocation": 200,
  "staircaseMaxAttemptsPerLocation": 220
}
```

The four PEST contrast keys are text fields holding decimal fractions, as in
postsaccade2. With these defaults the track needs 150 valid middle-bin responses
(at most 165 eligible attempts). The run normally ends at trial 200, and never
exceeds 220 trials. At the end the console suggests a fixed contrast (reversal
mean) for the tested location if the track passed the quality checks.

### Fixed-contrast example

```json
{
  "debug": false,
  "testLocation": 0,
  "contrastCalibration": false,
  "numTrials": 200,
  "gaborCPD": 8.0,
  "noiseBackgroundContrast": 0.3,
  "fixedCenterContrast": 0.25
}
```

## Controls

| Phase | Joypad (both modes) | Keyboard (`debug=true` only) |
| --- | --- | --- |
| Recalibration offset | D-pad moves; Y confirms | Arrows move; Space confirms |
| Tilt judgment (after response tone) | L1 = counterclockwise; R1 = clockwise | Left = counterclockwise; Right = clockwise |

Joypad uses button release events. A missing tilt response is saved as `99`.
Counterclockwise means the stripe tops lean left (code 1); clockwise, right
(code 0).

## Trial sequence

1. **Recalibration**: noise and the tested Gabor appear (`stimOn`). Align the
   red gaze cross to the central black cross, then confirm with Y.
2. **Fixation**: the left fixation cross appears after Y; when `testLocation=1`
   the central black cross is replaced by the target square at the same moment.
   After 400 ms, gaze must enter 45 arcmin of the left
   cross within `leftFixationTimeout`; otherwise return to recalibration.
3. **Go tone** and saccade: gaze must reach 30 arcmin of center within
   `saccadeDuration`; otherwise the same condition is retried after the
   inter-trial interval.
4. **Delay**: `waitDuration` (3 ms), then the assigned delay.
5. **Tilt**: the tested Gabor tilts for its orientation duration
   (center 25 ms, periphery 50 ms by default), then reverts. A complementary
   wait completes 500 ms from saccade landing.
6. **Response tone** and tilt-response window (`responseDuration`).
7. **Save**: left cross hidden, trial streams saved, PEST updated; 500 ms
   inter-trial interval with the stimulus (and target square) still shown.

`debug=true` skips gaze checks (records failure events and continues) and
enables the keyboard.

## Events

| ID | Event | ID | Event |
| --- | --- | --- | --- |
| 1 | recalOff | 11 | changeOn |
| 2 | fixOn | 12 | changeOff |
| 3 | fixationVerified | 13 | tiltPrompt |
| 4 | fixationFailed | 14 | tiltResp |
| 5 | stimOn | 15 | tiltTimeout |
| 6 | stimOff | 16-18 | reserved (postsaccade2 location events; never emitted) |
| 7 | saccadeVerified | 19 | saccadeCueRequest |
| 8 | saccadeFailed | 20 | responseCueRequest |
| 9 | delayOn | | |
| 10 | delayOff | | |

Cue events mark request time, not acoustic onset.

## Data

Export the EyeRIS recording to MAT. One entry per saved trial in each stream.
Key fields:

| Field | Meaning |
| --- | --- |
| `testLocation` (stream and run variable) | 0 center, 1 periphery |
| `changeLocation`, `staircaseLocation` | Always equal to `testLocation` |
| `gaborContrast_fraction` | Presented contrast of the tested Gabor, before the PEST update |
| `tiltResponse`, `tiltCorrect` | 1 CCW / 0 CW / 99 omitted; correctness |
| `postSaccadeDelay_ms` | Assigned delay after `waitDuration` |
| `staircaseActive`, `contrastCalibration`, `gaborCPD` | PEST eligibility, mode, spatial frequency |
| `gaborCenter...` / `gaborPeriphery...` contrast fields | Untested location is 0 |
| `locationResponse`, `locationCorrect` | Kept for compatibility: always 99 and false |

Run variables keep the postsaccade2 names, including `centerMaxDelay_ms`,
`peripheralMaxDelay_ms`, `waitDuration_ms`, `stimulusInterval_ms`, and both
orientation durations. Per-location PEST summaries (`threshold...`,
`reversalMeanContrast...`, `thresholdReady...`, etc.) hold real values for the
tested location only. The untested location has -1 estimates, false flags,
0 counts, and a start/fixed contrast of 0. `centralGaborJitter` and
`peripheralGaborJitter` record effective jitter, which is always false for the
untested location.

## Quick threshold analysis (MATLAB)

After each PEST run, export the recording to MAT, open
`analysis/quickThreshold_iso.m` in MATLAB, press **Run** and select the file.
No setup is needed: the script adds `analysis/` and the bundled
`external/psignifit4` to the path itself.

- **Location** is detected from the recording (`testLocation` stream, checked
  against the run variable). A postsaccade2 recording with both locations is
  rejected.
- **Fit**: active PEST trials with a tilt response (`staircaseActive == 1`,
  `tiltResponse` 0/1), pooled at exactly equal presented contrasts. psignifit 4
  fits a 2AFC cumulative Gaussian (guess rate 0.5, lapse estimated). The
  threshold is the contrast at **75% correct** as observed, including lapse
  (`getThreshold(result,0.75)`).
- **Console**: location, CPD, valid PEST trials, contrast levels, threshold,
  lapse, whether the threshold is extrapolated, trial counts per delay bin, and
  the JSON lines for a fixed-contrast run at that threshold (`testLocation`
  plus the matching `fixedCenterContrast` / `fixedPeripheralContrast`).
- **Uncertainty**: the console also prints a 95% posterior credible interval
  for the threshold. It is wide because PEST concentrates trials near threshold,
  which leaves the slope poorly constrained. Limiting the lapse rate to 0–10%
  narrows it by only 5–8%. In simulations of the task's PEST (75 valid
  responses) its median width was about 0.4 contrast, while the estimate itself
  had an RMS error of about 13–17% of the true threshold. Use it as a sanity
  bound, not as precision. Expected precision by run length is in the table
  below.

  | Valid PEST responses | ≈ Total trials | RMS error (% of threshold) |
  | --- | --- | --- |
  | 50 | 70 | 15–16 |
  | 75 | 100 | 13–17 |
  | 100 | 135 | 12–15 |
  | 150 (default) | 205 | 8–11 |
  | 200 | 270 | 7–8 |

  Simulated observer: Weibull, slope 3, 2% lapse; 40 sessions per cell; true
  thresholds 0.06 (center) and 0.18 (periphery). Valid responses =
  `staircaseTrialsPerLocation × pestDelayFraction`.
- **Figure** (`<recording>_threshold.png`, saved next to the MAT file, house
  style from `FIGURES.md`):
  - Left: the fitted function, with data grouped into up to 8 equal-count
    contrast bins (display only, no error bars); dot area shows
    trials per bin. A yellow point marks the 75% threshold.
  - Right: the contrast presented on each PEST trial, with a dashed line at the
    threshold.
  - Colours: central `#087F82` (teal), peripheral `#BC502D` (burnt orange).
- **Fixed-contrast runs**: the script prints tilt accuracy overall and per
  delay bin, and skips the fit.

**Validation.** The script was run on simulated recordings from a MATLAB port
of this task's `ContrastStaircase` (same Wald rule, step logic and defaults).
The simulated observer was a Weibull with 2% lapse; 75% of delays fell in the
middle bin, and the run ended after 75 valid responses. Over 40 simulated
sessions per location, the estimated threshold matched the true one: true 0.060,
median 0.062 (IQR 0.057–0.066) for center; true 0.180, median 0.181 (IQR
0.165–0.199) for periphery. Every fit succeeded. `figs/simulated_*_threshold.png`
are example outputs.
