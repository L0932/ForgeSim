#version 460 core
layout(location = 0) in vec3 aPosition;
layout(location = 1) in vec3 aColor;
uniform mat4 uView;
uniform mat4 uProjection;
out vec3 vColor;
out vec3 vLocalPosition;
out vec3 vEyePosition;
void main()
{
    vec4 eye = uView * vec4(aPosition, 1.0);
    gl_Position = uProjection * eye;
    vEyePosition = eye.xyz;
    vLocalPosition = aPosition;
    vColor = aColor;
}
