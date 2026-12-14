#include "postsaccade_iso.hpp"

#include <eye/configuration.hpp>
#include <eye/messaging.hpp>
#include <algorithm>
#include <cmath>
#include <fstream>
#include <limits>
#include <stdexcept>

namespace user_tasks::postsaccade_iso {

EYERIS_PLUGIN(postsaccade_iso)

// EyeRIS lifecycle and launch setup.

postsaccade_iso::postsaccade_iso() :
    EyerisTask(),
    generator(std::random_device{}()),
    walkGenerator(std::random_device{}())
{
    // Required EyeRIS callback; this task needs no action here.
}

// Events record requests even if enqueueing/playback fails. They never claim
// acoustic onset; the worker reports external-command failures to stderr.
void postsaccade_iso::requestCue(bool saccade)
{
    const auto config = getConfiguration();
    storeUserEvent(saccade ? expEvent::saccadeCueRequest : expEvent::responseCueRequest);
    const int frequency = saccade ? config->getSaccadeCueFrequencyHz() : config->getResponseCueFrequencyHz();
    const int duration = saccade ? config->getSaccadeCueDurationMs() : config->getResponseCueDurationMs();
    if (!cuePlayer || !cuePlayer->Play(frequency, duration))
        info("Audio cue request rejected frequency {} Hz, duration {} ms, experiment continues", frequency, duration);
}

// Trial onset (after Y): the left fixation cross and, on periphery tests, the central
// target square appear together. The square replaces the black recalibration cross at
// center and stays up through the inter-trial interval; beginRecalibration() hides it.
void postsaccade_iso::showFixationCrosses()
{
    fixationCross->show();
    moveToFront(fixationCross);
    if (targetSquare)
    {
        targetSquare->show();
        moveToFront(targetSquare);
    }
}

void postsaccade_iso::hideFixationCrosses()
{
    fixationCross->hide();
}

void postsaccade_iso::eventCommand(int, const basic::types::JSONView&)
{
    // Required EyeRIS callback; this task needs no action here.
}

void postsaccade_iso::eventConfiguration(const postsaccade_isoConfiguration::ptr_t&)
{
    // Required EyeRIS callback; this task needs no action here.
}

void postsaccade_iso::eventConsoleChange(const basic::types::JSONView&)
{
    // Required EyeRIS callback; this task needs no action here.
}

void postsaccade_iso::initializeDisplayGamma()
{
    const auto config = getConfiguration();
    const float red = config->getGammaRed();
    const float green = config->getGammaGreen();
    const float blue = config->getGammaBlue();
    for (const float channel : {red, green, blue})
        if (!std::isfinite(channel) || channel <= 0.0f)
            throw std::invalid_argument("gammaRed/Green/Blue must be finite positive values");
    set_gamma(red, green, blue);
}

void postsaccade_iso::initialize()
{

    // Read first: contrast, delay, PEST, jitter, and cue setup all depend on it.
    testLocation = getConfiguration()->getTestLocation();
    if (testLocation != 0 && testLocation != 1)
        throw std::invalid_argument("testLocation must be 0 (central Gabor) or 1 (peripheral Gabor)");

    initializeDisplayGamma();

    initializeContrastProcedure();

    debug = getConfiguration()->isDebug();

    // Active framebuffer dimensions in pixels.
    mDisplayH = getVideoMode().height;
    mDisplayW = getVideoMode().width;

    // Select a textured noise plane or an explicitly colored solid plane.
    noiseBackgroundEnabled = getConfiguration()->isNoiseBackgroundEnabled();
    noiseBackgroundRequestedContrast = getConfiguration()->getNoiseBackgroundContrast();
    if (!std::isfinite(noiseBackgroundRequestedContrast) || noiseBackgroundRequestedContrast < 0.0f || noiseBackgroundRequestedContrast > 1.0f)
        throw std::invalid_argument("noiseBackgroundContrast must be a finite fraction from 0 to 1");
    // RGB endpoints are rounded diagnostics; apply the configured contrast itself.
    const int noiseLow = noiseRgbCode(0.0f, noiseBackgroundRequestedContrast);
    const int noiseHigh = noiseRgbCode(1.0f, noiseBackgroundRequestedContrast);
    noiseBackgroundRgb = {noiseHigh - noiseLow, noiseLow, noiseHigh};
    noiseBackgroundContrast = noiseBackgroundRequestedContrast;
    noiseBackground.reset();
    backgroundImageIndex = -1;
    if (noiseBackgroundEnabled)
    {
        std::vector<eye::graphics::RGB> backgroundPixels(
            noiseWidth * noiseHeight, eye::graphics::RGB(128, 128, 128));
        noiseBackground = newTexturedPlane(noiseWidth, noiseHeight, backgroundPixels);
        noiseBackground->setSize(mDisplayW, mDisplayH);
        noiseBackground->setPosition(0.0f, 0.0f);
        noiseBackground->hide();
    }
    info("Noise background enabled {}, requested contrast {}",
         noiseBackgroundEnabled, noiseBackgroundRequestedContrast);
    initializeSolidBackground();

    mPxAng = getAngleConverter()->pixel2ArcminH(1.0f);

    // Read fixed stimulus parameters once; trials update contrast, tilt, and phase.
    mGaborSigma = getConfiguration()->getGaborSigma();
    if (!std::isfinite(mGaborSigma) || mGaborSigma <= 0.0f ||
        !std::isfinite(getConfiguration()->getGaborSize()) ||
        getConfiguration()->getGaborSize() <= 0.0f ||
        !std::isfinite(mPxAng) || mPxAng <= 0.0f)
        throw std::invalid_argument("Gabor sigma, drawing size, and arcmin per pixel must be finite and positive");
    mGaborBaselineOrientation = getConfiguration()->getGaborBaselineOrientation();
    gaborTiltAngles = {getConfiguration()->getGaborTiltAngleCenter(),
                      getConfiguration()->getGaborTiltAnglePeriphery()};
    for (const float angle : gaborTiltAngles)
        if (!std::isfinite(angle) || angle <= 0 || angle >= 90)
            throw std::invalid_argument("gaborTiltAngleCenter and gaborTiltAnglePeriphery must be finite degrees in (0, 90)");
    // mGaborCPD is read once in initializeContrastProcedure().
    mGaborEcc = getAngleConverter()->arcmin2PixelH(getConfiguration()->getGaborEccentricity());
    peripheralWalk.configure(getConfiguration()->getGaborWalkWidthArcmin(),
                             getConfiguration()->getGaborWalkHeightArcmin(),
                             getConfiguration()->getGaborWalkDiffusionArcmin2PerSecond(),
                             getConfiguration()->getGaborWalkUpdateRateHz());
    // Only the tested Gabor may jitter; the invisible untested walk never runs.
    centralGaborJitter = testLocation == 0 && getConfiguration()->isCentralGaborJitter();
    peripheralGaborJitter = testLocation == 1 && getConfiguration()->isPeripheralGaborJitter();
    centralWalk.configure(getConfiguration()->getGaborWalkWidthArcmin(),
                          getConfiguration()->getGaborWalkHeightArcmin(),
                          getConfiguration()->getGaborWalkDiffusionArcmin2PerSecond(),
                          getConfiguration()->getGaborWalkUpdateRateHz());
    mFixationEcc = getAngleConverter()->arcmin2PixelH(getConfiguration()->getFixationEccentricity());
    mGaborSize = getAngleConverter()->arcmin2PixelH(getConfiguration()->getGaborSize());
    // Match the shader's zero-modulation radius of 5 sigma. One extra pixel per
    // side keeps rasterization off the boundary, even for small saved sizes.
    mGaborSize = std::max(mGaborSize, 10.0f * mGaborSigma * 60.0f / mPxAng + 2.0f);

    // Convert angular cue dimensions to scene pixels.
    recalStep = getConfiguration()->getRecalStep();
    crossSize = getAngleConverter()->arcmin2PixelH(getConfiguration()->getCrossSize());
    crossWidth = getAngleConverter()->arcmin2PixelH(getConfiguration()->getCrossWidth());
    targetSquareSize = getAngleConverter()->arcmin2PixelH(getConfiguration()->getTargetSquareSize());
    boxSize = getAngleConverter()->arcmin2PixelH(getConfiguration()->getBoxSize());

    // Initialize logical Gabor centers in absolute framebuffer coordinates.

    mCenterX = mDisplayW / 2.0f;
    mCenterY = mDisplayH / 2.0f;

    // One opaque composite samples exactly the same texture as the background.
    // The shader still adds both signed signals; the untested one has contrast 0.
    std::vector<eye::graphics::RGB> initialPixels(noiseWidth * noiseHeight,
        noiseBackgroundEnabled ? eye::graphics::RGB(128,128,128) :
        eye::graphics::RGB(getConfiguration()->getSolidBackgroundRed(),
                           getConfiguration()->getSolidBackgroundGreen(),
                           getConfiguration()->getSolidBackgroundBlue()));
    mGabor1 = newTexturedPlane(noiseWidth, noiseHeight, initialPixels);
    mGabor1->setSize(mDisplayW, mDisplayH);
    mGabor1->setPosition(0.0f, 0.0f);
    mGabor1Shader = std::make_shared<eye::graphics::TexturedSurfaceShader>();
    mGabor1Shader->load(fromAssetsManager()->inAssets("gabor.vert"),
                       fromAssetsManager()->inAssets("gabor.frag"));
    // Legacy shader handles alias the same program, with separate location uniforms.
    mGabor2Shader = mGabor1Shader;
    mGabor1Shader->use();
    mGabor1Shader->setUniform("center_x", mCenterX);
    mGabor1Shader->setUniform("center_y", mCenterY);
    mGabor1Shader->setUniform("periphery_x", mCenterX + mGaborEcc);
    mGabor1Shader->setUniform("periphery_y", mCenterY);
    mGabor1Shader->setUniform("CPD", mGaborCPD);
    mGabor1Shader->setUniform("pxAngle", mPxAng);
    mGabor1Shader->setUniform("orientation_deg", mGaborBaselineOrientation);
    mGabor1Shader->setUniform("periphery_orientation_deg", mGaborBaselineOrientation);
    mGabor1Shader->setUniform("sigma", mGaborSigma);
    mGabor1->updateShader(mGabor1Shader);
    mGabor1Shader->dismiss();
    mGabor1->hide();

    // store each configured duration separately from the Timer object that will count it down.
    leftFixationDuration = basic::time::milliseconds_t (
        getConfiguration()->getLeftFixationDuration());

    saccadeDuration = basic::time::milliseconds_t (
        getConfiguration()->getSaccadeDuration());

    waitDuration = basic::time::milliseconds_t (
        getConfiguration()->getWaitDuration());

    orientationDurations = {
        basic::time::milliseconds_t(getConfiguration()->getCenterOrientationDuration()),
        basic::time::milliseconds_t(getConfiguration()->getPeripheralOrientationDuration())
    };

    responseDuration = basic::time::milliseconds_t (
        getConfiguration()->getResponseDuration());
    interTrialDuration = basic::time::milliseconds_t(
        getConfiguration()->getInterTrialDuration());

    // Conditions: 1 center/CCW, 2 center/CW, 3 periphery/CCW, 4 periphery/CW.
    // Every trial tests the configured location, so each shuffled block of two
    // holds both tilt directions there: {1, 2} for center, {3, 4} for periphery.
    // Spatial frequency is fixed by gaborCPD for the entire run.
    trialList = {1 + 2 * testLocation, 2 + 2 * testLocation};

    // Randomize within each balanced two-condition block.
    std::shuffle(trialList.begin(), trialList.end(), generator);
    trialIndex = 0;

    // Scene cues use center-relative coordinates, unlike the shader centers.

    // eyeCross - tracks eye position
    eyeCross = newCrossPlane(crossSize, crossWidth, eye::graphics::RGB::RED);
    eyeCross->setPosition(0, 0);
    eyeCross->setAngle(45.0f);
    eyeCross->hide();

    // recalCross - manually adjusted by participant to fix the eye position
    recalCross = newCrossPlane(crossSize, crossWidth, eye::graphics::RGB::BLACK);
    recalCross->setPosition(0, 0);
    recalCross->hide();

    // Left fixation target; it is a cross, not the response square.
    fixationCross = newCrossPlane(crossSize, crossWidth, eye::graphics::RGB::BLACK);
    fixationCross->setPosition(-mFixationEcc, 0);
    fixationCross->hide();

    // Central saccade target replacing the absent central Gabor: a solid black square,
    // slightly larger than the left fixation cross (targetSquareSize vs crossSize).
    // Hidden during recalibration; shown with the left cross at trial onset (showFixationCrosses()).
    targetSquare.reset();
    if (testLocation == 1)
    {
        targetSquare = newSquarePlane(targetSquareSize, eye::graphics::RGB::BLACK);
        targetSquare->setPosition(0, 0);
        targetSquare->hide();
    }

    // Reset completed-trial and scored-response counters.
    trialCounter = 0;

    nCenter = 0;
    nCenterCorrect = 0;
    nCenterScored = 0;

    nPeriphery = 0;
    nPeripheryCorrect = 0;
    nPeripheryScored = 0;

    xOffset = 0;
    yOffset = 0;

    xCal = 0;
    yCal = 0;

    xRaw = 0;
    yRaw = 0;

    hasRecal = false; // Set by the recalibration confirmation key/button.

    cuePlayer = std::make_unique<BeepPlayer>();

    // Begin the EyeRIS recording lifecycle, then display the first attempt.
    startTrial();
    beginRecalibration();

}

void postsaccade_iso::prepareTrialBackground()
{
    backgroundImageIndex = -1;
    if (!noiseBackgroundEnabled) return;
    // Independent uniform draws with replacement, including on gaze-failure retries.
    const int index = std::uniform_int_distribution<int>(0, 99)(generator);
    const std::string asset = "noise/noise_" + std::to_string(index) + ".bin";
    const auto path = fromAssetsManager()->inAssets(asset).value();
    std::ifstream input(path.c_str(), std::ios::binary | std::ios::ate);
    const std::size_t pixelCount = static_cast<std::size_t>(noiseWidth) * noiseHeight;
    static_assert(sizeof(float) == 4 && std::numeric_limits<float>::is_iec559,
                  "Noise assets require 32-bit IEEE-754 floats");
    const auto expectedBytes = static_cast<std::streamsize>(pixelCount * sizeof(float));
    if (!input || input.tellg() != std::streampos(expectedBytes))
        throw std::runtime_error("Missing or incorrectly sized noise image: " + asset);

    // Same raw-float format as ExFun::readFpi in the reference experiment.
    std::vector<float> intensities(pixelCount);
    input.seekg(0, std::ios::beg);
    if (!input.read(reinterpret_cast<char*>(intensities.data()), expectedBytes))
        throw std::runtime_error("Could not read noise image: " + asset);

    std::vector<eye::graphics::RGB> pixels(pixelCount);
    for (int y = 0; y < noiseHeight; ++y)
    {
        for (int x = 0; x < noiseWidth; ++x)
        {
            // Match the reference's swapUD before converting grayscale to RGB.
            const float value = intensities[(noiseHeight - 1 - y) * noiseWidth + x];
            if (!std::isfinite(value) || value < 0.0f || value > 1.0f)
                throw std::runtime_error("Invalid noise intensity in: " + asset);
            // B = 0.5 + C_background*(source - 0.5), then ordinary 8-bit
            // texture quantization. No per-image normalization or rescaling.
            const int code = noiseRgbCode(value, noiseBackgroundContrast);
            pixels[y * noiseWidth + x] = eye::graphics::RGB(code, code, code);
        }
    }
    const auto texture = eye::graphics::Texture::factory_ptr(noiseWidth, noiseHeight, pixels);
    noiseBackground->applyTexture(texture);
    mGabor1->applyTexture(texture);
    backgroundImageIndex = index;
}

void postsaccade_iso::beginRecalibration()
{
    info("================================================================");
    interTrialTimer.reset();
    // Apply the next presentation only after the inter-trial interval expires.
    prepareTrialBackground();
    prepareTrialContrast();
    // One draw per attempt, before showing either Gabor. Both logical Gabors
    // share this shader; orientation changes and walk updates leave phi fixed.
    mGaborPhase = std::uniform_real_distribution<float>(-90.0f, 90.0f)(generator);
    mGabor1Shader->use();
    mGabor1Shader->setUniform("phi", mGaborPhase);
    mGabor1Shader->dismiss();
    xOffset = 0;
    yOffset = 0;
    xCal = 0;
    yCal = 0;
    recalCross->setPosition(0.0f, 0.0f);
    eyeCross->setPosition(0.0f, 0.0f);
    const auto walkStart = PeripheralGaborWalk::Clock::now();
    peripheralWalk.reset(walkStart);
    centralWalk.reset(walkStart);
    setCentralGaborPosition();
    setPeripheralGaborPosition();
    gaborWalkActive = true;
    if (noiseBackground) noiseBackground->show();
    if (solidBackground) solidBackground->show();
    mGabor1->show();

    moveToFront(mGabor1);

    // Periphery tests: no target square during recalibration; only the black
    // recalibration cross (and red gaze cross when tracking) sits at center.
    // The square appears with the left cross once Y starts the trial.
    if (targetSquare) targetSquare->hide();

    eyeCross->hide();
    recalCross->show();
    moveToFront(recalCross);
    state = expState::RECALIBRATION;
    // Conditions 1/3 expect the left tilt response; 2/4 expect right.
    // The same condition is reused if fixation or saccade acquisition fails.
    const int condition = trialList.at(static_cast<std::size_t>(trialIndex));
    info("Trial {} {} {}", trialCounter + 1,
         condition % 2 == 1 ? "Left" : "Right",
         condition <= 2 ? "Center" : "Peripheral");
    // Report only the tested location; the untested Gabor is never drawn.
    info("{} contrast {}", testLocation == 0 ? "Center" : "Peripheral",
         presentedContrasts[testLocation]);
    storeUserEvent(expEvent::stimOn);
}

void postsaccade_iso::beginInterTrial()
{
    hasRecal = false;
    // Hold the current presentation until the next recalibration begins.
    gaborWalkActive = false;
    interTrialTimer.start(interTrialDuration);
    state = expState::INTER_TRIAL;
}

void postsaccade_iso::recordTiltResponse(int response)
{
    tiltResponse = response;
    info("Orientation {}", response == gaborTilt ? "CORRECT" : "INCORRECT");
    storeUserEvent(expEvent::tiltResp);
    responseTimer.reset();
    // No location judgment in this task: the trial is complete.
    state = expState::SAVE_DATA;
}

void postsaccade_iso::setup()
{
    // Required EyeRIS callback; this task needs no action here.
}

void postsaccade_iso::streamAnalog(const eye::signal::DataSliceAnalogBlock::ptr_t&)
{
    // Required EyeRIS callback; this task needs no action here.
}

void postsaccade_iso::streamDigital(const eye::signal::DataSliceDigitalBlock::ptr_t&)
{
    // Required EyeRIS callback; this task needs no action here.
}

void postsaccade_iso::streamEye(const eye::signal::DataSliceEyeBlock::ptr_t& data)
{
    if (!isInitialized()) return;

    if (gaborWalkActive && peripheralGaborJitter && peripheralWalk.advance(PeripheralGaborWalk::Clock::now(), walkGenerator))
        setPeripheralGaborPosition();

    if (gaborWalkActive && centralGaborJitter &&
        centralWalk.advance(PeripheralGaborWalk::Clock::now(), centralWalkGenerator))
        setCentralGaborPosition();

    // Eye callbacks drive gaze decisions and timer transitions; no blocking waits.
    switch (state)
    {

    // Align the corrected gaze marker with the central recalibration target.
    case expState::RECALIBRATION:

        if (debug)
        {
            // debug machines do not provide eye samples, so display only the
            // recalibration cross at the keyboard-controlled offset.
            eyeCross->hide();
            recalCross->setPosition(xOffset, yOffset);
            recalCross->show();
            moveToFront(recalCross);
        }
        else
        {
            // get the latest tracked eye position only when eye tracking is active.
            xRaw = getAngleConverter()->arcmin2PixelH(data->getLatest()->calibrated1.x());
            yRaw = getAngleConverter()->arcmin2PixelV(data->getLatest()->calibrated1.y());

            // add the manual calibration offset to the raw eye traces.
            xCal = xRaw;
            xCal += xOffset;

            yCal = yRaw;
            yCal += yOffset;

            // keep the recalibration target centered in the tracked-eye path.
            recalCross->setPosition(0.0f, 0.0f);
            recalCross->show();
            moveToFront(recalCross);

            // put the eye cross on top and show it at the calibrated eye position.
            eyeCross->setPosition(xCal, yCal);
            eyeCross->show();
            moveToFront(eyeCross);
        }

        // in debug mode, the keyboard arrows move recalCross and Space continues.
        // The joypad works in both modes; Y confirms the manual alignment.

        // Begin a numbered attempt only after the operator/participant confirms alignment.
        if (hasRecal)
        {
            recalCross->hide();
            eyeCross->hide();

            tiltResponse = 99; // Omission sentinel until the tilt response arrives.

            // increment the one-based trial number used in messages and stored trial data.
            trialCounter++;

            postSaccadeDelayMs = selectTrialDelay();

            storeUserEvent(expEvent::recalOff);

            // switch to FIXATION; that state performs all fixation-onset actions together.
            state = expState::FIXATION;
        }
         break;

    case expState::FIXATION:

        // show the left fixation cross and, on periphery tests, switch the center
        // to the target square (recalCross was hidden above). The left cross stays
        // up until the trial ends or fails.
        showFixationCrosses();

        // Minimum time from cue onset, not a hold or an acquisition deadline.
        // FIXATION runs once per attempt, resetting the timer and one-shot state.
        leftFixationTimer.reset();
        leftFixationAcquisitionTimer.reset();
        leftFixationTimer.start(leftFixationDuration);

        // record fixation onset when the cross is shown and its timer begins.
        storeUserEvent(expEvent::fixOn);

        // FIXATION contains one-time onset actions. move immediately to the state that
        // checks gaze on subsequent eye-data updates so the timer is not restarted
        state = expState::VERIFY_FIXATION;

        break;

    case expState::VERIFY_FIXATION:

        // Allow acquisition only after the minimum cue-onset interval.
        // Early entry/exit never restarts the cue-onset timer.
        if (!leftFixationTimer.hasExpired()) break;

        if (debug)
        {
            // Preserve simulated progression without eye data; the go cue still plays.
            storeUserEvent(expEvent::fixationFailed);
        }
        else
        {
            if (leftFixationAcquisitionTimer.hasExpired())
            {
                leftFixationAcquisitionTimer.reset();
                leftFixationTimer.reset();
                hideFixationCrosses();
                storeUserEvent(expEvent::fixationFailed);
                info("Left fixation acquisition timed out, returning to recalibration");
                trialCounter--;
                hasRecal = false;
                beginRecalibration();
                break;
            }
            if (!leftFixationAcquisitionTimer.isRunning())
                leftFixationAcquisitionTimer.start(basic::time::milliseconds_t(
                    getConfiguration()->getLeftFixationTimeout()));
            const float fixationRadiusPx =
                getAngleConverter()->arcmin2PixelH(45.0f);
            const float gazeDistancePx =
                getGazePxDist(-mFixationEcc, 0.0f, data);
            if (!(gazeDistancePx <= fixationRadiusPx)) break;

            storeUserEvent(expEvent::fixationVerified);
        }
        // Emit one go cue for both simulated and verified fixation.
        requestCue(true);
        leftFixationTimer.reset();
        leftFixationAcquisitionTimer.reset();
        // Leaving VERIFY_FIXATION makes the cue one-shot until the next FIXATION.
        state = expState::STIMULUS_ON;
        [[fallthrough]];

    case expState::STIMULUS_ON:
        // Start on the accepted transition, in the same callback as the go cue.
        saccadeTimer.start(saccadeDuration);

        // STIMULUS_ON contains one-time onset actions. continue to the state that
        // checks the participant's saccade on subsequent eye-data updates.
        state = expState::VERIFY_SACCADE;
        break;

    case expState::VERIFY_SACCADE:

        // Debug mode has no eye position to verify. Mark the timeout as a
        // failure, then continue so the rest of the trial remains testable.
        if (debug)
        {
            if (saccadeTimer.hasExpired())
            {
                saccadeTimer.reset();
                storeUserEvent(expEvent::saccadeFailed);
                state = expState::DELAY;
            }
        }
        // outside debug mode, accept a valid saccade at any point while the
        // allowed saccade interval remains active.
        else if (saccadeTimer.hasExpired())
        {
            // fail this attempt and retry the same condition after recalibration.
            saccadeTimer.reset();
            hideFixationCrosses();
            storeUserEvent(expEvent::saccadeFailed);

            trialCounter--;
            beginInterTrial();
        }
        else if (saccadeTimer.isRunning())
        {
            // getGazePxDist returns pixels, so convert the 30 arcmin acceptance
            // radius to pixels before comparing the two values.
            const float saccadeRadiusPx =
                getAngleConverter()->arcmin2PixelH(30.0f);

            // The saccade target (central Gabor or central target square) is at (0, 0),
            // so measure gaze from the display center.
            const float gazeDistancePx =
                getGazePxDist(0.0f, 0.0f, data);

            // accept the saccade as soon as gaze enters or reaches the boundary
            // of the 30 arcmin window while the timer remains active.
            if (gazeDistancePx <= saccadeRadiusPx)
            {
                saccadeTimer.reset();
                storeUserEvent(expEvent::saccadeVerified);
                state = expState::DELAY;
            }
        }
        break;

    case expState::DELAY:

        // check expiration before checking whether the timer is running. An expired
        // timer is no longer active and must not be mistaken for a timer that has
        // not started yet.
        if (waitTimer.hasExpired())
        {
            // Record the configured initial wait ending on this callback.
            storeUserEvent(expEvent::delayOff);

            waitTimer.reset();
            postSaccadeTimer.start(basic::time::milliseconds_t(postSaccadeDelayMs));
            state = expState::CHANGE_ORIENTATION;
        }
        else if (!waitTimer.isRunning())
        {
            // delayOn/delayOff bracket waitDuration, not the later assigned delay.
            storeUserEvent(expEvent::delayOn);
            waitTimer.start(waitDuration);
        }
        break;

    case expState::CHANGE_ORIENTATION:

        // the randomized post-saccade interval must elapse before the orientation
        // change is presented.
        if (postSaccadeTimer.hasExpired())
        {
            postSaccadeTimer.reset();

            // decode this trial's condition:
            // 1 = center/CCW, 2 = center/CW, 3 = periphery/CCW, 4 = periphery/CW.
            switch ((trialList.at(static_cast<std::size_t>(trialIndex)) - 1) % 4 + 1)
            {
            case 1:
                changeLoc = 0;
                gaborTilt = 1;
                break;
            case 2:
                changeLoc = 0;
                gaborTilt = 0;
                break;
            case 3:
                changeLoc = 1;
                gaborTilt = 1;
                break;
            case 4:
                changeLoc = 1;
                gaborTilt = 0;
                break;
            default:
                break;
            }

            // In the framebuffer shader, a positive carrier-axis rotation makes
            // stripe tops lean left (CCW, code 1); negative makes them lean right
            // (CW, code 0). Preserve these codes for scoring and recorded data.
            const float changedOrientation =
                mGaborBaselineOrientation + ((gaborTilt == 1) ? mGaborTiltAngle : -mGaborTiltAngle);

            // Change one logical Gabor's orientation within the shared shader.
            if (changeLoc == 0)
            {
                mGabor1Shader->use();
                mGabor1Shader->setUniform("orientation_deg", changedOrientation);
                mGabor1Shader->dismiss();
                mGabor1->show();
            }
            else
            {
                mGabor2Shader->use();
                mGabor2Shader->setUniform("periphery_orientation_deg", changedOrientation);
                mGabor2Shader->dismiss();

            }

            // count the trial when its selected Gabor orientation is actually changed.
            if (changeLoc == 0)
            {
                nCenter++;
            }
            else
            {
                nPeriphery++;
            }

            // Record the shader update, then time the configured tilt duration.
            storeUserEvent(expEvent::changeOn);
            orientationTimer.start(orientationDurations[changeLoc]);
            state = expState::REVERT_ORIENTATION;
        }
        break;

    case expState::REVERT_ORIENTATION:

        // Restore the baseline after the selected tilt duration, then start the final wait.
        if (orientationTimer.hasExpired())
        {
            orientationTimer.reset();

            if (changeLoc == 0)
            {
                mGabor1Shader->use();
                mGabor1Shader->setUniform("orientation_deg", mGaborBaselineOrientation);
                mGabor1Shader->dismiss();
                mGabor1->show();
            }
            else
            {
                mGabor2Shader->use();
                mGabor2Shader->setUniform("periphery_orientation_deg", mGaborBaselineOrientation);
                mGabor2Shader->dismiss();

            }

            storeUserEvent(expEvent::changeOff);

            // Initial wait + delay + selected tilt duration + final wait = 500 ms.
            // Callback/display timing can add latency.
            const int addedWaitTimeMs = maximumDelayMs[changeLoc] - postSaccadeDelayMs;

            info("Post-saccade delay {} ms (added wait {} ms)",
                 postSaccadeDelayMs, addedWaitTimeMs);

            postOrientationTimer.start(
                basic::time::milliseconds_t(addedWaitTimeMs));
        }
        else if (postOrientationTimer.hasExpired())
        {
            postOrientationTimer.reset();
            state = expState::TILT_RESPONSE;
        }
        break;

    case expState::TILT_RESPONSE:

        // store the tilt prompt and start its response window once on entry.
        if (responseTimer.hasExpired())
        {
            // save the timeout code and complete the trial; there is no location phase.
            responseTimer.reset();
            tiltResponse = 99;
            info("Orientation TIMEOUT");
            storeUserEvent(expEvent::tiltTimeout);
            state = expState::SAVE_DATA;
        }
        else if (!responseTimer.isRunning())
        {
            storeUserEvent(expEvent::tiltPrompt);
            requestCue(false);
            responseTimer.start(responseDuration);
        }
        break;

    case expState::SAVE_DATA:
    {

        // Remove the cues while retaining this trial's stimuli through the interval.
        hideFixationCrosses();

        // save the current condition before trialIndex advances to the next entry.
        const int trialCondition =
            (trialList.at(static_cast<std::size_t>(trialIndex)) - 1) % 4 + 1;

        // score the orientation judgment using the shared 0/1 coding.
        tiltCorrect = (tiltResponse == gaborTilt);

        // Tilt performance uses all valid tilt responses.
        const bool includeInPercentCorrect =
            (tiltResponse == 0) || (tiltResponse == 1);

        if (includeInPercentCorrect)
        {
            ++locationScored;
            if (tiltCorrect) ++locationCorrect;
        }
        // Only in-window responses reach the tested location's unfinished PEST.
        // Outside delays must not even consume a PEST attempt.
        const bool staircaseDelayEligible = pestDelayEligible(postSaccadeDelayMs, maximumDelayMs[testLocation]);
        const bool staircaseActive = contrastCalibration && staircaseDelayEligible &&
            !staircase.finished();
        ++locationPresented;
        const bool staircaseWasReady = staircase.ready();
        const bool staircaseUpdated = staircaseActive &&
            staircase.observe(includeInPercentCorrect, tiltCorrect);
        if (staircaseActive && !staircaseWasReady && staircase.ready())
        {
            info("* READY staircase criteria met *");
            info("{} staircase ready at trial {}",
                 testLocation == 0 ? "Center" : "Periphery", trialCounter);
        }
        const float locationPercentCorrect = locationScored > 0
            ? 100.0f * locationCorrect / locationScored : 0.0f;
        // update scored and correct orientation-response totals separately for center-
        // and periphery-change trials; all-trial totals were updated at change onset.
        // Only the tested location's counters can grow; the other stays at 0.
        if (includeInPercentCorrect && changeLoc == 0)
        {
            nCenterScored++;
            if (tiltCorrect)
            {
                nCenterCorrect++;
            }
        }
        else if (includeInPercentCorrect && changeLoc == 1)
        {
            nPeripheryScored++;
            if (tiltCorrect)
            {
                nPeripheryCorrect++;
            }
        }

        // calculate current percent correct with floating-point division and guard
        // against dividing by zero before a location has any scored trial.
        const float centerPercentCorrect = (nCenterScored > 0)
            ? (static_cast<float>(nCenterCorrect) / static_cast<float>(nCenterScored)) * 100.0f
            : 0.0f;
        const float peripheryPercentCorrect = (nPeripheryScored > 0)
            ? (static_cast<float>(nPeripheryCorrect) / static_cast<float>(nPeripheryScored)) * 100.0f
            : 0.0f;

        if (!contrastCalibration && staircaseDelayEligible && includeInPercentCorrect)
        {
            ++testWindowScored;
            if (tiltCorrect) ++testWindowCorrect;
        }

        rollingAccuracy.observe(includeInPercentCorrect, tiltCorrect);
        if (!contrastCalibration)
        {
            const int delay = postSaccadeDelayMs;
            const int bin = delay <= delayBinUpper(maximumDelayMs[testLocation], 0) ? 0 :
                            delay <= delayBinUpper(maximumDelayMs[testLocation], 1) ? 1 : 2;
            if (includeInPercentCorrect)
            {
                ++testBinScored[bin];
                if (tiltCorrect) ++testBinCorrect[bin];
            }
            std::array<std::string, 3> percentages;
            for (int column = 0; column < 3; ++column)
            {
                const int count = testBinScored[column];
                percentages[column] = count > 0
                    ? std::to_string(static_cast<int>(std::lround(
                        100.0 * testBinCorrect[column] / count))) + "%"
                    : "N/A";
            }
            info("{} {} | {} | {}", testLocation == 0 ? "Center" : "Periphery",
                 percentages[0], percentages[1], percentages[2]);
        }
        else
        {
            const char* locationName = testLocation == 0 ? "Center" : "Peripheral";
            if (rollingAccuracy.samples())
                info("{} rolling {}% (last {} trials, window {})",
                     locationName, static_cast<int>(std::lround(rollingAccuracy.percent())), rollingAccuracy.samples(), accuracyWindowTrials);
            else
                info("{} rolling N/A (last 0 trials, window {})",
                     locationName, accuracyWindowTrials);
        }

        // Next contrast per location: the tested track's level (or its fixed value);
        // the untested location stays at 0, as presented.
        const auto nextContrast = [&](int location) {
            return (contrastCalibration && location == testLocation)
                ? static_cast<float>(staircase.contrast()) : runStartContrasts[location];
        };

        // save the trial condition, responses, correctness, timing, and calibration
        // values as one entry in each per-trial user stream. Stream names and types
        // match postsaccade2; untested-location contrast fields record 0.
        storeUserStream("trialNumber", trialCounter);
        storeUserStream("testLocation", testLocation);
        storeUserStream("backgroundImageIndex", backgroundImageIndex);
        storeUserStream("contrastCalibration", contrastCalibration);
        storeUserStream("gaborCPD", mGaborCPD);
        storeUserStream("gaborPhase_deg", mGaborPhase);
        // Continuous contrast sent to the shader, captured BEFORE the response update.
        storeUserStream("gaborAmplitude_fraction", mGaborContrast);
        storeUserStream("gaborContrast_fraction", mGaborContrast);
        storeUserStream("noiseBackgroundEnabled", noiseBackgroundEnabled);
        storeUserStream("noiseBackgroundRequestedContrast_fraction", noiseBackgroundRequestedContrast);
        storeUserStream("noiseBackgroundContrast_fraction", noiseBackgroundContrast);
        storeUserStream("gaborCenterRequestedContrast_fraction", requestedContrasts[0]);
        storeUserStream("gaborCenterContrast_fraction", presentedContrasts[0]);
        storeUserStream("gaborPeripheryRequestedContrast_fraction", requestedContrasts[1]);
        storeUserStream("gaborPeripheryContrast_fraction", presentedContrasts[1]);
        // Rounded RGB equivalents for historical diagnostics only; shader uses continuous contrast.
        const auto centerRgb = gaborRgbContrast(presentedContrasts[0]);
        const auto peripheryRgb = gaborRgbContrast(presentedContrasts[1]);
        storeUserStream("gaborCenterRgbRange", centerRgb.range);
        storeUserStream("gaborPeripheryRgbRange", peripheryRgb.range);
        storeUserStream("gaborCenterRgbMin", centerRgb.minimum);
        storeUserStream("gaborCenterRgbMax", centerRgb.maximum);
        storeUserStream("gaborPeripheryRgbMin", peripheryRgb.minimum);
        storeUserStream("gaborPeripheryRgbMax", peripheryRgb.maximum);
        storeUserStream("gaborCenterRgbRange_fraction", centerRgb.rangeFraction());
        storeUserStream("gaborPeripheryRgbRange_fraction", peripheryRgb.rangeFraction());
        storeUserStream("gaborCenterMichelsonContrast_fraction", centerRgb.michelsonFraction());
        storeUserStream("gaborPeripheryMichelsonContrast_fraction", peripheryRgb.michelsonFraction());
        // Historical per-location amplitude fields also store the presented contrast.
        storeUserStream("gaborCenterAmplitude_fraction", presentedContrasts[0]);
        storeUserStream("gaborPeripheryAmplitude_fraction", presentedContrasts[1]);
        storeUserStream("staircaseLocation", testLocation);
        storeUserStream("staircaseActive", staircaseActive);
        storeUserStream("staircaseDelayEligible", staircaseDelayEligible);
        storeUserStream("staircaseCenterNextContrast_fraction", nextContrast(0));
        storeUserStream("staircasePeripheryNextContrast_fraction", nextContrast(1));
        storeUserStream("staircaseUpdated", staircaseUpdated);
        storeUserStream("staircaseStepFactor", contrastCalibration ? static_cast<float>(staircase.stepFactor()) : 0.0f);
        storeUserStream("staircaseContrastChange_fraction", staircaseUpdated
            ? static_cast<float>(staircase.lastContrastChange()) : 0.0f);
        storeUserStream("staircaseAppliedFactor", staircaseUpdated
            ? static_cast<float>(staircase.lastAppliedFactor()) : 1.0f);
        storeUserStream("staircaseStepLimited", staircaseUpdated && staircase.lastStepLimited());
        storeUserStream("staircaseLevelTrials", contrastCalibration ? staircase.levelTrials() : 0);
        storeUserStream("staircaseLevelHits", contrastCalibration ? staircase.levelHits() : 0);
        storeUserStream("staircaseDirection", contrastCalibration ? staircase.direction() : 0);
        storeUserStream("staircaseConsecutiveAdjustments", contrastCalibration ? staircase.consecutiveAdjustments() : 0);
        storeUserStream("staircaseNextContrast_fraction", contrastCalibration
            ? static_cast<float>(staircase.contrast()) : mGaborContrast);
        storeUserStream("staircaseValidTrials", contrastCalibration
            ? staircase.validTrials() : 0);
        storeUserStream("staircaseReversals", contrastCalibration
            ? staircase.reversals() : 0);
        storeUserStream("locationScored", locationScored);
        // Keep the cumulative tilt count separate from the Boolean location
        // judgment below. Eyeris assigns one fixed type to each stream name.
        storeUserStream("locationTiltCorrectCount", locationCorrect);
        storeUserStream("locationPercentCorrect", locationPercentCorrect);

        // Stable condition coding: 1/2 center CCW/CW; 3/4 periphery CCW/CW.
        storeUserStream("trialCondition", trialCondition);
        storeUserStream("changeLocation", changeLoc);
        storeUserStream("gaborTilt", gaborTilt);
        storeUserStream("gaborTiltAngle_deg", mGaborTiltAngle);
        storeUserStream("tiltResponse", tiltResponse);
        // No location judgment exists in this task. These two streams keep the
        // postsaccade2 names and types so existing analysis code still loads:
        // locationResponse is always the omission code 99, locationCorrect always false.
        storeUserStream("locationResponse", 99);
        storeUserStream("tiltCorrect", tiltCorrect);
        storeUserStream("locationCorrect", false);
        storeUserStream("includedInPercentCorrect", includeInPercentCorrect);
        storeUserStream("postSaccadeDelay_ms", postSaccadeDelayMs);
        storeUserStream("xOffset_px", xOffset);
        storeUserStream("yOffset_px", yOffset);
        storeUserStream("nCenter", nCenter);
        storeUserStream("nCenterScored", nCenterScored);
        storeUserStream("nCenterCorrect", nCenterCorrect);
        storeUserStream("nPeriphery", nPeriphery);
        storeUserStream("nPeripheryScored", nPeripheryScored);
        storeUserStream("nPeripheryCorrect", nPeripheryCorrect);
        storeUserStream("centerPercentCorrect", centerPercentCorrect);
        storeUserStream("peripheryPercentCorrect", peripheryPercentCorrect);

        // Fixed mode uses numTrials. Calibration stops once the planned trials are
        // done, the single PEST track has finished, and the two-trial block is
        // complete; numTrials is then only the attempt-budget ceiling.
        if (trialCounter >= numTrials || (contrastCalibration &&
            trialCounter >= calibrationPlannedTrials &&
            staircase.finished() && trialCounter % 2 == 0))
        {
            hideGabors();
            if (noiseBackground) noiseBackground->hide();
            if (solidBackground) solidBackground->hide();
            storeUserEvent(expEvent::stimOff);
            state = expState::FINISHED;
            saveContrastSummary();
            endTrial();
        }
        else
        {
            advanceTrialCondition();
            beginInterTrial();
        }
        break;
    }
    case expState::INTER_TRIAL:
        if (interTrialTimer.hasExpired()) beginRecalibration();
        break;
    case expState::FINISHED:
        break;
    }

}

void postsaccade_iso::streamKeyboard(const eye::signal::DataSliceKeyboardBlock::ptr_t& data)
{

    // Keyboard events are accepted only during bench/debug runs.
    using keys = source_keyboard::keyboard_keys_e;
    if (debug)
    {
        switch (state)
        {
            // Recalibration: adjust the pixel correction; confirm when aligned.
            case expState::RECALIBRATION:
                if (data->getLatest()->isKeyPressed(keys::KEY_LEFT))
                {
                    xOffset = xOffset - recalStep;
                }
                if (data->getLatest()->isKeyPressed(keys::KEY_RIGHT))
                {
                    xOffset = xOffset + recalStep;
                }
                if (data->getLatest()->isKeyPressed(keys::KEY_UP))
                {
                    yOffset = yOffset + recalStep;
                }
                if (data->getLatest()->isKeyPressed(keys::KEY_DOWN))
                {
                    yOffset = yOffset - recalStep;
                }
                // Confirm recalibration for this attempt.
                if (data->getLatest()->isKeyPressed(keys::KEY_SPACE))
                {
                     info("Recalibration complete");
                     hasRecal = true;
                }
                break;

            // Tilt: left/L1 = CCW (1), right/R1 = CW (0).
            case expState::TILT_RESPONSE:
                if (responseTimer.isRunning())
                {
                    if (data->getLatest()->isKeyPressed(keys::KEY_LEFT))
                    {
                        recordTiltResponse(1);
                    }
                    else if (data->getLatest()->isKeyPressed(keys::KEY_RIGHT))
                    {
                        recordTiltResponse(0);
                    }
                }
            break;

        default:
            break; // Ignore input outside the relevant response states.
        }
    }
}

void postsaccade_iso::streamJoypad(const eye::signal::DataSliceJoypadBlock::ptr_t& data)
{

    // Joypad release events work in both debug and tracked runs.
    using btns = source_joypad::joypad_buttons_e;
    switch (state)
    {
        // Recalibration: adjust the pixel correction; confirm when aligned.
        case expState::RECALIBRATION:
            if (data->getLatest()->isButtonReleased(btns::BUTTON_LEFT))
            {
                xOffset = xOffset - recalStep;
            }
            if (data->getLatest()->isButtonReleased(btns::BUTTON_RIGHT))
            {
                xOffset = xOffset + recalStep;
            }
            if (data->getLatest()->isButtonReleased(btns::BUTTON_UP))
            {
                yOffset = yOffset + recalStep;
            }
            if (data->getLatest()->isButtonReleased(btns::BUTTON_DOWN))
            {
                yOffset = yOffset - recalStep;
            }
            // Confirm recalibration for this attempt.
            if (data->getLatest()->isButtonReleased(btns::BUTTON_Y))
            {
                info("Recalibration complete");
                hasRecal = true;
            }
            break;

        // Tilt: left/L1 = CCW (1), right/R1 = CW (0).
        case expState::TILT_RESPONSE:
            if (responseTimer.isRunning())
            {
                if (data->getLatest()->isButtonReleased(btns::BUTTON_L1))
                {
                    recordTiltResponse(1);
                }
                else if (data->getLatest()->isButtonReleased(btns::BUTTON_R1))
                {
                    recordTiltResponse(0);
                }
            }
        break;

    default:
        break; // Ignore input outside the relevant response states.
    }
}

void postsaccade_iso::streamMonitor(const eye::signal::DataSliceMonitorBlock::ptr_t&)
{
    // Required EyeRIS callback; this task needs no action here.
}

void postsaccade_iso::streamMouse(const eye::signal::DataSliceMouseBlock::ptr_t&)
{
    // Required EyeRIS callback; this task needs no action here.
}

void postsaccade_iso::streamVideoCard(const eye::signal::DataSliceVideoCardBlock::ptr_t&)
{
    // Required EyeRIS callback; this task needs no action here.
}

void postsaccade_iso::initializeSolidBackground()
{
    solidBackground.reset();
    if (noiseBackgroundEnabled) return;
    const auto config = getConfiguration();
    const int red = config->getSolidBackgroundRed();
    const int green = config->getSolidBackgroundGreen();
    const int blue = config->getSolidBackgroundBlue();
    for (const int channel : {red, green, blue})
        if (channel < 0 || channel > 255)
            throw std::invalid_argument("solidBackgroundRed/Green/Blue must be integer RGB codes from 0 to 255");
    // Created before the stimuli so this plane remains underneath them.
    solidBackground = newSolidPlane(mDisplayW, mDisplayH, eye::graphics::RGB(red, green, blue));
    solidBackground->setPosition(0.0f, 0.0f);
    solidBackground->hide();
    info("Solid background RGB {}, {}, {}", red, green, blue);
}

void postsaccade_iso::finalize()
{
    cuePlayer.reset(); // Drain pending cues and join outside stimulus callbacks.
    // Restore identity gamma even after incomplete initialization or a save error.
    set_gamma(1.0f);

    // Save run-level metadata once EyeRIS initialization succeeded.

    if (isInitialized())
    {
        // Completed runs saved their summary before endTrial(); also preserve
        // provisional results if the operator stopped a run early.
        if (state != expState::FINISHED) saveContrastSummary();
        storeUserVariable("debug", debug);
        // 0 = central Gabor, 1 = peripheral Gabor; also saved per trial as a stream.
        storeUserVariable("testLocation", testLocation);
        storeUserVariable("gammaRed", getConfiguration()->getGammaRed());
        storeUserVariable("gammaGreen", getConfiguration()->getGammaGreen());
        storeUserVariable("gammaBlue", getConfiguration()->getGammaBlue());
        if (!noiseBackgroundEnabled)
        {
            storeUserVariable("solidBackgroundRed", getConfiguration()->getSolidBackgroundRed());
            storeUserVariable("solidBackgroundGreen", getConfiguration()->getSolidBackgroundGreen());
            storeUserVariable("solidBackgroundBlue", getConfiguration()->getSolidBackgroundBlue());
        }
        storeUserVariable("noiseBackgroundEnabled", noiseBackgroundEnabled);
        storeUserVariable("noiseBackgroundRequestedContrast", noiseBackgroundRequestedContrast);
        storeUserVariable("noiseBackgroundContrast", noiseBackgroundContrast);
        storeUserVariable("noiseBackgroundRgbSpan", noiseBackgroundRgb.range);
        storeUserVariable("noiseBackgroundRgbMin", noiseBackgroundRgb.minimum);
        storeUserVariable("noiseBackgroundRgbMax", noiseBackgroundRgb.maximum);
        storeUserVariable("noiseBackgroundRgbBaseline", GaborRgbContrast::baseline);
        storeUserVariable("interTrialDuration_ms", getConfiguration()->getInterTrialDuration());
        if (!contrastCalibration) storeUserVariable("numTrials", numTrials);
        storeUserVariable("displayHeight_px", mDisplayH);
        storeUserVariable("displayWidth_px", mDisplayW);
        // Record the active Insight viewing geometry in both display axes.
        storeUserVariable("pixelsPerArcminH", getAngleConverter()->arcmin2PixelH(1.0f));
        storeUserVariable("pixelsPerArcminV", getAngleConverter()->arcmin2PixelV(1.0f));
        storeUserVariable("crossSize_px", crossSize);
        storeUserVariable("crossWidth_px", crossWidth);
        storeUserVariable("boxSize_px", boxSize);
        storeUserVariable("crossSize_arcmin", getConfiguration()->getCrossSize());
        storeUserVariable("crossWidth_arcmin", getConfiguration()->getCrossWidth());
        storeUserVariable("boxSize_arcmin", getConfiguration()->getBoxSize());
        storeUserVariable("targetSquareSize_px", targetSquareSize);
        storeUserVariable("targetSquareSize_arcmin", getConfiguration()->getTargetSquareSize());
        storeUserVariable("gaborSigma_deg", mGaborSigma);
        storeUserVariable("baseGaborOrientation_deg", mGaborBaselineOrientation);
        storeUserVariable("gaborTiltAngleCenter_deg", gaborTiltAngles[0]);
        storeUserVariable("gaborTiltAnglePeriphery_deg", gaborTiltAngles[1]);
        storeUserVariable("gaborSize_px", mGaborSize);
        storeUserVariable("gaborSize_arcmin", getConfiguration()->getGaborSize());
        storeUserVariable("gaborDrawingSizeEffective_arcmin", mGaborSize * mPxAng);
        storeUserVariable("gaborEccentricity_px", mGaborEcc);
        storeUserVariable("gaborEccentricity_arcmin", getConfiguration()->getGaborEccentricity());
        // Effective jitter: false for the untested location even if configured true.
        storeUserVariable("centralGaborJitter", centralGaborJitter);
        storeUserVariable("peripheralGaborJitter", peripheralGaborJitter);
        storeUserVariable("gaborWalkWidth_arcmin", getConfiguration()->getGaborWalkWidthArcmin());
        storeUserVariable("gaborWalkHeight_arcmin", getConfiguration()->getGaborWalkHeightArcmin());
        storeUserVariable("gaborWalkDiffusion_arcmin2PerSecond", getConfiguration()->getGaborWalkDiffusionArcmin2PerSecond());
        storeUserVariable("gaborWalkUpdateRate_Hz", getConfiguration()->getGaborWalkUpdateRateHz());
        storeUserVariable("fixationEccentricity_px", mFixationEcc);
        storeUserVariable("fixationEccentricity_arcmin", getConfiguration()->getFixationEccentricity());
        storeUserVariable("leftFixationDuration_ms", getConfiguration()->getLeftFixationDuration());
        storeUserVariable("leftFixationTimeout_ms", getConfiguration()->getLeftFixationTimeout());
        storeUserVariable("saccadeCueFrequencyHz", getConfiguration()->getSaccadeCueFrequencyHz());
        storeUserVariable("responseCueFrequencyHz", getConfiguration()->getResponseCueFrequencyHz());
        storeUserVariable("saccadeCueDurationMs", getConfiguration()->getSaccadeCueDurationMs());
        storeUserVariable("responseCueDurationMs", getConfiguration()->getResponseCueDurationMs());
        storeUserVariable("saccadeDuration_ms", getConfiguration()->getSaccadeDuration());
        storeUserVariable("waitDuration_ms", getConfiguration()->getWaitDuration());
        storeUserVariable("centerOrientationDuration_ms", getConfiguration()->getCenterOrientationDuration());
        storeUserVariable("peripheralOrientationDuration_ms", getConfiguration()->getPeripheralOrientationDuration());
        storeUserVariable("responseDuration_ms", getConfiguration()->getResponseDuration());
        storeUserVariable("fixationRadius_arcmin", 45.0f);
        storeUserVariable("saccadeRadius_arcmin", 30.0f);

    }
}

void postsaccade_iso::teardown()
{
    // Required EyeRIS callback; this task needs no action here.
}

// Adaptive setup, trial presentation, and run summaries.

void postsaccade_iso::initializeContrastProcedure()
{
    const auto config = getConfiguration();
    const char* testedName = testLocation == 0 ? "center" : "periphery";
    // Read once: the tested stimulus keeps this frequency until the next run.
    mGaborCPD = config->getGaborCPD();
    contrastCalibration = config->isContrastCalibration();
    fixedDelaySchedule.clear();
    // Both maxima are validated and recorded; only the tested one schedules delays.
    maximumDelayMs = {maximumOnsetDelay(config->getCenterOrientationDuration(), config->getWaitDuration()),
                      maximumOnsetDelay(config->getPeripheralOrientationDuration(), config->getWaitDuration())};
    calibrationDelaySchedule.clear();
    staircase = ContrastStaircase{};
    accuracyWindowTrials = config->getAccuracyWindowTrials();
    rollingAccuracy.reset(accuracyWindowTrials);
    testWindowScored = 0;
    testWindowCorrect = 0;
    testBinScored.fill(0);
    testBinCorrect.fill(0);
    locationPresented = 0;
    locationScored = 0;
    locationCorrect = 0;
    // The untested location's contrast stays 0 for the whole run (never drawn).
    runStartContrasts = {0.0f, 0.0f};
    if (contrastCalibration)
    {
        // Only the configured start for the tested location is read and used.
        runStartContrasts[testLocation] = testLocation == 0
            ? config->getPestCenterContrast() : config->getPestPeripheralContrast();
        staircaseReversalWindow = config->getStaircaseReversalWindow();
        if (staircaseReversalWindow <= 0)
            throw std::invalid_argument("staircaseReversalWindow must be positive");
        const float signalStep = config->getStaircaseMinSignalStepRgb();
        if (!std::isfinite(signalStep) || signalStep <= 0)
            throw std::invalid_argument("PEST requires positive staircaseMinSignalStepRgb");
        // A contrast change dC changes the unwindowed peak by 127.5*dC RGB codes.
        const double minContrastStep = double(signalStep) / 127.5;
        const int maxAttempts = config->getStaircaseMaxAttemptsPerLocation();
        if (maxAttempts <= 0 || maxAttempts >= std::numeric_limits<int>::max())
            throw std::invalid_argument("staircaseMaxAttemptsPerLocation must be positive and within the supported trial range");
        calibrationPlannedTrials = config->getStaircaseTrialsPerLocation();
        const double fraction = config->getPestDelayFraction();
        const int target = pestDelayCount(calibrationPlannedTrials, fraction);
        const int eligibleAttempts = pestDelayCount(maxAttempts, fraction);
        if (target < ContrastStaircase::minEstimateSamples)
            throw std::invalid_argument("pestDelayFraction * staircaseTrialsPerLocation must round to at least 20");
        const float minimum = config->getPestMinContrast();
        const float maximum = config->getPestMaxContrast();
        // One track: every trial presents the tested location.
        staircase.reset(runStartContrasts[testLocation], target,
            eligibleAttempts, config->getStaircaseInitialFactor(), minimum, maximum,
            minContrastStep, config->getStaircaseMaxFactor());
        // Exactly round(planned * fraction) middle-bin delays among the planned
        // trials, and the same quota for the extension attempts.
        calibrationDelaySchedule =
            calibrationDelays(calibrationPlannedTrials, maxAttempts, fraction, generator, maximumDelayMs[testLocation]);
        // Two-trial balance may need one final presentation for odd limits.
        if (maxAttempts % 2 != 0)
            calibrationDelaySchedule.push_back(0);
        // numTrials only controls fixed runs; calibration has its own stopping rule.
        // Ceiling: the attempt budget rounded up to a full block of two; a finished
        // track remains displayed at a frozen contrast until the run stops.
        numTrials = ((maxAttempts + 1) / 2) * 2;
    }
    else
    {
        runStartContrasts[testLocation] = testLocation == 0
            ? config->getFixedCenterContrast() : config->getFixedPeripheralContrast();
        ContrastStaircase::validateContrast(runStartContrasts[testLocation]);
        numTrials = config->getNumTrials();
        if (numTrials <= 0)
            throw std::invalid_argument("numTrials must be positive");
        std::uniform_int_distribution<int> drawDelay(0, maximumDelayMs[testLocation]);
        fixedDelaySchedule.reserve(numTrials);
        for (int trial = 0; trial < numTrials; ++trial)
            fixedDelaySchedule.push_back(drawDelay(generator));
    }
    if (testLocation == 0)
        info("TEST LOCATION CENTER (testLocation=0): central Gabor only, it is the saccade target");
    else
        info("TEST LOCATION PERIPHERY (testLocation=1): peripheral Gabor only, central black cross is the saccade target");
    if (contrastCalibration)
        info("PRETEST, PEST ACTIVE");
    else
        info("FIXED TEST, PEST INACTIVE");
    info("Run start contrast (fraction), {} {}, {} cpd",
         testedName, runStartContrasts[testLocation], mGaborCPD);
    info("500 ms stimulus interval: {} delay 0-{} ms; initial wait {} ms",
         testedName, maximumDelayMs[testLocation], config->getWaitDuration());
    if (testLocation == 0)
        info("Tilt in degrees, center {} ({} ms)",
             config->getGaborTiltAngleCenter(), config->getCenterOrientationDuration());
    else
        info("Tilt in degrees, periphery {} ({} ms)",
             config->getGaborTiltAnglePeriphery(), config->getPeripheralOrientationDuration());
    if (contrastCalibration)
    {
        info("PEST contrast bounds (fraction), minimum {}, maximum {}",
             staircase.lowerBound(), staircase.upperBound());
        info("PEST eligible delays: {} {}-{} ms", testedName,
             delayBinUpper(maximumDelayMs[testLocation], 0) + 1, delayBinUpper(maximumDelayMs[testLocation], 1));
        info("PEST delay fraction {}, {} planned trials, {} maximum trials",
             config->getPestDelayFraction(), calibrationPlannedTrials, numTrials);
    }
    else
    {
        info("Uniform integer delays {} 0-{} ms, {} trials, contrast fixed at run start value",
             testedName, maximumDelayMs[testLocation], numTrials);
    }
}

int postsaccade_iso::selectTrialDelay() const
{
    // Gaze failures retry the same slot in the schedule, in either mode.
    if (contrastCalibration)
        return calibrationDelaySchedule.at(static_cast<std::size_t>(locationPresented));
    return fixedDelaySchedule.at(static_cast<std::size_t>(trialCounter - 1));
}

void postsaccade_iso::prepareTrialContrast()
{
    // Every condition tests the configured location (1/2 center, 3/4 periphery).
    mGaborTiltAngle = gaborTiltAngles[testLocation];
    const std::array<std::shared_ptr<eye::graphics::TexturedSurfaceShader>, 2> shaders = {mGabor1Shader, mGabor2Shader};
    for (int location = 0; location < 2; ++location)
    {
        // Refresh both uniforms on EVERY trial. The untested location is always 0,
        // so the shader draws only the tested Gabor.
        requestedContrasts[location] = location != testLocation ? 0.0f
            : contrastCalibration ? static_cast<float>(staircase.contrast()) : runStartContrasts[location];
        presentedContrasts[location] = requestedContrasts[location];
        shaders[location]->use();
        shaders[location]->setUniform(location == 0 ? "centerContrast" : "peripheryContrast", presentedContrasts[location]);
        shaders[location]->dismiss();
    }
    // Capture the contrast actually presented, before this trial updates PEST.
    mGaborContrast = presentedContrasts[testLocation];
}

void postsaccade_iso::advanceTrialCondition()
{
    // Keep both tilt directions after the PEST finishes. observe() freezes the
    // track while the planned trials complete; dropping trials would break balance.
    ++trialIndex;
    if (trialIndex >= static_cast<int>(trialList.size()))
    {
        std::shuffle(trialList.begin(), trialList.end(), generator);
        trialIndex = 0;
    }
}

void postsaccade_iso::saveContrastSummary()
{
    storeUserVariable("contrastCalibration", contrastCalibration);
    storeUserVariable("accuracyWindowTrials", accuracyWindowTrials);
    info("{} summary {} cpd, {}, completed {}", contrastCalibration ? "PRETEST" : "TEST",
         mGaborCPD, testLocation == 0 ? "center" : "periphery", state == expState::FINISHED);
    storeUserVariable("centerPestDelayMin_ms", delayBinUpper(maximumDelayMs[0], 0) + 1);
    storeUserVariable("centerPestDelayMax_ms", delayBinUpper(maximumDelayMs[0], 1));
    storeUserVariable("peripheralPestDelayMin_ms", delayBinUpper(maximumDelayMs[1], 0) + 1);
    storeUserVariable("peripheralPestDelayMax_ms", delayBinUpper(maximumDelayMs[1], 1));
    storeUserVariable("stimulusInterval_ms", stimulusIntervalMs);
    storeUserVariable("centerMaxDelay_ms", maximumDelayMs[0]);
    storeUserVariable("peripheralMaxDelay_ms", maximumDelayMs[1]);
    storeUserVariable("gaborCPD", mGaborCPD);
    storeUserVariable("contrastRunCompleted", state == expState::FINISHED);
    storeUserVariable("adaptiveVariable", std::string("gaborContrast"));
    storeUserVariable("staircaseByLocation", true);
    storeUserVariable("stimulusRendering", std::string("backgroundPlusSignedGabors"));
    storeUserVariable("gaborRgbBaseline", GaborRgbContrast::baseline);
    if (contrastCalibration)
    {
        storeUserVariable("staircaseMinContrast_fraction", static_cast<float>(staircase.lowerBound()));
        storeUserVariable("staircaseMaxContrast_fraction", static_cast<float>(staircase.upperBound()));
        storeUserVariable("staircaseReversalWindow", staircaseReversalWindow);
        storeUserVariable("pestDelayFraction", getConfiguration()->getPestDelayFraction());
        storeUserVariable("contrastTargetAccuracy_fraction", static_cast<float>(ContrastStaircase::targetAccuracy));
        storeUserVariable("staircaseTrialsPerLocation", calibrationPlannedTrials);
        storeUserVariable("staircaseEstimateWindow_trials", ContrastStaircase::minEstimateSamples);
        storeUserVariable("staircaseMaxAttemptsPerLocation", getConfiguration()->getStaircaseMaxAttemptsPerLocation());
        // The untested location's start is recorded as 0: it was never presented.
        storeUserVariable("staircaseStartContrastCenter_fraction", runStartContrasts[0]);
        storeUserVariable("staircaseStartContrastPeriphery_fraction", runStartContrasts[1]);
        storeUserVariable("staircaseInitialFactor", getConfiguration()->getStaircaseInitialFactor());
        storeUserVariable("staircaseMinSignalStepRgb", getConfiguration()->getStaircaseMinSignalStepRgb());
        storeUserVariable("staircaseMinContrastStep_fraction", static_cast<float>(staircase.minimumContrastStep()));
        storeUserVariable("staircaseMaxFactor", getConfiguration()->getStaircaseMaxFactor());
        storeUserVariable("staircaseWaldConstant", static_cast<float>(ContrastStaircase::waldConstant));
    }
    else
    {
        storeUserVariable("centerGaborContrast_fraction", runStartContrasts[0]);
        storeUserVariable("peripheralGaborContrast_fraction", runStartContrasts[1]);
    }
    // Per-location variable names match postsaccade2. The untested location is
    // saved from inert, never-reset objects (-1 estimates, false flags, 0 counts)
    // and is not reported on the console.
    const ContrastStaircase untestedStaircase{};
    const RollingAccuracy untestedAccuracy{};
    for (int index = 0; index < 2; ++index)
    {
        const bool tested = index == testLocation;
        const std::string suffix = index == 0 ? "Center" : "Periphery";
        const auto& track = tested ? staircase : untestedStaircase;
        const auto& accuracy = tested ? rollingAccuracy : untestedAccuracy;
        storeUserVariable("rollingTiltAccuracy" + suffix + "_percent", accuracy.percent());
        if (tested && !contrastCalibration && state == expState::FINISHED)
        {
            if (testWindowScored > 0)
                info("TEST {} cpd {} final cumulative tilt accuracy, middle delay bin = {}% ({} correct / {} valid responses across the full run), contrast {}",
                     mGaborCPD, suffix,
                     100.0 * testWindowCorrect / testWindowScored,
                     testWindowCorrect, testWindowScored, runStartContrasts[index]);
            else
                info("TEST {} cpd {} final cumulative tilt accuracy, middle delay bin = N/A (0 valid responses across the full run), contrast {}",
                     mGaborCPD, suffix, runStartContrasts[index]);
        }
        if (contrastCalibration)
        {
            const int count = track.reversalSamples(staircaseReversalWindow);
            const double mean = track.reversalMean(staircaseReversalWindow);
            storeUserVariable("reversalMeanContrast" + suffix + "_fraction", static_cast<float>(mean));
            const double geometricEstimate = track.threshold();
            storeUserVariable("threshold" + suffix + "_fraction", static_cast<float>(geometricEstimate));
            if (tested)
                info("PEST {} contrast threshold (75%) geometric estimate {}; last {} reversal mean {}; ready {}, valid {}, attempts {}, boundary hits {}",
                     suffix, geometricEstimate, count, mean, track.ready(), track.validTrials(),
                     track.attempts(), track.boundaryHits());
            storeUserVariable("thresholdReady" + suffix, track.ready());
            storeUserVariable("staircaseCompleted" + suffix, track.completed());
            storeUserVariable("staircaseValidTrials" + suffix, track.validTrials());
            storeUserVariable("staircaseAttempts" + suffix, track.attempts());
            storeUserVariable("staircaseReversals" + suffix, track.reversals());
            storeUserVariable("staircaseAdjustments" + suffix, track.adjustments());
            storeUserVariable("staircaseBoundaryHits" + suffix, track.boundaryHits());
        }
    }
    if (contrastCalibration && state == expState::FINISHED && staircase.ready() &&
        staircase.reversalSamples(staircaseReversalWindow) == staircaseReversalWindow)
        info("After reviewing {} cpd calibration, set contrastCalibration=false, testLocation={}, {}={}",
             static_cast<int>(mGaborCPD), testLocation,
             testLocation == 0 ? "fixedCenterContrast" : "fixedPeripheralContrast",
             static_cast<float>(staircase.reversalMean(staircaseReversalWindow)));
    else if (contrastCalibration)
        info("Calibration incomplete or failed quality checks; inspect the staircase records before a fixed run.");
}

// Both logical Gabors disappear when their shared composite is hidden; the central
// target square (periphery tests) is part of the continuous display and goes with them.
void postsaccade_iso::hideGabors() {
    gaborWalkActive = false;
    mGabor1->hide();
    if (targetSquare) targetSquare->hide();

}

void postsaccade_iso::setPeripheralGaborPosition() {
    const float x = getAngleConverter()->arcmin2PixelH(static_cast<float>(peripheralWalk.xArcmin()));
    const float y = getAngleConverter()->arcmin2PixelV(static_cast<float>(peripheralWalk.yArcmin()));

    // Update the logical peripheral center; the composite plane stays full-screen.
    mGabor2Shader->use();
    mGabor2Shader->setUniform("periphery_x", mCenterX + mGaborEcc + x);
    mGabor2Shader->setUniform("periphery_y", mCenterY + y);
    mGabor2Shader->dismiss();
}

// The central walk shares the peripheral timing and parameters, with independent draws.
void postsaccade_iso::setCentralGaborPosition() {
    const float x = getAngleConverter()->arcmin2PixelH(static_cast<float>(centralWalk.xArcmin()));
    const float y = getAngleConverter()->arcmin2PixelV(static_cast<float>(centralWalk.yArcmin()));
    mGabor1Shader->use();
    mGabor1Shader->setUniform("center_x", mCenterX + x);
    mGabor1Shader->setUniform("center_y", mCenterY + y);
    mGabor1Shader->dismiss();
}

// Distance to a center-relative target; tracked gaze arrives in calibrated arcminutes.
float postsaccade_iso::getGazePxDist(float tX_pixels, float tY_pixels, const eye::signal::DataSliceEyeBlock::ptr_t& data)
{
    auto slice = data->getLatest();
    // Apply the manual pixel correction after the arcminute-to-pixel conversion.
    const float gazeX = getAngleConverter()->arcmin2PixelH(slice->calibrated1.x()) + xOffset;
    const float gazeY = getAngleConverter()->arcmin2PixelV(slice->calibrated1.y()) + yOffset;
    return std::sqrt(

        std::pow(tX_pixels - gazeX, 2.0f)

        + std::pow(tY_pixels - gazeY, 2.0f));

}

}  // namespace user_tasks::postsaccade_iso
