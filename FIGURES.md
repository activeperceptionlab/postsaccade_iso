# FIGURES.md: figure standards for Claude

**Claude: apply everything in this file to every figure you make in this folder, including quick
"just to take a peek" plots.** No figure is exempt. After saving a figure, open the PNG and check
it against the checklist at the bottom before showing it to the user.

Source: the house style of https://github.com/ChenLiu-1996/figures4papers (Chen Liu, Yale;
figures published in *Nature Machine Intelligence*, ICML, NeurIPS). The repo's rules
(`scientific-figure-making/SKILL.md`, `references/design-theory.md`, `references/common-patterns.md`)
are written for matplotlib. They are summarised and translated to MATLAB below, with the
equivalent Python preset at the end.

---

## 1. Rules

### Typography: fonts must be BIG
- Sans-serif: **Arial** (Helvetica if present). Never the default Times/Lucida.
- **Fonts must be big: at least 2× what "looks fine" on screen.** 16 pt on a 10-inch-wide figure was
  judged far too small. On figures 8–16 in wide use: base text **32 pt** (ticks, legends,
  colorbars), axis labels **36 pt**, panel titles **38 pt bold**, figure title **40 pt bold**, values
  printed on bars **30 pt**. **Nothing below 28 pt.** Equivalently, base text height should be at least
  about 1/25 of the figure width.
- Scale line weights with the type: axis lines **4 pt**, data lines **3 pt**, bar edges and error bars
  **2.5 pt**, markers about 10 pt.
- Big fonts force simpler figures: fewer panels, fewer labels, shorter text. If text doesn't fit,
  **simplify the figure** (fewer categories, a summary instead of every point, details moved to the
  reply). Don't shrink the fonts.

### Axes and lines
- Only the left and bottom axis lines (`Box off`). Ticks point **out**. No grid (or a minimal one).
- **Axis lines 4 pt.**
- **Axis lines are always thicker than data lines.** Data lines 3 pt; error bars and bar edges 2.5 pt.
- Set explicit y-limits. Bars start at 0. For line plots, tighten limits to the relevant range.

### Bars
- **Black edges** (2.5 pt) on every bar.
- Print the value above each bar.
- Show sub-conditions of one item with a **tint of the same colour** (ablation style: light =
  baseline/sub-condition, full colour = main), not a new hue. Hatching is fine for print-safety.
- Keep category tick labels **horizontal**. Split long names across lines (`\newline`). Don't let
  MATLAB auto-rotate them.

### Lines and uncertainty
- 2–4 series per axis.
- Show uncertainty as a **shaded band** (`patch`/`fill_between`, alpha about 0.2–0.25), not error-bar clutter.
- Markers are optional; keep them small.

### Legends
- **No frame.** Never on top of data.
- Prefer a shared legend above the panels (`lg.Layout.Tile = 'north'` in a `tiledlayout`), a
  `'northoutside'` legend with `NumColumns`, or a dedicated legend panel (an axes with `axis off`).

### Colour: semantic palette (keep the same mapping across all figures of a project)
| Role | Hex |
|---|---|
| Key / proposed method | `#0F4D92` (main), `#3775BA` (secondary) |
| Improvements, positive variants | `#DDF3DE`, `#AADCA9`, `#8BCF8B` |
| Alternatives, baselines, contrasts | `#F6CFCB`, `#E9A6A1`, `#B64342` |
| Neutral / reference | `#CFCECE`, `#767676`, `#4D4D4D`, `#272727` |
| Single highlight / call-out | `#FFD700` |
| Extra accents (sparingly) | teal `#42949E`, violet `#9A4D8E`, magenta `#EA84DD` |

Record the project's mapping (which method gets which colour) in that project's CLAUDE.md.

### Layout
- Keep panels consistent: same fonts, line widths, colour mapping and y-range when comparing.
- Short panel titles. Put details (n, settings, caveats) in the caption, the console output or the
  reply, not in long titles.
- Tighten whitespace. For many-metric comparisons, a wide canvas (width about 3–4× height) reads
  left to right.
- Image panels: no axes or ticks, `axis image`, a colorbar with a labelled unit where values matter.

### Export
- **Export PNG only for now** (300 dpi, white background; 600 dpi for very dense bar panels).
  **Do not export PDF, SVG or any other format** unless the user asks.
