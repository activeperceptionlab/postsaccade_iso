# Bundled MATLAB psignifit 4

Upstream: https://github.com/wichmann-lab/psignifit

Commit: `5f7241f6288c7dd3e1b34353118ca919ad28e51b` (same copy as the postsaccade2 repo).

The upstream MATLAB source is included unchanged in `psignifit4/` under its
GPL-3.0-or-later license (`psignifit4/LICENSE`), with the private helpers. The
upstream `demo_*.m`, `generateTests.m` and `tests/` were left out; they are not
needed for fitting. No installation is required on the lab computer.

Used by `analysis/quickThreshold_iso.m`, which fits a 2AFC cumulative Gaussian
and reads the observed 75%-correct contrast with `getThreshold(result,0.75)`.
`threshPC` refers to the unscaled sigmoid, not observed percent correct.

Threshold documentation:
https://github.com/wichmann-lab/psignifit/wiki/How-to-Get-Thresholds-and-Slopes
