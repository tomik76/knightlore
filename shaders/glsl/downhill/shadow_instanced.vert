#version 450

layout (location = 0) in vec3 inPos;
layout (location = 1) in vec3 inNormal;
layout (location = 2) in vec3 inColor;
layout (location = 3) in float inSurfaceType;

layout (location = 4) in vec4 inInstPosScale;
layout (location = 5) in vec4 inInstRotColor;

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

void main() {
    float yaw = inInstRotColor.x;
    float c = cos(yaw);
    float s = sin(yaw);

    vec3 p = inPos * inInstPosScale.w;
    vec3 rotPos = vec3(p.x * c + p.z * s, p.y, -p.x * s + p.z * c);

    if (inSurfaceType > 3.5 && inSurfaceType < 4.5) {
        float phase = inInstPosScale.z * 0.7 + inInstPosScale.x * 1.3;
        rotPos.y += abs(sin(ubo.sunDir.w * 6.5 + phase)) * 0.22 * inInstPosScale.w;
    }

    if (inSurfaceType > 6.5 && ubo.renderParams.w > 0.01) {
        float hMask = clamp(inPos.y * 0.25, 0.0, 1.0);
        float sway = sin(ubo.sunDir.w * 2.4 + inInstPosScale.x * 0.35 + inInstPosScale.z * 0.25);
        rotPos.x += sway * 0.14 * hMask * ubo.renderParams.w;
    }

    vec4 worldPos = vec4(rotPos + inInstPosScale.xyz, 1.0);
    gl_Position = ubo.lightSpaceMatrix * worldPos;
}
