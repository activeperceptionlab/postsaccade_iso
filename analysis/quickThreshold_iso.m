%% Quick 75%-correct contrast threshold for one postsaccade_iso PEST run.
% Open this script and press Run, then select the exported EyeRIS MAT recording.
% The tested location (central or peripheral Gabor) is detected from the recording.
% Results stay in the workspace: isoThreshold, psignifitResult, pooledData, thresholdFigure.
% The figure is also saved as <recording>_threshold.png next to the MAT file.
% (Scripted use: set isoMatFile = 'path/to/run.mat' before running to skip the dialog.)

if exist('isoMatFile','var') && ~isempty(isoMatFile)
    matFile = isoMatFile; clear isoMatFile
else
    [file, folder] = uigetfile('*.mat','Select a postsaccade_iso MAT recording');
    if isequal(file,0), return; end
    matFile = fullfile(folder,file);
end
analysisDir = fileparts(mfilename('fullpath'));
addpath(analysisDir);
addpath(fullfile(fileparts(analysisDir),'external','psignifit4'),'-begin');

loaded = load(matFile,'eis_data');
userData = loaded.eis_data.user_data;
s = userData.streams;
vars = struct;
if isfield(userData,'variables'), vars = userData.variables; end
[outFolder,blockName] = fileparts(matFile);

contrast = readStream(s,'gaborContrast_fraction');  % Presented contrast, BEFORE the PEST update.
correct = readStream(s,'tiltCorrect');
response = readStream(s,'tiltResponse');             % 0 = CW, 1 = CCW, 99 = omitted.
active = readStream(s,'staircaseActive');            % Trial fed (or held) the PEST track.
calibration = readStream(s,'contrastCalibration');
cpd = readStream(s,'gaborCPD');
delay = readStream(s,'postSaccadeDelay_ms');
if hasStream(s,'testLocation')
    locationStream = readStream(s,'testLocation');
else
    locationStream = readStream(s,'changeLocation');
end
n = numel(contrast);
assert(n > 0 && all([numel(correct),numel(response),numel(active),numel(calibration), ...
    numel(cpd),numel(delay),numel(locationStream)] == n), 'Misaligned trial streams.');

