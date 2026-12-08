#version 450

struct DustParticle {
    vec4 posLife;
    vec4 velSize;
    vec4 color;
};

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

layout (std430, set = 0, binding = 10) readonly buffer ParticleBuffer {
    DustParticle particles[];
};

layout (location = 0) out vec2 outUV;
layout (location = 1) out vec4 outColor;

void main() {
    DustParticle p = particles[gl_InstanceIndex];
    if (p.posLife.w <= 0.0) {
        gl_Position = vec4(2.0, 2.0, 2.0, 1.0);
        outUV = vec2(0.0);
        outColor = vec4(0.0);
        return;
    }

    const vec2 corners[6] = vec2[6](
        vec2(-1.0, -1.0), vec2(1.0, -1.0), vec2(1.0, 1.0),
        vec2(-1.0, -1.0), vec2(1.0,  1.0), vec2(-1.0, 1.0)
    );
    vec2 c = corners[gl_VertexIndex];
    outUV = c * 0.5 + 0.5;

    vec3 camRight = vec3(ubo.view[0][0], ubo.view[1][0], ubo.view[2][0]);
    vec3 camUp    = vec3(ubo.view[0][1], ubo.view[1][1], ubo.view[2][1]);
    vec3 worldPos = p.posLife.xyz + (camRight * c.x + camUp * c.y) * p.velSize.w;

    float lifeFade = clamp(p.posLife.w * 1.4, 0.0, 1.0);
    outColor = vec4(p.color.rgb, p.color.a * lifeFade);
    gl_Position = ubo.projection * ubo.view * vec4(worldPos, 1.0);
}