- Exception: **animated GIFs** when the user asks for an animation (see section 4).

### Honesty in labels
- Every axis gets a quantity and a **verified** unit. If a unit isn't documented or derived, say so
  (for example "(software units)") rather than guessing.
- Put n and the error-bar definition (for example "95% CI") in the caption or reply.

---

## 2. MATLAB helpers (copy into the analysis folder)

Create these three files once per project and call them from every plotting script.

### `pubStyle.m`
```matlab
function S = pubStyle()
%PUBSTYLE Publication figure style (figures4papers house style, MATLAB port).
S.font       = 'Arial';
S.fs         = 32;     % base: tick labels, legends, colorbars (BIG: never below 28)
S.fsLabel    = 36;     % axis labels
S.fsTitle    = 38;     % panel titles
S.fsSuper    = 40;     % figure title
S.fsAnnot    = 30;     % values printed on bars
S.axesLW     = 4;      % spines: always thicker than data lines
S.dataLW     = 3;      % data lines
S.edgeLW     = 2.5;    % bar edges, error bars
S.markerSize = 10;

hex = @(h) sscanf(h(2:end), '%2x%2x%2x', [1 3]) / 255;   % returns double in [0,1]
S.c.blueMain   = hex('#0F4D92');  S.c.blueSec   = hex('#3775BA');
S.c.green1     = hex('#DDF3DE');  S.c.green2    = hex('#AADCA9');  S.c.green3 = hex('#8BCF8B');
S.c.red1       = hex('#F6CFCB');  S.c.red2      = hex('#E9A6A1');  S.c.redStrong = hex('#B64342');
S.c.neutral    = hex('#CFCECE');  S.c.gray      = hex('#767676');
S.c.darkGray   = hex('#4D4D4D');  S.c.nearBlack = hex('#272727');
S.c.highlight  = hex('#FFD700');
S.c.teal       = hex('#42949E');  S.c.violet    = hex('#9A4D8E');

S.tint = @(c, a) a * c + (1 - a) * [1 1 1];   % tint toward white (ablation style)

set(groot, 'defaultAxesFontName', S.font, 'defaultTextFontName', S.font, ...
    'defaultLegendFontName', S.font, 'defaultColorbarFontName', S.font);
end
```

### `stylePubAxes.m`
```matlab
function stylePubAxes(ax, S, isImage)
%STYLEPUBAXES Left/bottom spines, thick axis lines, outward ticks, large Arial text.
%   stylePubAxes(ax, S, true) for image axes (no spines or ticks).
if nargin < 3, isImage = false; end
for a = ax(:).'
    set(a, 'FontName', S.font, 'FontSize', S.fs, 'LineWidth', S.axesLW, ...
        'TickDir', 'out', 'Box', 'off', 'Color', 'w', 'Layer', 'top', ...
        'XColor', S.c.nearBlack, 'YColor', S.c.nearBlack, 'TickLength', [0.015 0.015]);
    grid(a, 'off');
    a.XLabel.FontSize = S.fsLabel; a.YLabel.FontSize = S.fsLabel;
    a.Title.FontSize  = S.fsTitle; a.Title.FontWeight = 'bold';
    if isImage
        set(a, 'XTick', [], 'YTick', [], 'XColor', 'none', 'YColor', 'none');
    end
end
end
```

### `exportPubFigure.m`
```matlab
function exportPubFigure(fig, outBase)
%EXPORTPUBFIGURE Save as a 300-dpi PNG (white background). PNG only for now.
set(fig, 'Color', 'w');
exportgraphics(fig, [outBase '.png'], 'Resolution', 300, 'BackgroundColor', 'white');
fprintf('Saved %s.png\n', outBase);
end
```

