#version 450

layout (location = 0) in vec3 inWorldPos;
layout (location = 1) in vec3 inNormal;
layout (location = 2) in vec3 inColor;
layout (location = 3) in float inSurfaceType;
layout (location = 4) in vec4 inShadowCoord;

layout (set = 0, binding = 0) uniform UBO {
    mat4 projection;
    mat4 view;
    mat4 invViewProj;
    mat4 lightSpaceMatrix;
    vec4 cameraPos;
    vec4 sunDir;
    vec4 shadowParams;
} ubo;

layout (set = 0, binding = 1) uniform sampler2D shadowMap;

layout (location = 0) out vec4 outFragColor;

float hash21(vec2 p) {
    p = fract(p * vec2(127.1, 311.7));
    p += dot(p, p + 34.23);
    return fract(p.x * p.y);
}

float smoothNoise(vec2 p) {
    vec2 i = floor(p);
    vec2 f = fract(p);
    f = f * f * (3.0 - 2.0 * f);
    return mix(mix(hash21(i), hash21(i + vec2(1.0, 0.0)), f.x),
               mix(hash21(i + vec2(0.0, 1.0)), hash21(i + vec2(1.0, 1.0)), f.x), f.y);
}

float fbm2(vec2 p) {
    float v = 0.0;
    float a = 0.5;
    for (int i = 0; i < 3; ++i) {
        v += a * smoothNoise(p);
        p *= 2.13;
        a *= 0.5;
    }
    return v;
}

float computeShadow(vec4 shadowCoord, vec3 N, vec3 L) {
    vec3 projCoords = shadowCoord.xyz / shadowCoord.w;
    vec2 uv = projCoords.xy * 0.5 + 0.5;
    float currentDepth = projCoords.z;

    if (uv.x <= 0.0 || uv.x >= 1.0 || uv.y <= 0.0 || uv.y >= 1.0 || currentDepth >= 1.0 || currentDepth <= 0.0) {
        return 1.0;
    }

    float bias = max(0.0016 * (1.0 - max(dot(N, L), 0.0)), 0.0004);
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

vec3 acesFilmic(vec3 x) {
    return clamp((x * (2.51 * x + 0.03)) / (x * (2.43 * x + 0.59) + 0.14), 0.0, 1.0);
}

void main() {
    vec3 geomN = normalize(inNormal);
    vec3 L = normalize(ubo.sunDir.xyz);
    vec3 V = normalize(ubo.cameraPos.xyz - inWorldPos);

    // Konwersja koloru bazowego do przestrzeni liniowej
    vec3 albedo = pow(max(inColor, vec3(0.0)), vec3(2.2));
    vec3 N = geomN;
    float specPower = 12.0;
    float specStrength = 0.04;

    if (inSurfaceType < 2.5) {
        // Proceduralna normal mapa dla ziemi, trawy i skał!
        float scale = (inSurfaceType < 0.5) ? 3.2 : (inSurfaceType < 1.5 ? 2.2 : 1.6);
        float eps = 0.12;
        float h0 = fbm2(inWorldPos.xz * scale);
        float hx = fbm2((inWorldPos.xz + vec2(eps, 0.0)) * scale);
        float hz = fbm2((inWorldPos.xz + vec2(0.0, eps)) * scale);

        float bumpAmp = (inSurfaceType < 0.5) ? 0.35 : (inSurfaceType < 1.5 ? 0.45 : 0.65);
        vec3 bump = vec3((h0 - hx) * bumpAmp, 0.0, (h0 - hz) * bumpAmp);
        N = normalize(geomN + bump);

        float detail = fbm2(inWorldPos.xz * scale * 2.4);
        albedo *= (0.76 + 0.48 * detail);

        if (inSurfaceType < 0.5) {
            // Wilgotna ziemia na ścieżce ma delikatny połysk
            specPower = 24.0;
            specStrength = 0.08;
        } else if (inSurfaceType > 1.5) {
            // Skała / głaz
            specPower = 32.0;
            specStrength = 0.12;
        }
    } else if (inSurfaceType > 4.5) {
        // Metal / lakier roweru i kask
        specPower = 72.0;
        specStrength = 0.45;
    }

    float ndotl = max(dot(N, L), 0.0);
    float shadowFactor = computeShadow(inShadowCoord, geomN, L);

    // Oświetlenie niebem (hemisphere ambient) + światło słońca + odbicia lustrzane
    float hemi = 0.5 * N.y + 0.5;
    vec3 ambient = mix(vec3(0.05, 0.07, 0.11), vec3(0.22, 0.30, 0.42), hemi);
    vec3 sunCol = vec3(2.6, 2.35, 1.95);

    vec3 H = normalize(L + V);
    float spec = pow(max(dot(N, H), 0.0), specPower) * specStrength;

    vec3 lit = albedo * (ambient + sunCol * ndotl * shadowFactor) + sunCol * spec * shadowFactor;

    // Mgła odległościowa spójna z kolorem nieba w sky.frag
    float dist = length(ubo.cameraPos.xyz - inWorldPos);
    float fogFactor = 1.0 - exp(-pow(max(dist - 55.0, 0.0) * 0.0009, 1.4));

    vec3 viewDir = -V;
    float vh = clamp(viewDir.y, 0.0, 1.0);
    vec3 skyFog = mix(vec3(0.46, 0.64, 0.84), vec3(0.08, 0.24, 0.58), pow(vh, 0.55));
    float sunCos = max(dot(viewDir, L), 0.0);
    skyFog += vec3(1.0, 0.85, 0.60) * pow(sunCos, 8.0) * 0.30;

    vec3 finalLinear = mix(lit, skyFog, clamp(fogFactor, 0.0, 1.0));
    vec3 mapped = acesFilmic(finalLinear);
    outFragColor = vec4(pow(mapped, vec3(1.0 / 2.2)), 1.0);
}
