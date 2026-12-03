#version 460 core
in vec3 vColor;
in vec3 vLocalPosition;
in vec3 vEyePosition;
uniform mat4 uView;
uniform mat4 uProjection;
// Opacity, world spacing, logical viewport height, reserved.
uniform vec4 uGridParameters;
// Fade center X/Z relative to the local grid anchor, radial fade distance, reserved.
uniform vec4 uGridFade;
out vec4 fragColor;
void main()
{
    float alpha = uGridParameters.x;
    if (uGridParameters.y > 0.0)
    {
        float depth = max(-vEyePosition.z, 1e-6);
        vec3 planeNormal = normalize(mat3(uView) * vec3(0.0, 1.0, 0.0));
        float grazing = abs(dot(normalize(vEyePosition), planeNormal));
        float pixels = uGridParameters.y * abs(uProjection[1][1]) * uGridParameters.z
            * grazing / (2.0 * depth);
        // Suppress repeated lines before they collapse into subpixel horizon noise.
        alpha *= smoothstep(1.5, 4.0, pixels);
    }
    if (uGridFade.z > 0.0)
    {
        float radius = length(vLocalPosition.xz - uGridFade.xy) / uGridFade.z;
        alpha *= 1.0 - smoothstep(0.55, 1.0, radius);
    }
    if (alpha <= 0.001) discard;
    fragColor = vec4(vColor, alpha);
}