### Usage patterns
```matlab
P   = pubStyle();
fig = figure('Visible', 'off', 'Color', 'w', 'Units', 'inches', 'Position', [0 0 12 5.8]);
tl  = tiledlayout(fig, 1, 2, 'TileSpacing', 'compact', 'Padding', 'compact');

% --- Bars: tint = sub-condition, full colour = main, black edges, values on top
ax = nexttile(tl); hold(ax, 'on');
b  = bar(ax, M, 0.8, 'grouped', 'EdgeColor', 'k', 'LineWidth', P.edgeLW);   % M: nGroups x 2
b(1).FaceColor = 'flat'; b(2).FaceColor = 'flat';
for g = 1:size(M, 1)
    b(1).CData(g, :) = P.tint(col(g, :), 0.45);
    b(2).CData(g, :) = col(g, :);
end
for k = 1:2
    errorbar(ax, b(k).XEndPoints, M(:, k), E(:, k), 'k', 'LineStyle', 'none', 'LineWidth', P.edgeLW);
    text(ax, b(k).XEndPoints, M(:, k) + E(:, k), compose('%.2f', M(:, k)), ...
        'HorizontalAlignment', 'center', 'VerticalAlignment', 'bottom', 'FontSize', P.fsAnnot);
end
set(ax, 'XTick', 1:size(M, 1), 'XTickLabel', {'Method\newlineA', 'Method\newlineB'});
stylePubAxes(ax, P);
set(ax, 'XTickLabelRotation', 0, 'TickLabelInterpreter', 'tex');   % after styling

% --- Line + shaded 95% CI
ax = nexttile(tl); hold(ax, 'on');
patch(ax, [x fliplr(x)], [m + e, fliplr(m - e)], P.c.blueMain, 'FaceAlpha', 0.22, ...
    'EdgeColor', 'none', 'HandleVisibility', 'off');
plot(ax, x, m, '-o', 'Color', P.c.blueMain, 'LineWidth', P.dataLW, ...
    'MarkerSize', P.markerSize, 'MarkerFaceColor', P.c.blueMain);
stylePubAxes(ax, P);

% --- Shared, frameless legend above the panels; figure title
lg = legend(ax, {...}, 'Orientation', 'horizontal', 'Box', 'off', 'FontSize', P.fs);
lg.Layout.Tile = 'north';
title(tl, 'Short title', 'FontSize', P.fsSuper, 'FontWeight', 'bold', 'FontName', P.font);

exportPubFigure(fig, fullfile(figDir, 'name'));
```

---

## 3. MATLAB pitfalls (each one has bitten before)

- **Square image panels next to labelled data axes shrink in `tiledlayout`**: every tile reserves
  space for the widest neighbour's labels. For image grids, place axes manually in inches:
  `axes(fig, 'Units', 'inches', 'Position', [x y w h])`. Set colorbar `Units`/`Position`, re-set the
  axes `Position` after creating the colorbar, and use `sgtitle(fig, ...)` for the figure title.
- **A `'northoutside'` legend lands above an axes title.** Use `sgtitle` (or `title(tl, ...)`) for the
  title instead.
- **Category tick labels auto-rotate** when crowded. Set `XTickLabelRotation = 0` after styling and
  split labels with `\newline` (TeX interpreter).
- **TeX gaps:** `\minus` is not TeX (it prints literally). Use `-` or a Unicode minus. Escape
  underscores (`Yang\_0`) in titles.
- **You can't index a literal in MATLAB:** `'XY'(c)` is a parse error that stops the whole script. Assign it
  first: `XYc = 'XY'; XYc(c)`.
- **Hex literals like `0x9A` are integers (`uint8`)**, and `[0x9A ...]/255` silently rounds. Use
  `[154 77 142]/255` or the `hex()` helper.
- **A shaded `patch` taller than the data** (for example a highlight band to 1e3) stretches the y-axis.
  Compute the y-limit first and draw the band to that limit.
- **Heavily overlapping integer-valued scatter** (pixel offsets) reads as clutter, and smoothers
  (LOESS) on top didn't help (user rejected it). Prefer a summary: bin x into a few meaningful
  ranges and show mean ± 95% CI per bin (bars with black edges, n under each tick label). Report fit
  details (correlations, breakpoints) in the reply, not on the figure.
- **Pixel-level difference maps that are almost all zero are invisible** at print size. Summarise as a
  bar chart of the share of pixels at each difference value.
- Headless runs: `figure('Visible','off')`. `exportgraphics` needs R2020a+, `tiledlayout` R2019b+,
  `lg.Layout.Tile` R2020b+.
- **`imagesc(ax, x, y, M, [lo hi], 'AlphaData', A)` errors** ("Incorrect number of arguments"). Drop the
  colour limits from the call and set them afterwards with `caxis(ax, [lo hi])` (`caxis` still works in
  R2024b and is available in R2021b; `clim` is R2022a+).
