#version 460
layout(location = 0) in vec3 inPos;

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

void main() {
    mat4 model = visInstances[gl_InstanceIndex].model;
    gl_Position = ubo.lightViewProj * model * vec4(inPos, 1.0);
}
