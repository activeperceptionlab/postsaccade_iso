function exportPubFigure(fig, outBase)
%EXPORTPUBFIGURE Save as a 300-dpi PNG (white background). PNG only for now. See FIGURES.md.
set(fig, 'Color', 'w');
exportgraphics(fig, [outBase '.png'], 'Resolution', 300, 'BackgroundColor', 'white');
fprintf('Saved %s.png\n', outBase);
end
