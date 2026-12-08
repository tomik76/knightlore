#version 450

layout (location = 0) in vec2 inUV;

layout (set = 0, binding = 0) uniform UBO {
    mat4 projection;
    mat4 view;
    mat4 invViewProj;
    mat4 lightSpaceMatrix;
    vec4 cameraPos;   // w = speed km/h
    vec4 sunDir;
    vec4 shadowParams; // yz = sunUV, w = sunVisible
    vec4 emitterPos;
    vec4 emitterVel;
    vec4 renderParams; // x = bloomStrength, y = godRayStrength, z = fxaaEnabled
} ubo;

layout (set = 0, binding = 1) uniform sampler2D hdrTex;
layout (set = 0, binding = 2) uniform sampler2D depthTex;
layout (set = 0, binding = 3) uniform sampler2D bloomTex;

layout (location = 0) out vec4 outFragColor;

vec3 acesFilmic(vec3 x) {
    return clamp((x * (2.51 * x + 0.03)) / (x * (2.43 * x + 0.59) + 0.14), 0.0, 1.0);
}

vec3 toneMapAndGamma(vec3 hdr) {
    return pow(acesFilmic(hdr), vec3(1.0 / 2.2));
}

float luma(vec3 c) {
    return dot(c, vec3(0.299, 0.587, 0.114));
}

void main() {
    vec3 hdr = texture(hdrTex, inUV).rgb;

    // 1. Addytywny HDR Bloom
    if (ubo.renderParams.x > 0.01) {
        hdr += texture(bloomTex, inUV).rgb * ubo.renderParams.x;
    }

    // 2. Screen-Space Volumetric Sun Shafts (God Rays)
    if (ubo.renderParams.y > 0.01 && ubo.shadowParams.w > 0.01) {
        vec2 sunUV = ubo.shadowParams.yz;
        vec2 delta = (sunUV - inUV) / 12.0;
        vec2 sampleUV = inUV;
        float illumDecay = 1.0;
        float rays = 0.0;

        for (int i = 0; i < 12; ++i) {
            sampleUV += delta;
            if (sampleUV.x >= 0.0 && sampleUV.x <= 1.0 && sampleUV.y >= 0.0 && sampleUV.y <= 1.0) {
                float d = texture(depthTex, sampleUV).r;
                // Piksel nieba (d > 0.9995) przepuszcza promienie słońca między drzewami i górami
                float skyOpen = step(0.9995, d);
                rays += skyOpen * illumDecay * 0.085;
            }
            illumDecay *= 0.92;
        }
        float sunDistFade = clamp(1.0 - length(inUV - sunUV) * 0.9, 0.0, 1.0);
        hdr += vec3(1.35, 1.05, 0.65) * rays * ubo.renderParams.y * ubo.shadowParams.w * (0.35 + 0.65 * sunDistFade);
    }

    vec3 ldr = toneMapAndGamma(hdr);

    // 3. Szybkie FXAA wygładzające poszarpane krawędzie drzew, taśmy i szprych
    if (ubo.renderParams.z > 0.5) {
        vec2 texel = 1.0 / vec2(textureSize(hdrTex, 0));
        vec3 cNW = toneMapAndGamma(texture(hdrTex, inUV + vec2(-1.0, -1.0) * texel).rgb);
        vec3 cNE = toneMapAndGamma(texture(hdrTex, inUV + vec2( 1.0, -1.0) * texel).rgb);
        vec3 cSW = toneMapAndGamma(texture(hdrTex, inUV + vec2(-1.0,  1.0) * texel).rgb);
        vec3 cSE = toneMapAndGamma(texture(hdrTex, inUV + vec2( 1.0,  1.0) * texel).rgb);

        float lM  = luma(ldr);
        float lNW = luma(cNW), lNE = luma(cNE), lSW = luma(cSW), lSE = luma(cSE);
        float lMin = min(lM, min(min(lNW, lNE), min(lSW, lSE)));
        float lMax = max(lM, max(max(lNW, lNE), max(lSW, lSE)));

        vec2 dir;
        dir.x = -((lNW + lNE) - (lSW + lSE));
        dir.y =  ((lNW + lSW) - (lNE + lSE));
        float dirReduce = max((lNW + lNE + lSW + lSE) * 0.03125, 0.0078125);
        float rcpDirMin = 1.0 / (min(abs(dir.x), abs(dir.y)) + dirReduce);
        dir = clamp(dir * rcpDirMin, vec2(-4.0), vec2(4.0)) * texel;

        vec3 rgbA = 0.5 * (
            toneMapAndGamma(texture(hdrTex, inUV + dir * (1.0 / 3.0 - 0.5)).rgb) +
            toneMapAndGamma(texture(hdrTex, inUV + dir * (2.0 / 3.0 - 0.5)).rgb));
        vec3 rgbB = rgbA * 0.5 + 0.25 * (
            toneMapAndGamma(texture(hdrTex, inUV + dir * -0.5).rgb) +
            toneMapAndGamma(texture(hdrTex, inUV + dir *  0.5).rgb));
        float lB = luma(rgbB);
        ldr = (lB < lMin || lB > lMax) ? rgbA : rgbB;
    }

    // 4. Delikatna winieta prędkości (wzmacnia poczucie pędu przy > 50 km/h)
    float speedFactor = clamp((ubo.cameraPos.w - 25.0) / 65.0, 0.0, 1.0);
    float distCenter = length(inUV - vec2(0.5)) * 1.414;
    float vignette = 1.0 - smoothstep(0.55, 1.25, distCenter) * (0.14 + 0.20 * speedFactor);
    ldr *= vignette;

    outFragColor = vec4(ldr, 1.0);
}
