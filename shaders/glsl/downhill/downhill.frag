#version 450

layout (location = 0) in vec3 inWorldPos;
layout (location = 1) in vec3 inNormal;
layout (location = 2) in vec3 inColor;
layout (location = 3) in float inSurfaceType;
layout (location = 4) in vec4 inShadowCoord;

layout (set = 0, binding = 0) uniform UBO {
    mat4 projection;
    mat4 view;
    mat4 lightSpaceMatrix;
    vec4 cameraPos;
    vec4 sunDir;
    vec4 shadowParams;
} ubo;

layout (set = 0, binding = 1) uniform sampler2D shadowMap;

layout (location = 0) out vec4 outFragColor;

float hash21(vec2 p) {
    p = fract(p * vec2(123.34, 456.21));
    p += dot(p, p + 45.32);
    return fract(p.x * p.y);
}

float computeShadow(vec4 shadowCoord, vec3 N, vec3 L) {
    vec3 projCoords = shadowCoord.xyz / shadowCoord.w;
    vec2 uv = projCoords.xy * 0.5 + 0.5;
    float currentDepth = projCoords.z;

    if (uv.x <= 0.0 || uv.x >= 1.0 || uv.y <= 0.0 || uv.y >= 1.0 || currentDepth >= 1.0 || currentDepth <= 0.0) {
        return 1.0;
    }

    float bias = max(0.0018 * (1.0 - max(dot(N, L), 0.0)), 0.00045);
    vec2 texelSize = 1.0 / vec2(textureSize(shadowMap, 0));

    float shadow = 0.0;
    for (int x = -1; x <= 1; ++x) {
        for (int y = -1; y <= 1; ++y) {
            float pcfDepth = texture(shadowMap, uv + vec2(x, y) * texelSize).r;
            shadow += (currentDepth - bias > pcfDepth) ? 0.0 : 1.0;
        }
    }
    shadow /= 9.0;

    vec2 edgeDist = min(uv, 1.0 - uv);
    float edgeFade = smoothstep(0.0, 0.08, min(edgeDist.x, edgeDist.y));
    return mix(1.0, shadow, edgeFade * ubo.shadowParams.x);
}

void main() {
    vec3 N = normalize(inNormal);
    vec3 L = normalize(ubo.sunDir.xyz);

    float ndotl = max(dot(N, L), 0.0);
    float shadowFactor = computeShadow(inShadowCoord, N, L);

    float hemi = 0.5 * N.y + 0.5;
    vec3 ambient = mix(vec3(0.16, 0.21, 0.29), vec3(0.38, 0.47, 0.58), hemi);
    vec3 sunLight = vec3(1.12, 1.03, 0.90) * ndotl * shadowFactor;

    vec3 baseCol = inColor;
    if (inSurfaceType < 2.5) {
        float scale = (inSurfaceType < 0.5) ? 4.5 : 2.2;
        float grain = hash21(floor(inWorldPos.xz * scale));
        baseCol *= (0.88 + 0.24 * grain);
    }

    vec3 lit = baseCol * (ambient + sunLight);

    float dist = length(ubo.cameraPos.xyz - inWorldPos);
    float fogFactor = 1.0 - exp(-pow(dist * 0.0020, 1.5));
    vec3 skyColor = vec3(0.52, 0.72, 0.90);

    outFragColor = vec4(mix(lit, skyColor, clamp(fogFactor, 0.0, 1.0)), 1.0);
}