- **You can't index a function call's output:** `f(k)(:,1)` is invalid. Use a small helper
  (`minCol(C)`) or assign it first.
- **Crowded numeric tick labels on a narrow axis auto-rotate** too. Set `XTickLabelRotation = 0` after
  `stylePubAxes` and widen the tick step (e.g. 10 → 20 → 40 px as the range grows).
- **Odd tick values** (e.g. −37, 13, 63) come from data-driven ranges. Put ticks at multiples of a round step
  (`roundTicks(v, step)` in `plotSimCondition.m`). For near-flat traces, round the centre of the y-range
  so the end ticks are round too (`paddedLimits`).
- **Outlier points stretch a zoom panel** (e.g. one failed strip 100 px away). Cap the panel range around
  the median and let the outlier clip, rather than letting it make every other point unreadable.

---

## 4. Animations (GIF)

Made in MATLAB (never Python). Reference implementation: section 5 of `Analysis/plotSimCondition.m`.

- **One figure, redrawn each step:** `fig = figure('Visible','off', 'Units','inches', 'Position',[0 0 W H])`,
  then for each step `clf(fig)`, rebuild every axes (manual inch positions, same as stills), and grab the frame:
  ```matlab
  im = print(fig, '-RGBImage', '-r80');            % 80 dpi keeps a 22.5x8 in GIF about 1800x640 px
  [ind, cmap] = rgb2ind(im, 256, 'nodither');      % 'nodither' keeps flat colours clean
  delay = 0.6; if s == nSteps, delay = 3; end      % 0.6 s per step; hold the finished frame 3 s
  if s == 1, imwrite(ind, cmap, gifFile, 'gif', 'LoopCount', Inf, 'DelayTime', delay);
  else,      imwrite(ind, cmap, gifFile, 'gif', 'WriteMode', 'append', 'DelayTime', delay); end
  ```
- Same type sizes and line widths as stills (`pubStyle`, `stylePubAxes`). The font rules apply at the
  figure's inch size, not the GIF's pixel size.
- **Fixed axes for the whole animation.** Compute every limit (ref crop, edge-panel x-range, NCC window,
  trace y-range) once from all steps before the loop, so nothing jumps between frames.
- **Build up, don't replace:** earlier items stay visible in a light tint (`S.tint(colour, 0.5)`, width 2),
  and the current item is full colour and thicker (`S.dataLW + 1`). The trace panel grows point by point
  against the full truth line drawn from the start.
- **Trail of peaks on a fixed map** (`opts.nccTrail`, approved): a fixed square window around all of the
  frame's NCC peaks, with the current strip's map filled into it (NaN outside the stored map →
  `'AlphaData', ~isnan(M)` on a white axes background). A white line joins the peaks in order, earlier peaks
  are white dots with dark edges, and the newest peak is a yellow circle with its number beside it.
- **Colour key in animations** (same in every GIF):
  - blue `blueSec`: where NCC placed the strip (measured). The current strip is darker and thicker,
    and earlier strips are a light tint.
  - red `redStrong`: the true (rotated) strip outline, torsion runs only.
  - white dashed line: the frame at zero eye motion.
  - yellow `#FFD700`: only the newest NCC peak (blue would vanish on parula) and, in traces, the truth line.
  - In the trace panel, X is blue circles, Y is gray squares, truth is yellow dashed and the expected value
    (translation + rotation) is red dotted.
- After writing, open the GIF and check a middle frame (`[im,map] = imread(gif, k)`) against the checklist.

## 5. Simulation figure package (layouts)

`plotSimCondition('<cond>')` writes one approved set per condition to `FIGURES/simulation/<cond>/`. Reuse it
for every new condition (it reads `Simulated data/<cond>/sim_<cond>_traces.mat`), and keep the layouts
below for any new figure of this kind.

