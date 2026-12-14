//
// copyright (c) 2017-2020 Santini Designs. All rights reserved.
//

#pragma once

#include <basic/types.hpp>

#include <eye/protocol.hpp>
#include <cmath>
#include <sstream>
#include <locale>
#include <stdexcept>
#include <string>
#include <iomanip>
#include <limits>

namespace user_tasks::postsaccade_iso {

/**
 * Launch defaults and Insight protocol properties for the post-saccade isolation task.
 */
struct postsaccade_isoConfiguration : public eye::protocol::EyerisTaskConfiguration
{
    using ptr_t = std::shared_ptr<postsaccade_isoConfiguration>;

    // EyeRIS configuration factory; other supplies the saved JSON prototype.
    [[maybe_unused]]
    static ptr_t factory_ptr(const basic::types::JSON::sptr_t& other)
    {
        return std::make_shared<postsaccade_isoConfiguration>(other);
    }

    // initialize* supplies defaults; saved Insight protocol properties override them.
    // Settings are read at launch. Rebuild after editing these C++ defaults.
    explicit postsaccade_isoConfiguration(basic::types::JSON::sptr_t other) :
        EyerisTaskConfiguration(other)
    {

        // true: timed gaze simulation and keyboard input; false: actual gaze checks.
        // Joypad controls are available in both modes.
        initializeDebug(false);

        // Values passed directly to set_gamma(), preserving the lab correction.
        initializeGammaRed(1.0f / 2.338f);
        initializeGammaGreen(1.0f / 2.169f);
        initializeGammaBlue(1.0f / 2.211f);

        initializeNoiseBackgroundEnabled(true);

        // Integer RGB codes for the solid background when noise is disabled.
        initializeSolidBackgroundRed(128);
        initializeSolidBackgroundGreen(128);
        initializeSolidBackgroundBlue(128);

        // Scale noise contrast around mid-gray without changing the .bin assets.
        initializeNoiseBackgroundContrast(0.3f);

        // Tested location for the whole run: 0 = central Gabor (the saccade target),
        // 1 = peripheral Gabor (a central black cross becomes the saccade target).
        // Only this location's Gabor is drawn; any other value is rejected at launch.
        initializeTestLocation(0);

        // Completed trials in fixed mode; adaptive mode uses the PEST budgets below.
        initializeNumTrials(200);

        // Pixels moved by each manual recalibration button/key event.
        initializeRecalStep(6);

        // Cross stroke width in arcminutes; converted to pixels using viewing geometry.
        initializeCrossWidth(6);

        // Full cross length in arcminutes.
        initializeCrossSize(15);

        // Side length in arcminutes of the solid black central saccade-target square,
        // drawn only when testLocation == 1; slightly larger than the left cross.
        initializeTargetSquareSize(20);

        // Legacy left response-box metadata only; no response box or location outline is drawn.
        initializeBoxSize(30);

        // Linux beep cues, read at launch; saved Insight values override defaults.
        initializeSaccadeCueFrequencyHz(1760);
        initializeResponseCueFrequencyHz(1760);
        initializeSaccadeCueDurationMs(100);
        initializeResponseCueDurationMs(100);

        // Gabor geometry, contrast, and adaptive procedure.

        // Nominal drawing-size metadata in arcminutes; runtime records at least 10 sigma.
        // Actual support comes from the full-screen shader's radial envelope.
        initializeGaborSize(210.0f);

        // Carrier spatial frequency in cycles/degree, fixed for the run.
        initializeGaborCPD(8.0f);

        // PEST bounds on sinusoidal amplitude (0 = absent, 1 = +/-0.5).
        // Steps crossing a bound land on it, including sub-minimum-step moves.
        initializePestMinContrast(0.0f);
        initializePestMaxContrast(1.0f);

        // Calibrate the tested location at the selected CPD, then enter its estimate
        // for a fixed run using the same gaborCPD. Only the contrast settings that
        // match testLocation are used; the other location is always drawn at 0.
        initializeContrastCalibration(true);

        initializePestCenterContrast(1.0f);
        initializePestPeripheralContrast(1.0f);
        initializeFixedCenterContrast(0.8f);
        initializeFixedPeripheralContrast(0.8f);

        // Last N valid tilt responses at the tested location used for console accuracy.
        initializeAccuracyWindowTrials(10);

        // Final reversal window for the arithmetic PEST threshold estimate.
        initializeStaircaseReversalWindow(4);

        // Planned presentations at the tested location, including delays outside PEST.
        // The fraction below scales the PEST response and attempt budgets.
        initializeStaircaseTrialsPerLocation(200);

        // Fraction of calibration delays in the tested location's middle delay bin.
        // Outside-window draws cover remaining delays up to 500 - waitDuration - location duration.
        initializePestDelayFraction(0.75f);

        // Presentation budget including omissions; eligible attempts are scaled by the fraction.
        initializeStaircaseMaxAttemptsPerLocation(220);

        // Sole defaults for PEST launch settings. initializeContrastProcedure()
        // passes these values directly to the single track; no algorithm fallbacks.
        // Initial multiplicative PEST factor; history adapts its size.
        initializeStaircaseInitialFactor(2.0f);
        // Nominal peak excursion in pre-gamma RGB codes per adjustment.
        initializeStaircaseMinSignalStepRgb(1.0f);
        initializeStaircaseMaxFactor(4.0f);

        // Carrier axis in degrees; 180 produces vertical bars. Restored after each tilt.
        initializeGaborBaselineOrientation(180.0f);

        // Signed tilt uses these positive magnitudes, in degrees, by location.
        initializeGaborTiltAngleCenter(45.0f);

        initializeGaborTiltAnglePeriphery(45.0f);

        // Peripheral Gabor: 480 arcmin = 8 degrees right of the central target.
        initializeGaborEccentricity(480);

        // Jitter applies only to the tested location; the untested Gabor never moves.
        initializeCentralGaborJitter(false);
        initializePeripheralGaborJitter(true);

        // Full width/height of the tested Gabor's reflecting walk box, in arcminutes.
        initializeGaborWalkWidthArcmin(20.0f);
        initializeGaborWalkHeightArcmin(40.0f);

        // Per scheduled step, axis variance = 2 * diffusion / updateRate; zero freezes position.
        initializeGaborWalkDiffusionArcmin2PerSecond(15.0f);

        // Maximum scheduled walk-step rate; missed callbacks do not cause catch-up bursts.
        initializeGaborWalkUpdateRateHz(120.0f);

        // Initial fixation stays 4 degrees left, independent of target spacing.
        initializeFixationEccentricity(240);

        // Degrees: nominal visible diameter is 6 * sigma = 2 degrees.
        initializeGaborSigma(1.0f / 3.0f);

        // Framework clear color; the visible noise/solid planes have their own intensities.
        setBackgroundColor(eye::graphics::RGB(127, 127, 127));

        // Timer durations in milliseconds; state transitions occur on eye-stream callbacks.

        // Minimum time from left cue onset before accepting current gaze inside.
        // Acquisition timeout starts afterward; no continuous fixation hold.
        initializeLeftFixationDuration(400);
        // Acquisition deadline after the minimum left-fixation interval, in ms.
        initializeLeftFixationTimeout(2000);

        // Time allowed to reach the central 30-arcmin gaze window.
        initializeSaccadeDuration(2000);

        // Initial wait after saccade verification, included in the 500 ms total interval.
        initializeWaitDuration(3);

        // Duration of each Gabor's orientation change; only the tested location's value is used.
        initializeCenterOrientationDuration(25);
        initializePeripheralOrientationDuration(50);

        // Tilt-response timeout; a missing response is saved as 99.
        initializeResponseDuration(5000);

        // Hold existing stimuli and pause the Gabor walk before the next attempt.
        initializeInterTrialDuration(500);

    }

