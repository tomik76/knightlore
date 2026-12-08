#version 450

layout (location = 0) in vec3 inPos;
layout (location = 1) in vec3 inNormal;
layout (location = 2) in vec3 inColor;
layout (location = 3) in float inSurfaceType;

layout (set = 0, binding = 0) uniform UBO {
    mat4 projection;
    mat4 view;
    mat4 invViewProj;
    mat4 lightSpaceMatrix;
    vec4 cameraPos;
    vec4 sunDir;
    vec4 shadowParams;
    vec4 emitterPos;
    vec4 emitterVel;
    vec4 renderParams;
} ubo;

layout (push_constant) uniform PushConsts {
    mat4 model;
} pushConsts;

void main() {
    gl_Position = ubo.lightSpaceMatrix * pushConsts.model * vec4(inPos, 1.0);
}
