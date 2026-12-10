#version 460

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
layout(set = 0, binding = 2) uniform sampler2DArray uPbrAtlas;

layout(location = 0) in vec3 inWorldPos;
layout(location = 1) in vec3 inWorldNormal;
layout(location = 2) in vec3 inWorldTangent;
layout(location = 3) in vec2 inUV;
layout(location = 4) in float inVertAO;
layout(location = 5) flat in uint inInstIdx;

layout(location = 0) out vec4 outAlbedoAO;
layout(location = 1) out vec4 outNormalRoughness;
layout(location = 2) out vec4 outMetallicEmissive;

void main() {
    InstanceData inst = visInstances[inInstIdx];
    uint matId = min(inst.meshMatInfo.y, 7u);

    vec4 albSample = texture(uPbrAtlas, vec3(inUV, float(matId)));
    vec4 nrmSample = texture(uPbrAtlas, vec3(inUV, float(matId + 8u)));

    vec2 nxy = nrmSample.xy * 2.0 - 1.0;
    float nz = sqrt(max(0.0, 1.0 - dot(nxy, nxy)));
    vec3 N = normalize(inWorldNormal);
    vec3 T = normalize(inWorldTangent - N * dot(inWorldTangent, N));
    vec3 B = cross(N, T);
    vec3 worldN = normalize(T * nxy.x + B * nxy.y + N * nz);

    vec3 albedo = albSample.rgb * inst.tintEmissive.rgb;
    float ao = albSample.a * inVertAO;
    float roughness = clamp(nrmSample.b, 0.05, 1.0);
    float metallic = nrmSample.a;
    float emissive = inst.tintEmissive.a;

    // Extra emissive glow for stained glass & cauldron/torches
    if (matId == 5u) {
        emissive = max(emissive, 1.35 * dot(albSample.rgb, vec3(0.4)));
    }

    outAlbedoAO = vec4(albedo, ao);
    outNormalRoughness = vec4(worldN, roughness);
    outMetallicEmissive = vec4(metallic, clamp(emissive / 4.0, 0.0, 1.0), float(inst.meshMatInfo.z & 255u) / 255.0, 1.0);
}
