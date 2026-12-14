function stylePubAxes(ax, S, isImage)
%STYLEPUBAXES Left/bottom spines, thick axis lines, outward ticks, large Arial text.
%   stylePubAxes(ax, S, true) for image axes (no spines or ticks). See FIGURES.md.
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