    // Property declarations: internal ID, Insight JSON key, generated accessor suffix.
    // Keep JSON keys stable so saved protocols continue to load.
    LC_PROPERTY_BOOL(
        DEBUG,
        "debug",
        Debug
    );

    LC_PROPERTY_INT(SACCADE_CUE_FREQUENCY_HZ, "saccadeCueFrequencyHz", SaccadeCueFrequencyHz);
    LC_PROPERTY_INT(RESPONSE_CUE_FREQUENCY_HZ, "responseCueFrequencyHz", ResponseCueFrequencyHz);
    LC_PROPERTY_INT(SACCADE_CUE_DURATION_MS, "saccadeCueDurationMs", SaccadeCueDurationMs);
    LC_PROPERTY_INT(RESPONSE_CUE_DURATION_MS, "responseCueDurationMs", ResponseCueDurationMs);

    LC_PROPERTY_FLOAT(GAMMA_RED, "gammaRed", GammaRed);
    LC_PROPERTY_FLOAT(GAMMA_GREEN, "gammaGreen", GammaGreen);
    LC_PROPERTY_FLOAT(GAMMA_BLUE, "gammaBlue", GammaBlue);
    LC_PROPERTY_BOOL(NOISE_BACKGROUND_ENABLED, "noiseBackgroundEnabled", NoiseBackgroundEnabled);
    LC_PROPERTY_INT(SOLID_BACKGROUND_RED, "solidBackgroundRed", SolidBackgroundRed);
    LC_PROPERTY_INT(SOLID_BACKGROUND_GREEN, "solidBackgroundGreen", SolidBackgroundGreen);
    LC_PROPERTY_INT(SOLID_BACKGROUND_BLUE, "solidBackgroundBlue", SolidBackgroundBlue);
    LC_PROPERTY_FLOAT(NOISE_BACKGROUND_CONTRAST, "noiseBackgroundContrast", NoiseBackgroundContrast);
    LC_PROPERTY_BOOL(CONTRAST_CALIBRATION, "contrastCalibration", ContrastCalibration);
    // Text transport avoids dependence on Insight's numeric editor/type inference
    // at the whole-number defaults 0 and 1. Runtime accessors still return floats.
    LC_PROPERTY_STRING(PEST_CENTER_CONTRAST, "pestCenterContrast", PestCenterContrastText);
    LC_PROPERTY_STRING(PEST_PERIPHERAL_CONTRAST, "pestPeripheralContrast", PestPeripheralContrastText);
    LC_PROPERTY_STRING(PEST_MIN_CONTRAST, "pestMinContrast", PestMinContrastText);
    LC_PROPERTY_STRING(PEST_MAX_CONTRAST, "pestMaxContrast", PestMaxContrastText);

