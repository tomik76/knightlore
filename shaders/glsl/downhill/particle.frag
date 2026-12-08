#version 450

layout (location = 0) in vec2 inUV;
layout (location = 1) in vec4 inColor;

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

layout (location = 0) out vec4 outHDRColor;

void main() {
    float d = length(inUV * 2.0 - 1.0);
    float alpha = smoothstep(1.0, 0.15, d) * inColor.a;
    if (alpha < 0.01) discard;

    // Ciepłe podświetlenie kurzu przez słońce
    vec3 lit = pow(inColor.rgb, vec3(2.2)) * vec3(2.0, 1.85, 1.60);
    outHDRColor = vec4(lit, alpha);
}