% ---- Tested location: one value for the whole run.
location = unique(locationStream);
assert(isscalar(location) && ismember(location,[0 1]), ...
    ['Expected a single tested location (0 = central, 1 = peripheral); found %s. ' ...
     'Is this a postsaccade_iso recording?'], mat2str(location(:).'));
runLocation = scalarVar(vars,'testLocation');
assert(isnan(runLocation) || runLocation == location, ...
    'Run variable testLocation (%g) disagrees with the trial streams (%g).', runLocation, location);
locationNames = {'Central','Peripheral'};
locationName = locationNames{location+1};

assert(all(isfinite(cpd) & cpd > 0), 'Invalid spatial frequency data.');
recordedCPD = unique(cpd);
assert(isscalar(recordedCPD), 'Multiple spatial frequencies found in one run.');
assert(all(isfinite(contrast) & contrast >= 0 & contrast <= 1), 'Invalid presented contrasts.');
assert(all(ismember(response,[0 1 99])), 'Unexpected tilt response codes.');
assert(all(ismember(active,[0 1])), 'Invalid staircaseActive flags.');

[delayBin,delayLabels] = isoDelayBins(vars,delay,location);
scored = ismember(response,[0 1]);
fprintf('\n%s: %s Gabor, %g cpd, %d trials (%d with a tilt response)\n', ...
    blockName, locationName, recordedCPD, n, sum(scored));

% ---- Fixed-contrast runs: report accuracy only; there is nothing to fit.
if all(calibration == 0)
    fixedContrast = unique(contrast);
    fprintf('Fixed-contrast run (contrast %s): tilt accuracy %.3f (%d/%d)\n', ...
        mat2str(fixedContrast(:).',4), mean(correct(scored)), sum(correct(scored)), sum(scored));
    disp(table(delayLabels(:), accumarray(delayBin(scored),1,[3 1]), ...
        accumarray(delayBin(scored),correct(scored),[3 1]) ./ accumarray(delayBin(scored),1,[3 1]), ...
        'VariableNames',{'DelayBinMs','ScoredTrials','ProportionCorrect'}));
    warning('Fixed-contrast run: no psychometric fit. Select a PEST run (contrastCalibration = true).');
    return
end
assert(all(calibration == 1), 'Mixed fixed/PEST trials in one recording.');

% ---- Pool active PEST trials with a tilt response at EXACTLY equal presented contrasts.
valid = active == 1 & scored;
assert(all(ismember(correct(valid),[0 1])), 'Correctness must be binary.');
[levels,~,group] = unique(contrast(valid));
pooledData = [levels, accumarray(group,correct(valid),[numel(levels),1]), ...
    accumarray(group,1,[numel(levels),1])];   % [contrast, n correct, n trials]
assert(numel(levels) >= 3, ...
    'Need at least three distinct contrasts for a fit (found %d over %d trials).', numel(levels), sum(valid));

% Increasing cumulative Gaussian, chance fixed at 50%, lapse estimated.
% threshPC is on the UNSCALED sigmoid; getThreshold(result,0.75) gives the observed 75% contrast.
options = struct('expType','2AFC','sigmoidName','norm','threshPC',0.5,'confP',0.95, ...
    'nblocks',max(25,numel(levels)));
psignifitResult = psignifit(pooledData,options);
threshold75 = NaN; ci95 = [NaN NaN]; extrapolated = false;
if 1 - psignifitResult.Fit(3) > 0.75
    % Point estimate from the fit. getThreshold's own CI is only a loose upper bound
    % (very wide for PEST data), so its warning is silenced and the CI comes from the posterior.
    warningState = warning('off','all');
    threshold75 = getThreshold(psignifitResult,0.75);
    warning(warningState);
    ci95 = posteriorThresholdCI(psignifitResult,0.75,0.95);
    extrapolated = threshold75 < min(levels) || threshold75 > max(levels);
    if extrapolated
        warning('75%% threshold is outside the sampled contrast range (extrapolated).');
    end
else
    warning('Fitted function does not reach 75%% correct (lapse rate %.2f).', psignifitResult.Fit(3));
end

isoThreshold = table(string(locationName),recordedCPD,sum(valid),numel(levels),threshold75, ...
    ci95(1),ci95(2),extrapolated,psignifitResult.Fit(3), ...
    'VariableNames',{'Location','CPD','ValidPESTTrials','ContrastLevels','ContrastThreshold75', ...
    'PosteriorCI95Lower','PosteriorCI95Upper','Extrapolated','LapseRate'});
disp(isoThreshold);
fprintf(['Posterior CI: 95%% credible interval of the 75%% contrast under psignifit''s default priors.\n' ...
    'With PEST data it is wide (trials cluster near threshold, so the slope is poorly constrained);\n' ...
    'it is not a precision estimate. Judge the fit by the figure.\n\n']);
disp(table(delayLabels(:), accumarray(delayBin(scored),1,[3 1]), accumarray(delayBin(valid),1,[3 1]), ...
    'VariableNames',{'DelayBinMs','ScoredTrials','ValidPESTTrials'}));

% ---- Figure (FIGURES.md house style): psychometric function + staircase track.
P = pubStyle();
color = P.c.central;
if location == 1, color = P.c.peripheral; end
xTop = max([levels; threshold75(isfinite(threshold75))]);
[xMax,xStep] = niceLimit(min(1,xTop*1.1));

thresholdFigure = figure('Color','w','Units','inches','Position',[0.5 0.5 16 8.4], ...
    'Name',sprintf('%s threshold',blockName));
tl = tiledlayout(thresholdFigure,1,2,'TileSpacing','compact','Padding','compact');

% Left: proportion correct vs contrast; dot area proportional to trials in the bin.
ax1 = nexttile(tl); hold(ax1,'on');
yline(ax1,0.75,'--','Color',P.c.gray,'LineWidth',P.edgeLW,'HandleVisibility','off');
xFit = linspace(0,xMax,400);
yFit = arrayfun(@(x) psignifitResult.psiHandle(x), xFit);
hFit = plot(ax1,xFit,yFit,'-','Color',color,'LineWidth',P.dataLW);
% Display only: PEST gives few trials per level, so show up to 8 equal-count contrast
% bins (mean contrast, proportion correct, area ~ trials). The fit uses exact levels.
displayData = binForDisplay(contrast(valid),correct(valid),8);
dotArea = 80 + 820*displayData(:,3)/max(displayData(:,3));
hData = scatter(ax1,displayData(:,1),displayData(:,2),dotArea, ...
    'MarkerFaceColor',P.tint(color,0.55),'MarkerEdgeColor',color,'LineWidth',2);
hThr = gobjects(0);
if isfinite(threshold75)
    hThr = plot(ax1,threshold75,0.75,'o','MarkerSize',16,'LineWidth',2.5, ...
        'MarkerFaceColor',P.c.highlight,'MarkerEdgeColor',P.c.nearBlack);
end
xlim(ax1,[0 xMax]); ylim(ax1,[0 1.08]);   % headroom keeps p = 1 dots clear of the title
set(ax1,'XTick',0:xStep:xMax,'YTick',[0 0.5 0.75 1]);   % chance and target levels
xlabel(ax1,'Gabor contrast (fraction)'); ylabel(ax1,'Proportion correct');
title(ax1,'PF');
stylePubAxes(ax1,P);
set(ax1,'XTickLabelRotation',0);

% Right: presented contrast on each active PEST trial, with the fitted 75% threshold.
ax2 = nexttile(tl); hold(ax2,'on');
trialIdx = (1:sum(valid)).';
if isfinite(threshold75)
    yline(ax2,threshold75,'--','Color',P.c.nearBlack,'LineWidth',P.edgeLW);
end
plot(ax2,trialIdx,contrast(valid),'-o','Color',color,'LineWidth',P.dataLW, ...
    'MarkerSize',6,'MarkerFaceColor',color);
[tMax,tStep] = niceLimit(trialIdx(end)+1);
xlim(ax2,[0 tMax]); ylim(ax2,[0 xMax]);
set(ax2,'XTick',0:tStep:tMax,'YTick',0:xStep:xMax);
xlabel(ax2,'PEST trial'); ylabel(ax2,'Contrast (fraction)');
title(ax2,'Staircase');
stylePubAxes(ax2,P);
set(ax2,'XTickLabelRotation',0);

legendHandles = [hFit hData hThr];
legendNames = {'Fit','Data','75% threshold'};
legendNames = legendNames([true true ~isempty(hThr)]);
lg = legend(ax1,legendHandles,legendNames,'Orientation','horizontal','Box','off','FontSize',P.fs,'Interpreter','none');
lg.Layout.Tile = 'north';
if isfinite(threshold75)
    titleText = sprintf('%s Gabor, %g cpd: 75%% threshold = %.3f',locationName,recordedCPD,threshold75);
else
    titleText = sprintf('%s Gabor, %g cpd: no 75%% threshold',locationName,recordedCPD);
end
title(tl,titleText,'FontSize',P.fsSuper,'FontWeight','bold','FontName',P.font,'Interpreter','none');
exportPubFigure(thresholdFigure,fullfile(outFolder,[blockName '_threshold']));

% ---- Settings for a fixed-contrast run at this threshold.
if isfinite(threshold75) && threshold75 >= 0 && threshold75 <= 1
    contrastKeys = {'fixedCenterContrast','fixedPeripheralContrast'};
    fprintf('\nAfter reviewing the fit, use these settings for the same stimulus configuration:\n');
    fprintf('"contrastCalibration": false,\n"testLocation": %d,\n"gaborCPD": %g,\n"%s": %.9g\n', ...
        location,recordedCPD,contrastKeys{location+1},threshold75);
else
    warning('No fixed-run suggestion: no valid 75%% contrast within [0,1].');
end

%% Local functions
function tf = hasStream(streams,name)
tf = any(strcmpi(fieldnames(streams),name));
end

function value = readStream(streams,name)
% EyeRIS exports can lowercase stream names and wrap samples in a .data field.
fields = fieldnames(streams);
match = find(strcmpi(fields,name));
assert(isscalar(match),'Missing or ambiguous stream: %s.',name);
value = streams.(fields{match});
if isstruct(value), value = value.data; end
assert(isnumeric(value) || islogical(value),'Non-numeric stream: %s',name);
value = double(value(:));
end

function value = scalarVar(vars,name)
% Run metadata value, or NaN when absent / not a finite scalar.
value = NaN;
fields = fieldnames(vars);
match = find(strcmpi(fields,name),1);
if isempty(match), return; end
raw = vars.(fields{match});
if isstruct(raw) && isfield(raw,'data'), raw = raw.data; end
if (isnumeric(raw) || islogical(raw)) && isscalar(raw) && isfinite(double(raw))
    value = double(raw);
end
end

function [bin,labels] = isoDelayBins(vars,delay,location)
% Three near-equal integer delay ranges for the tested location (same rule as the task's PEST bins).
assert(all(isfinite(delay) & delay >= 0 & delay == fix(delay)), ...
    'Assigned delays must be nonnegative integer milliseconds.');
maxFields = {'centerMaxDelay_ms','peripheralMaxDelay_ms'};
durationFields = {'centerOrientationDuration_ms','peripheralOrientationDuration_ms'};
limit = scalarVar(vars,maxFields{location+1});
if isnan(limit)
    initialWait = scalarVar(vars,'waitDuration_ms'); if isnan(initialWait), initialWait = 3; end
    interval = scalarVar(vars,'stimulusInterval_ms'); if isnan(interval), interval = 500; end
    limit = interval - initialWait - scalarVar(vars,durationFields{location+1});
end
limit = max([0; limit; delay],[],'omitnan');
upper = round(limit*(1:3)/3);
lower = [0, upper(1:2)+1];
bin = zeros(size(delay));
labels = cell(3,1);
for j = 1:3
    bin(delay >= lower(j) & delay <= upper(j)) = j;
    labels{j} = sprintf('%d-%d',lower(j),upper(j));
end
end

function ci = posteriorThresholdCI(result,pCorrect,level)
% Credible interval of the OBSERVED pCorrect contrast: evaluate it at every psignifit
% posterior grid point (threshold, width, lapse, guess, eta) and take weighted quantiles.
% Same cumulative-normal inversion as getThreshold; no Statistics Toolbox needed.
assert(any(strcmp(result.options.sigmoidName,{'norm','gauss'})), 'Expects the norm sigmoid.');
[m,w,lambda,gamma] = ndgrid(result.X1D{1},result.X1D{2},result.X1D{3},result.X1D{4});
mass = result.Posterior .* result.weight;
mass = reshape(sum(reshape(mass,[],numel(result.X1D{5})),2),size(m));   % marginalise eta
probit = @(p) -sqrt(2)*erfcinv(2*p);
alpha = result.options.widthalpha;
C = probit(1-alpha) - probit(alpha);
unscaled = (pCorrect - gamma) ./ (1 - lambda - gamma);
ok = unscaled > 0 & unscaled < 1;                      % grid points that reach pCorrect
x = m + (w./C) .* (probit(unscaled) - probit(result.options.threshPC));
x = x(ok); mass = mass(ok);
[x,order] = sort(x(:)); mass = cumsum(mass(order)) / sum(mass);
tail = (1-level)/2;
ci = [x(find(mass >= tail,1)), x(find(mass >= 1-tail,1))].';
ci = ci(:).';
end

function out = binForDisplay(x,y,maxBins)
% [mean x, proportion correct, n] in up to maxBins equal-count bins of sorted x.
% Whole contrast levels are assigned to bins by cumulative trial count.
[levels,~,g] = unique(x);
nBins = min(maxBins,numel(levels));
count = accumarray(g,1);
middle = (cumsum(count) - count/2) / numel(x);          % level's centre in the count order
levelBin = min(nBins, floor(middle*nBins) + 1);
bin = levelBin(g);
used = unique(bin);
out = [accumarray(bin,x)./accumarray(bin,1), accumarray(bin,y)./accumarray(bin,1), accumarray(bin,1)];
out = out(used,:);
end

function [limit,step] = niceLimit(value)
% Round axis limit at a multiple of a round step, giving 3-6 ticks.
steps = [0.01 0.02 0.025 0.05 0.1 0.2 0.25 0.5 1 2 5 10 20 25 50 100 200 250 500];
step = steps(find(value./steps <= 5,1));
limit = ceil(value/step)*step;
end
