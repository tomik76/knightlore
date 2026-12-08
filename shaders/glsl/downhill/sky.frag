#version 450

layout (location = 0) in vec3 inRayDir;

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

float hash21(vec2 p) {
    p = fract(p * vec2(127.1, 311.7));
    p += dot(p, p + 34.23);
    return fract(p.x * p.y);
}

float noise2(vec2 p) {
    vec2 i = floor(p);
    vec2 f = fract(p);
    f = f * f * (3.0 - 2.0 * f);
    return mix(mix(hash21(i), hash21(i + vec2(1.0, 0.0)), f.x),
               mix(hash21(i + vec2(0.0, 1.0)), hash21(i + vec2(1.0, 1.0)), f.x), f.y);
}

float fbmClouds(vec2 p) {
    float v = 0.0;
    float a = 0.5;
    for (int i = 0; i < 4; ++i) {
        v += a * noise2(p);
        p *= 2.04;
        a *= 0.5;
    }
    return v;
}

void main() {
    vec3 dir = normalize(inRayDir);
    vec3 sun = normalize(ubo.sunDir.xyz);

    float h = clamp(dir.y, 0.0, 1.0);
    vec3 zenithCol = vec3(0.11, 0.28, 0.65);
    vec3 horizonCol = vec3(0.55, 0.72, 0.92);
    vec3 sky = mix(horizonCol, zenithCol, pow(h, 0.52));

    float sunCos = max(dot(dir, sun), 0.0);
    sky += vec3(1.1, 0.88, 0.58) * pow(sunCos, 8.0) * 0.38;
    sky += vec3(1.8, 1.45, 0.95) * pow(sunCos, 64.0) * 0.75;
    // Wysokoenergetyczna tarcza słońca HDR (napędza Bloom i God Rays!)
    sky += vec3(12.0, 10.5, 7.5) * smoothstep(0.9992, 0.9997, sunCos);

    if (dir.y > 0.015) {
        vec2 cloudUV = dir.xz / (dir.y + 0.16) * 1.35 + vec2(ubo.sunDir.w * 0.007, ubo.sunDir.w * 0.002);
        float c = fbmClouds(cloudUV);
        float cloudMask = smoothstep(0.47, 0.76, c) * smoothstep(0.015, 0.22, dir.y);
        float silverLining = pow(sunCos, 6.0) * 1.4;
        vec3 cloudCol = mix(vec3(0.70, 0.76, 0.85), vec3(1.45, 1.38, 1.25) + vec3(silverLining), pow(sunCos, 2.0) * 0.5 + 0.5);
        sky = mix(sky, cloudCol, cloudMask * 0.72);
    }

    outHDRColor = vec4(sky, 1.0);
}
