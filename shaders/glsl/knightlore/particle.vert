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

struct Particle {
    vec4 posLife;
    vec4 velMaxLife;
    vec4 colorSize;
    vec4 rotType;
};
layout(std430, set = 0, binding = 1) readonly buffer Particles { Particle particles[]; };

layout(push_constant) uniform PushConstants {
    uvec4 params; // x: 0 = fire/embers, 1 = smoke
} pc;

layout(location = 0) out vec2 outQuadUV;
layout(location = 1) out vec4 outColor;
layout(location = 2) flat out uint outLayer;

const vec2 CORNERS[6] = vec2[](
    vec2(-1.0, -1.0), vec2(1.0, -1.0), vec2(1.0, 1.0),
    vec2(-1.0, -1.0), vec2(1.0, 1.0), vec2(-1.0, 1.0)
);

void main() {
    Particle p = particles[gl_InstanceIndex];
    uint pType = uint(p.rotType.z + 0.5);

    if (p.posLife.w <= 0.0 || pType != pc.params.x) {
        gl_Position = vec4(2.0, 2.0, 2.0, 1.0);
        outQuadUV = vec2(0.0);
        outColor = vec4(0.0);
        outLayer = 16u;
        return;
    }

    vec2 corner = CORNERS[gl_VertexIndex];
    outQuadUV = corner * 0.5 + 0.5;

    float c = cos(p.rotType.x);
    float s = sin(p.rotType.x);
    vec2 rotCorner = vec2(corner.x * c - corner.y * s, corner.x * s + corner.y * c);

    float lifeFrac = clamp(p.posLife.w / max(p.velMaxLife.w, 0.01), 0.0, 1.0);
    float age = 1.0 - lifeFrac;

    float size = p.colorSize.w;
    vec3 col = p.colorSize.rgb;
    float alpha = p.rotType.w;

    if (pType == 1u) {
        // Smoke grows larger as it rises and fades smoothly
        size *= (0.75 + age * 2.1);
        alpha *= sin(lifeFrac * 3.14159) * (1.0 - age * 0.35);
        outLayer = 17u;
    } else {
        // Fire shrinks toward flame tip and cools from gold -> orange -> deep ember red
        if (size > 0.12) {
            size *= (1.15 - age * 0.72);
            col = mix(col * vec3(1.1, 1.35, 1.6), col * vec3(0.85, 0.32, 0.08), smoothstep(0.15, 0.85, age));
        }
        alpha *= smoothstep(0.0, 0.18, age) * smoothstep(0.0, 0.65, lifeFrac);
        outLayer = 16u;
    }

    vec3 right = vec3(ubo.view[0][0], ubo.view[1][0], ubo.view[2][0]);
    vec3 up    = vec3(ubo.view[0][1], ubo.view[1][1], ubo.view[2][1]);
    vec3 worldPos = p.posLife.xyz + (right * rotCorner.x + up * rotCorner.y) * size;

    outColor = vec4(col, alpha);
    gl_Position = ubo.viewProj * vec4(worldPos, 1.0);
}
