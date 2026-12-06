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
} ubo;

layout (location = 0) out vec4 outFragColor;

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

vec3 acesFilmic(vec3 x) {
    return clamp((x * (2.51 * x + 0.03)) / (x * (2.43 * x + 0.59) + 0.14), 0.0, 1.0);
}

void main() {
    vec3 dir = normalize(inRayDir);
    vec3 sun = normalize(ubo.sunDir.xyz);

    float h = clamp(dir.y, 0.0, 1.0);
    vec3 zenithCol = vec3(0.08, 0.24, 0.58);
    vec3 horizonCol = vec3(0.46, 0.64, 0.84);
    vec3 sky = mix(horizonCol, zenithCol, pow(h, 0.55));

    // Ciepła poświata słońca i tarcza słoneczna
    float sunCos = max(dot(dir, sun), 0.0);
    sky += vec3(1.0, 0.85, 0.60) * pow(sunCos, 8.0) * 0.30;
    sky += vec3(1.4, 1.25, 0.95) * pow(sunCos, 96.0) * 0.65;
    sky += vec3(3.5, 3.2, 2.5) * smoothstep(0.9993, 0.9997, sunCos);

    // Delikatne chmury na górskiej wysokości
    if (dir.y > 0.02) {
        vec2 cloudUV = dir.xz / (dir.y + 0.18) * 1.4 + vec2(ubo.sunDir.w * 0.008, 0.0);
        float c = fbmClouds(cloudUV);
        float cloudMask = smoothstep(0.48, 0.78, c) * smoothstep(0.02, 0.25, dir.y);
        vec3 cloudCol = mix(vec3(0.75, 0.80, 0.88), vec3(1.05, 1.02, 0.96), pow(sunCos, 2.0) * 0.5 + 0.5);
        sky = mix(sky, cloudCol, cloudMask * 0.65);
    }

    vec3 mapped = acesFilmic(sky);
    outFragColor = vec4(pow(mapped, vec3(1.0 / 2.2)), 1.0);
}
