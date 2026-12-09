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
    GPUPointLight lights[16];
} ubo;

struct Particle {
    vec4 posLife;
    vec4 velMaxLife;
    vec4 colorSize;
};
layout(std430, set = 0, binding = 1) readonly buffer Particles { Particle particles[]; };

layout(location = 0) out vec2 outQuadUV;
layout(location = 1) out vec4 outColor;

const vec2 CORNERS[6] = vec2[](
    vec2(-1.0, -1.0), vec2(1.0, -1.0), vec2(1.0, 1.0),
    vec2(-1.0, -1.0), vec2(1.0, 1.0), vec2(-1.0, 1.0)
);

void main() {
    Particle p = particles[gl_InstanceIndex];
    if (p.posLife.w <= 0.0) {
        gl_Position = vec4(2.0, 2.0, 2.0, 1.0);
        outQuadUV = vec2(0.0);
        outColor = vec4(0.0);
        return;
    }

    vec2 corner = CORNERS[gl_VertexIndex];
    outQuadUV = corner * 0.5 + 0.5;

    float lifeFrac = clamp(p.posLife.w / max(p.velMaxLife.w, 0.01), 0.0, 1.0);
    float size = p.colorSize.w * (0.5 + 0.5 * lifeFrac);

    vec3 right = vec3(ubo.view[0][0], ubo.view[1][0], ubo.view[2][0]);
    vec3 up    = vec3(ubo.view[0][1], ubo.view[1][1], ubo.view[2][1]);
    vec3 worldPos = p.posLife.xyz + (right * corner.x + up * corner.y) * size;

    outColor = vec4(p.colorSize.rgb, sin(lifeFrac * 3.14159) * 0.85);
    gl_Position = ubo.viewProj * vec4(worldPos, 1.0);
}
