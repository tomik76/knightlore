#version 460
layout(location = 0) in vec3 inPos;
layout(location = 1) in vec3 inNormal;
layout(location = 2) in vec3 inTangent;
layout(location = 3) in vec2 inUV;
layout(location = 4) in float inAO;

struct GPUPointLight {
    vec4 posRadius;
    vec4 colorIntensity;
};

layout(set = 0, binding = 0) uniform SceneUBO {
    mat4 view;
    mat4 proj;
    mat4 viewProj;
    mat4 invViewProj;
    mat4 lightViewProj;
    vec4 frustumPlanes[6];
    vec4 cameraPosTime;
    vec4 sunDirIntensity;
    vec4 sunColorNight;
    vec4 ambientSkyColor;
    vec4 ambientGroundColor;
    vec4 screenParams;
    uvec4 renderFlags;
    vec4 burstInfo;
    uvec4 emitterInfo;
    GPUPointLight lights[16];
    vec4 fireEmitters[8];
} ubo;

struct InstanceData {
    mat4 model;
    vec4 tintEmissive;
    uvec4 meshMatInfo;
    vec4 boundsSphere;
};
layout(std430, set = 0, binding = 1) readonly buffer VisInstances { InstanceData visInstances[]; };

layout(location = 0) out vec3 outWorldPos;
layout(location = 1) out vec3 outWorldNormal;
layout(location = 2) out vec3 outWorldTangent;
layout(location = 3) out vec2 outUV;
layout(location = 4) out float outVertAO;
layout(location = 5) flat out uint outInstIdx;

void main() {
    InstanceData inst = visInstances[gl_InstanceIndex];
    vec4 worldPos = inst.model * vec4(inPos, 1.0);
    mat3 normalMat = transpose(inverse(mat3(inst.model)));

    outWorldPos = worldPos.xyz;
    outWorldNormal = normalize(normalMat * inNormal);
    outWorldTangent = normalize(mat3(inst.model) * inTangent);
    outUV = inUV;
    outVertAO = inAO;
    outInstIdx = gl_InstanceIndex;

    gl_Position = ubo.viewProj * worldPos;
}
