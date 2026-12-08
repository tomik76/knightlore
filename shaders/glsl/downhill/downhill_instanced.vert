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

layout (location = 0) out vec3 outWorldPos;
layout (location = 1) out vec3 outNormal;
layout (location = 2) out vec3 outColor;
layout (location = 3) out float outSurfaceType;
layout (location = 4) out vec4 outShadowCoord;

void main() {
    float yaw = inInstRotColor.x;
    float c = cos(yaw);
    float s = sin(yaw);

    vec3 p = inPos * inInstPosScale.w;
    vec3 rotPos = vec3(p.x * c + p.z * s, p.y, -p.x * s + p.z * c);

    // Kibice podskakują
    if (inSurfaceType > 3.5 && inSurfaceType < 4.5) {
        float phase = inInstPosScale.z * 0.7 + inInstPosScale.x * 1.3;
        rotPos.y += abs(sin(ubo.sunDir.w * 6.5 + phase)) * 0.22 * inInstPosScale.w;
    }

    // Kołysanie gałęzi, krzaków i trawy na górskim wietrze
    if (inSurfaceType > 6.5 && ubo.renderParams.w > 0.01) {
        float hMask = clamp(inPos.y * 0.25, 0.0, 1.0);
        float sway = sin(ubo.sunDir.w * 2.4 + inInstPosScale.x * 0.35 + inInstPosScale.z * 0.25);
        rotPos.x += sway * 0.14 * hMask * ubo.renderParams.w;
        rotPos.z += cos(ubo.sunDir.w * 1.9 + inInstPosScale.z * 0.4) * 0.08 * hMask * ubo.renderParams.w;
    }

    vec4 worldPos = vec4(rotPos + inInstPosScale.xyz, 1.0);
    outWorldPos = worldPos.xyz;
    outNormal = vec3(inNormal.x * c + inNormal.z * s, inNormal.y, -inNormal.x * s + inNormal.z * c);

    if (inSurfaceType > 3.5 && inSurfaceType < 4.5) {
        bool isJacket = (inColor.r > 0.95 && inColor.g > 0.95 && inColor.b > 0.95);
        outColor = isJacket ? inInstRotColor.yzw : inColor;
    } else {
        outColor = inColor * inInstRotColor.yzw;
    }

    outSurfaceType = inSurfaceType;
    outShadowCoord = ubo.lightSpaceMatrix * worldPos;
    gl_Position = ubo.projection * ubo.view * worldPos;
}
