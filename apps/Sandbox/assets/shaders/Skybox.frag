#version 460 core

in vec3 vDirection;

uniform samplerCube uEnvironmentMap;
uniform float uEnvironmentIntensity;
uniform bool uFlipEnvironmentVertically;

out vec4 fragColor;

void main()
{
    vec3 direction=normalize(vDirection);
    if (uFlipEnvironmentVertically) direction.y=-direction.y;
    // Let the projected pixel footprint select a mip level when the
    // background is minified; magnification still samples the base level.
    vec3 environmentColor = texture(uEnvironmentMap, direction).rgb;

	fragColor =
		vec4(
			environmentColor *
			max(uEnvironmentIntensity, 0.0),
			1.0);
}