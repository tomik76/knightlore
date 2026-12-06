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
    vec4 sunDir;       // xyz = kierunek do słońca, w = czas (s)
    vec4 shadowParams; // x = siła cienia
} ubo;

layout (push_constant) uniform PushConsts {
    mat4 model;
} pushConsts;

layout (location = 0) out vec3 outWorldPos;
layout (location = 1) out vec3 outNormal;
layout (location = 2) out vec3 outColor;
layout (location = 3) out float outSurfaceType;
layout (location = 4) out vec4 outShadowCoord;

void main() {
    vec4 worldPos = pushConsts.model * vec4(inPos, 1.0);
    outWorldPos = worldPos.xyz;
    outNormal = mat3(pushConsts.model) * inNormal;
    outColor = inColor;
    outSurfaceType = inSurfaceType;
    outShadowCoord = ubo.lightSpaceMatrix * worldPos;
    gl_Position = ubo.projection * ubo.view * worldPos;
}