    static float parsePestContrast(const std::string& text, const char* key)
    {
        std::istringstream input(text);
        input.imbue(std::locale::classic());
        float value;
        if (!(input >> value) || !std::isfinite(value) || value < 0 || value > 1)
            throw std::invalid_argument(std::string(key) + " must be decimal text in [0,1]; received: " + text);
        input >> std::ws;
        if (!input.eof())
            throw std::invalid_argument(std::string(key) + " contains trailing characters: " + text);
        return value;
    }

    static std::string pestContrastText(float value)
    {
        std::ostringstream output;
        output.imbue(std::locale::classic());
        output << std::setprecision(std::numeric_limits<float>::max_digits10) << value;
        return output.str();
    }

    float getPestCenterContrast() const { return parsePestContrast(getPestCenterContrastText(), "pestCenterContrast"); }
    float getPestPeripheralContrast() const { return parsePestContrast(getPestPeripheralContrastText(), "pestPeripheralContrast"); }
    float getPestMinContrast() const { return parsePestContrast(getPestMinContrastText(), "pestMinContrast"); }
    float getPestMaxContrast() const { return parsePestContrast(getPestMaxContrastText(), "pestMaxContrast"); }
    void initializePestCenterContrast(float value) { initializePestCenterContrastText(pestContrastText(value)); }
    void initializePestPeripheralContrast(float value) { initializePestPeripheralContrastText(pestContrastText(value)); }
    void initializePestMinContrast(float value) { initializePestMinContrastText(pestContrastText(value)); }
    void initializePestMaxContrast(float value) { initializePestMaxContrastText(pestContrastText(value)); }
    LC_PROPERTY_FLOAT(FIXED_CENTER_CONTRAST, "fixedCenterContrast", FixedCenterContrast);
    LC_PROPERTY_FLOAT(FIXED_PERIPHERAL_CONTRAST, "fixedPeripheralContrast", FixedPeripheralContrast);
    LC_PROPERTY_INT(ACCURACY_WINDOW_TRIALS, "accuracyWindowTrials", AccuracyWindowTrials);
    LC_PROPERTY_INT(STAIRCASE_REVERSAL_WINDOW, "staircaseReversalWindow", StaircaseReversalWindow);
    LC_PROPERTY_FLOAT(PEST_DELAY_FRACTION, "pestDelayFraction", PestDelayFraction);
    LC_PROPERTY_FLOAT(STAIRCASE_INITIAL_FACTOR, "staircaseInitialFactor", StaircaseInitialFactor);
    LC_PROPERTY_FLOAT(STAIRCASE_MIN_SIGNAL_STEP_RGB, "staircaseMinSignalStepRgb", StaircaseMinSignalStepRgb);
    LC_PROPERTY_FLOAT(STAIRCASE_MAX_FACTOR, "staircaseMaxFactor", StaircaseMaxFactor);
    LC_PROPERTY_FLOAT(GABOR_TILT_ANGLE_CENTER, "gaborTiltAngleCenter", GaborTiltAngleCenter);
    LC_PROPERTY_FLOAT(GABOR_TILT_ANGLE_PERIPHERY, "gaborTiltAnglePeriphery", GaborTiltAnglePeriphery);
    LC_PROPERTY_INT(STAIRCASE_TRIALS_PER_LOCATION, "staircaseTrialsPerLocation", StaircaseTrialsPerLocation);
    LC_PROPERTY_INT(STAIRCASE_MAX_ATTEMPTS_PER_LOCATION,
                    "staircaseMaxAttemptsPerLocation", StaircaseMaxAttemptsPerLocation);

