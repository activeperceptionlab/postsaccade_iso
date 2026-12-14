function S = pubStyle()
%PUBSTYLE Publication figure style (figures4papers house style, MATLAB port). See FIGURES.md.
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

% Project colour mapping (keep fixed across postsaccade_iso figures; matches figs/image.png).
S.c.central    = hex('#087F82');  % central Gabor (teal)
S.c.peripheral = hex('#BC502D');  % peripheral Gabor (burnt orange)

S.tint = @(c, a) a * c + (1 - a) * [1 1 1];   % tint toward white (ablation style)

set(groot, 'defaultAxesFontName', S.font, 'defaultTextFontName', S.font, ...
    'defaultLegendFontName', S.font, 'defaultColorbarFontName', S.font);
end
