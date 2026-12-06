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

    // Kibice podskakują i dopingują!
    if (inSurfaceType > 3.5) {
        float phase = inInstPosScale.z * 0.7 + inInstPosScale.x * 1.3;
        rotPos.y += abs(sin(ubo.sunDir.w * 6.5 + phase)) * 0.24 * inInstPosScale.w;
    }

    vec4 worldPos = vec4(rotPos + inInstPosScale.xyz, 1.0);
    outWorldPos = worldPos.xyz;
    outNormal = vec3(inNormal.x * c + inNormal.z * s, inNormal.y, -inNormal.x * s + inNormal.z * c);

    if (inSurfaceType > 3.5) {
        // Białe części modelu kibica (kurtka/czapka) biorą kolor z instancji
        bool isJacket = (inColor.r > 0.95 && inColor.g > 0.95 && inColor.b > 0.95);
        outColor = isJacket ? inInstRotColor.yzw : inColor;
    } else {
        outColor = inColor * inInstRotColor.yzw;
    }

    outSurfaceType = inSurfaceType;
    outShadowCoord = ubo.lightSpaceMatrix * worldPos;
    gl_Position = ubo.projection * ubo.view * worldPos;
}
