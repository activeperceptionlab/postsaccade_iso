// Add signed Gabor modulation to the calibrated-pipeline RGB background.
#version 430 core
uniform sampler2D textureSampler; // Existing noise/solid RGB background; includes midgray once.
// Absolute framebuffer coordinates in pixels (same convention as gl_FragCoord).
uniform float center_x;
uniform float center_y;
uniform float periphery_x;
uniform float periphery_y;
uniform float CPD = 10; // Cycles/degree; launch code supplies the configured run value.
uniform float phi = 0; // Shared trial carrier phase in degrees; converted to radians below.
uniform float orientation_deg = 180;
uniform float periphery_orientation_deg = 180;
// Independent continuous contrast amplitudes in [0,1], supplied before each trial.
uniform float centerContrast = 1;
uniform float peripheryContrast = 1;
uniform float pxAngle = 1; // Arcminutes per horizontal pixel.
uniform float sigma = 1; // Gaussian standard deviation in degrees.
in vec2 textureLocation;
out vec4 fragmentColor;
const float PI = 3.14159265358979323846;
float signalAt(vec2 center, float orientation, float amplitude)
{
    // p: center-relative angular position in degrees; 60 arcminutes = 1 degree.
    vec2 p = (gl_FragCoord.xy - center) * pxAngle / 60.0;
    // Full-screen composition must not evaluate carriers outside their support.
    // This is the same five-sigma zero used by the existing radial tail taper.
    if (amplitude == 0.0 || dot(p,p) >= 25.0 * sigma * sigma)
        return 0.0;
    float theta = radians(orientation);
    // xp: projection along the rotated carrier axis, in degrees.
    float xp = dot(p, vec2(cos(theta), sin(theta)));
    float carrier = cos(2.0 * PI * xp * CPD + radians(phi));
    // Apply the Gaussian once, then smoothly remove its tails from 3 to 5 sigma.
    float envelope = exp(-dot(p,p) / (2.0 * sigma * sigma))
        * (1.0 - smoothstep(3.0 * sigma, 5.0 * sigma, length(p)));
    // Signed deviation only: contrast 1 gives +/-0.5 before windowing.
    return 0.5 * amplitude * envelope * carrier;
}
void main()
{
    vec3 background = texture(textureSampler, textureLocation).rgb;
    float modulation = signalAt(vec2(center_x, center_y), orientation_deg, centerContrast)
        + signalAt(vec2(periphery_x, periphery_y), periphery_orientation_deg, peripheryContrast);
    // Opaque composite: background appears once and is never attenuated.
    // Clamp only the final sum, before the existing calibrated display pipeline.
    // No second midgray baseline, normalization, or contrast-dependent opacity.
    fragmentColor = vec4(clamp(background + vec3(modulation), 0.0, 1.0), 1.0);
}