| File | Size (in) | Layout |
|---|---|---|
| `simMosaic_<cond>.png` | 18 × 7.4 | 3 image panels at manual inch positions (5.4 in square, x = 0.3/6.3/12.3): the reference with the example frame's true strip outlines (yellow, rotated if torsion); the example frame with strip boundaries (blue) and a yellow zoom box; a 64-px zoom with a white 24-px scale bar. |
| `simNCC_<cond>.png` | 18 × 7.6 | Lag map of strip 8 (parula, `YDir normal`, yellow peak circle, ticks at multiples of 25, colorbar "NCC" placed in inches), plus the X (blue) and Y (gray) profiles through the peak vs "Distance from peak (px)", with a `northoutside` legend. The second axes start at x = 12.0 in, so the colorbar label clears its y-label. |
| `simTraces_<cond>.png` | 18 × 10 | 2×2 `tiledlayout`: rows X/Y. Left = all frames, right = a 3-frame zoom around the example frame (markers, dotted frame boundaries). **The zoom panels share one y-range for X and Y.** Measured blue, truth yellow dashed drawn on top, translation + rotation red dotted (torsion only). Shared legend in the north tile, with `ItemTokenSize = [60 18]` and trailing spaces to separate entries. |
| `simError_<cond>.png` | 18 × 7.2 | Measured − true over time (X blue, Y gray), and the mean by strip position with a 95% CI band (a sawtooth would show as a trend across strips). Symmetric y-limits, minimum ±0.1 px. |
| `simTorsion_<cond>.png` | 18 × 7.2 | Torsion runs only: the injected angle over time (red; symmetric limits and a zero line if it goes negative), and the within-frame X slope vs frame torsion with the expected −h·sinθ line. |
| `simNCC_animation_<cond>.gif` | 22.5 × 8 at 80 dpi | One strip per step for the example frame. (a) The reference crop in frame coordinates (6.6 in square; pad 25 px, 75 with torsion), clipped to the crop, with strips so far at their measured positions. (b) "Left edge": the same view with x stretched (2.3 × 5.6 in, range capped at 80 px), so the staircase of strip edges is the X trace. (c) NCC peaks trail (4 in square). (d) The trace so far (3.3 × 4.0 in, `northoutside` legend). |

Layout lessons that apply to all figures:
- Put square image panels next to labelled axes at **manual inch positions**, not in `tiledlayout`
  (section 3). Re-set the axes `Position` after adding a colorbar or a `northoutside` legend, since
  both shrink the axes.
- Leave about 1.6 in to the left of any labelled axes for 36-pt y-labels and 32-pt ticks, and about
  1.4–1.7 in below for x-labels.
- Panel titles are 1–4 words (`'Left edge'`, `'NCC peaks'`, `'Frames 55-57'`). Numbers and settings go
  to the console (`fprintf` with a `[<cond>]` prefix) and the reply.
- When two panels show the same quantity (X and Y drift, conditions), give them the same axis range.

---

## 6. Python equivalent (from the repo)

```python
PUBLICATION_RCPARAMS = {
    "font.family": ["Arial", "Helvetica", "DejaVu Sans", "sans-serif"],
    "font.size": 32,            # BIG: never below 28 (repo default of 16-24 judged too small)
    "axes.spines.right": False,
    "axes.spines.top": False,
    "axes.linewidth": 4,        # thicker than data lines (3)
    "legend.frameon": False,
    "svg.fonttype": "none",
}
# Bars: edgecolor="black", linewidth=1.5-3; values via ax.text above bars.
# Uncertainty: ax.fill_between(x, lo, hi, alpha=0.2).
# Finish: fig.tight_layout(pad=2); fig.savefig(name + ".png", dpi=300)   # PNG only for now
```

---

## 7. Checklist (open the PNG, or a middle GIF frame, and check every item before showing it)

1. Text is BIG: base ≥ 32 pt and nothing below 28 pt at the figure's real size (8–16 in wide), in Arial or
   Helvetica. If it looks merely "fine", it's too small.
2. Axis lines visibly thicker than every data line; only left and bottom axes; ticks out.
3. No legend, label or annotation overlaps data or another label; tick labels horizontal.
4. Colours come from the palette with the project's fixed mapping; sub-conditions are tints.
5. Bars have black edges and printed values; bar y-axes start at 0.
6. Uncertainty shown and defined (caption or reply); n stated.
7. Every axis has a quantity and a verified unit.
8. Whitespace is tight; panels are consistent in size and style.
9. Saved as a PNG (300 dpi) only. No PDF or other formats unless requested (a GIF only if an animation was asked for).
10. Animations: axes fixed across frames, the colour key from section 4, and the last frame held.