    // 0 = central Gabor, 1 = peripheral Gabor; validated in initialize().
    LC_PROPERTY_INT(TEST_LOCATION, "testLocation", TestLocation);

    // Number of trials in the fixed-contrast experiment.
    LC_PROPERTY_INT(
        NUM_TRIALS,
        "numTrials",
        NumTrials
    );

    LC_PROPERTY_UINT(CENTER_ORIENTATION_DURATION, "centerOrientationDuration", CenterOrientationDuration);
    LC_PROPERTY_UINT(PERIPHERAL_ORIENTATION_DURATION, "peripheralOrientationDuration", PeripheralOrientationDuration);

    LC_PROPERTY_INT(
        RECAL_STEP,
        "recalStep",
        RecalStep
    );

    LC_PROPERTY_UINT(
            CROSS_WIDTH,
            "crossWidth",
            CrossWidth
    );

    LC_PROPERTY_UINT(
            CROSS_SIZE,
            "crossSize",
            CrossSize
    );

    LC_PROPERTY_UINT(
            TARGET_SQUARE_SIZE,
            "targetSquareSize",
            TargetSquareSize
    );

    LC_PROPERTY_UINT(
            BOX_SIZE,
            "boxSize",
            BoxSize
    );

    LC_PROPERTY_FLOAT(
            GABOR_SIZE,
            "gaborSize",
            GaborSize
    );

    LC_PROPERTY_FLOAT(
            GABOR_CPD,
            "gaborCPD",
            GaborCPD
    );

    LC_PROPERTY_FLOAT(
        GABOR_BASELINE_ORIENTATION,
        "gaborBaselineOrientation",
        GaborBaselineOrientation
    );

    LC_PROPERTY_INT(
            GABOR_ECCENTRICITY,
            "gaborEccentricity",
            GaborEccentricity
    );

    LC_PROPERTY_BOOL(PERIPHERAL_GABOR_JITTER, "peripheralGaborJitter", PeripheralGaborJitter);
    LC_PROPERTY_BOOL(CENTRAL_GABOR_JITTER, "centralGaborJitter", CentralGaborJitter);
    LC_PROPERTY_FLOAT(GABOR_WALK_WIDTH_ARCMIN, "gaborWalkWidthArcmin", GaborWalkWidthArcmin);
    LC_PROPERTY_FLOAT(GABOR_WALK_HEIGHT_ARCMIN, "gaborWalkHeightArcmin", GaborWalkHeightArcmin);
    LC_PROPERTY_FLOAT(GABOR_WALK_DIFFUSION,
                      "gaborWalkDiffusionArcmin2PerSecond", GaborWalkDiffusionArcmin2PerSecond);
    LC_PROPERTY_FLOAT(GABOR_WALK_UPDATE_RATE,
                      "gaborWalkUpdateRateHz", GaborWalkUpdateRateHz);

    LC_PROPERTY_INT(
        FIXATION_ECCENTRICITY,
        "fixationEccentricity",
        FixationEccentricity
    );

    LC_PROPERTY_FLOAT(
        GABOR_SIGMA,
        "gaborSigma",
        GaborSigma
    );

    LC_PROPERTY_UINT(
        LEFT_FIXATION_DURATION,
        "leftFixationDuration",
        LeftFixationDuration
    );

    LC_PROPERTY_UINT(
        LEFT_FIXATION_TIMEOUT,
        "leftFixationTimeout",
        LeftFixationTimeout
    );

    LC_PROPERTY_UINT(
        SACCADE_DURATION,
        "saccadeDuration",
        SaccadeDuration
    );

    LC_PROPERTY_UINT(
        WAIT_DURATION,
        "waitDuration",
        WaitDuration
    );

    LC_PROPERTY_UINT(
        RESPONSE_DURATION,
        "responseDuration",
        ResponseDuration
    );

    LC_PROPERTY_UINT(INTER_TRIAL_DURATION, "interTrialDuration", InterTrialDuration);

};

}  // namespace user_tasks::postsaccade_iso
