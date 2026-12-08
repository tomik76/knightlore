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
    vec4 emitterPos;
    vec4 emitterVel;
    vec4 renderParams;
} ubo;

layout (set = 0, binding = 1) uniform sampler2DShadow shadowMap;
layout (set = 0, binding = 2) uniform sampler2D dirtAlbedoTex;
layout (set = 0, binding = 3) uniform sampler2D dirtNormalTex;
layout (set = 0, binding = 4) uniform sampler2D grassAlbedoTex;
layout (set = 0, binding = 5) uniform sampler2D grassNormalTex;
layout (set = 0, binding = 6) uniform sampler2D rockAlbedoTex;
layout (set = 0, binding = 7) uniform sampler2D rockNormalTex;
layout (set = 0, binding = 8) uniform sampler2D barkAlbedoTex;
layout (set = 0, binding = 9) uniform sampler2D barkNormalTex;

layout (location = 0) out vec4 outHDRColor;

const float PI = 3.14159265;

float computeShadow(vec4 shadowCoord, vec3 N, vec3 L) {
    vec3 projCoords = shadowCoord.xyz / shadowCoord.w;
    vec2 uv = projCoords.xy * 0.5 + 0.5;
    float currentDepth = projCoords.z;

    if (uv.x <= 0.0 || uv.x >= 1.0 || uv.y <= 0.0 || uv.y >= 1.0 || currentDepth >= 1.0 || currentDepth <= 0.0) {
        return 1.0;
    }

    float bias = max(0.0012 * (1.0 - max(dot(N, L), 0.0)), 0.0003);
    float refDepth = currentDepth - bias;
    vec2 texelSize = 1.0 / vec2(textureSize(shadowMap, 0));

    const vec2 offsets[4] = vec2[4](
        vec2(-0.65, -0.35),
        vec2( 0.65, -0.35),
        vec2(-0.35,  0.65),
        vec2( 0.35,  0.65)
    );
    float shadow = 0.0;
    for (int i = 0; i < 4; ++i) {
        shadow += texture(shadowMap, vec3(uv + offsets[i] * texelSize * 1.4, refDepth));
    }
    shadow *= 0.25;

    vec2 edgeDist = min(uv, 1.0 - uv);
    float edgeFade = smoothstep(0.0, 0.10, min(edgeDist.x, edgeDist.y));
    return mix(1.0, shadow, edgeFade * ubo.shadowParams.x);
}

// Trójplanarny sampling dla stromych skał i pni drzew (zero rozciągania UV!)
void sampleTriplanar(sampler2D albTex, sampler2D normTex, vec3 pos, vec3 geomN, float scale,
                     out vec3 outAlb, out vec3 outNorm, out float outRough) {
    vec3 blend = abs(geomN);
    blend = pow(blend, vec3(4.0));
    blend /= max(blend.x + blend.y + blend.z, 1e-5);

    vec2 uvX = pos.zy * scale;
    vec2 uvY = pos.xz * scale;
    vec2 uvZ = pos.xy * scale;

    outAlb = texture(albTex, uvX).rgb * blend.x
           + texture(albTex, uvY).rgb * blend.y
           + texture(albTex, uvZ).rgb * blend.z;

    vec4 nrX = texture(normTex, uvX);
    vec4 nrY = texture(normTex, uvY);
    vec4 nrZ = texture(normTex, uvZ);
    outRough = nrX.a * blend.x + nrY.a * blend.y + nrZ.a * blend.z;

    vec3 nX = nrX.xyz * 2.0 - 1.0;
    vec3 nY = nrY.xyz * 2.0 - 1.0;
    vec3 nZ = nrZ.xyz * 2.0 - 1.0;

    // Whiteout normal blending w przestrzeni świata
    vec3 wX = vec3(0.0, nX.y, nX.x);
    vec3 wY = vec3(nY.x, 0.0, nY.y);
    vec3 wZ = vec3(nZ.x, nZ.y, 0.0);
    outNorm = normalize(geomN + (wX * blend.x + wY * blend.y + wZ * blend.z) * 0.75);
}

// Cook-Torrance GGX PBR
float distributionGGX(vec3 N, vec3 H, float roughness) {
    float a = roughness * roughness;
    float a2 = a * a;
    float NdotH = max(dot(N, H), 0.0);
    float denom = (NdotH * NdotH * (a2 - 1.0) + 1.0);
    return a2 / max(PI * denom * denom, 1e-5);
}

float geometrySchlickGGX(float NdotV, float roughness) {
    float r = roughness + 1.0;
    float k = (r * r) / 8.0;
    return NdotV / max(NdotV * (1.0 - k) + k, 1e-5);
}

float geometrySmith(vec3 N, vec3 V, vec3 L, float roughness) {
    return geometrySchlickGGX(max(dot(N, V), 0.0), roughness)
         * geometrySchlickGGX(max(dot(N, L), 0.0), roughness);
}

vec3 fresnelSchlick(float cosTheta, vec3 F0) {
    return F0 + (1.0 - F0) * pow(clamp(1.0 - cosTheta, 0.0, 1.0), 5.0);
}

void main() {
    vec3 geomN = normalize(inNormal);
    vec3 L = normalize(ubo.sunDir.xyz);
    vec3 V = normalize(ubo.cameraPos.xyz - inWorldPos);

    vec3 albedo = pow(max(inColor, vec3(0.0)), vec3(2.2));
    vec3 N = geomN;
    float roughness = 0.85;
    float metallic = 0.0;
    float subsurface = 0.0;

    if (inSurfaceType < 2.5) {
        // Teren i głazy: płynne mieszanie Ścieżka (0) -> Trawa (1) -> Skała (2)
        float grassW = clamp(inSurfaceType, 0.0, 1.0);
        float rockW  = clamp(inSurfaceType - 1.0, 0.0, 1.0);
        float dirtW  = 1.0 - grassW;
        grassW *= (1.0 - rockW);

        vec2 uvDirt = inWorldPos.xz * 0.28;
        vec2 uvGrass = inWorldPos.xz * 0.34;

        vec3 dAlb = pow(texture(dirtAlbedoTex, uvDirt).rgb, vec3(2.2));
        vec4 dNR  = texture(dirtNormalTex, uvDirt);
        vec3 dN   = normalize(geomN + vec3((dNR.x * 2.0 - 1.0), 0.0, (dNR.y * 2.0 - 1.0)) * 0.70);

        vec3 gAlb = pow(texture(grassAlbedoTex, uvGrass).rgb, vec3(2.2));
        vec4 gNR  = texture(grassNormalTex, uvGrass);
        vec3 gN   = normalize(geomN + vec3((gNR.x * 2.0 - 1.0), 0.0, (gNR.y * 2.0 - 1.0)) * 0.65);

        vec3 rAlb = vec3(0.0);
        vec3 rN = geomN;
        float rRough = 0.75;
        if (rockW > 0.01) {
            sampleTriplanar(rockAlbedoTex, rockNormalTex, inWorldPos, geomN, 0.22, rAlb, rN, rRough);
            rAlb = pow(rAlb, vec3(2.2));
        }

        vec3 texAlb = dAlb * dirtW + gAlb * grassW + rAlb * rockW;
        albedo *= texAlb * 1.15;
        N = normalize(dN * dirtW + gN * grassW + rN * rockW);
        roughness = dNR.a * dirtW + gNR.a * grassW + rRough * rockW;

        // Śnieg alpejski na wysokich szczytach powyżej 355 m (oprócz stromych ścian)
        float snowMask = smoothstep(355.0, 415.0, inWorldPos.y) * smoothstep(0.42, 0.75, geomN.y);
        if (snowMask > 0.01) {
            albedo = mix(albedo, vec3(0.88, 0.92, 0.97), snowMask);
            roughness = mix(roughness, 0.36, snowMask);
            N = normalize(mix(N, geomN, snowMask * 0.6));
        }
    } else if (inSurfaceType > 5.5 && inSurfaceType < 6.5) {
        // Kora drzew (trójplanarny mapping)
        vec3 bAlb, bN;
        float bRough;
        sampleTriplanar(barkAlbedoTex, barkNormalTex, inWorldPos, geomN, 0.55, bAlb, bN, bRough);
        albedo *= pow(bAlb, vec3(2.2)) * 1.2;
        N = bN;
        roughness = bRough;
    } else if (inSurfaceType > 6.5) {
        // Igliwie, krzaki, trawa na wietrze (półprzezroczystość pod słońce!)
        subsurface = 0.55;
        roughness = 0.72;
    } else if (inSurfaceType > 4.5 && inSurfaceType < 5.5) {
        // Metaliczny lakier roweru, złote lagi i tarcze hamulcowe
        metallic = 0.65;
        roughness = 0.24;
    }

    float NdotL = max(dot(N, L), 0.0);
    float NdotV = max(dot(N, V), 0.001);
    vec3 H = normalize(L + V);

    float shadowFactor = computeShadow(inShadowCoord, geomN, L);

    // Cook-Torrance Specular + Diffuse
    vec3 F0 = mix(vec3(0.04), albedo, metallic);
    float NDF = distributionGGX(N, H, roughness);
    float G = geometrySmith(N, V, L, roughness);
    vec3 F = fresnelSchlick(max(dot(H, V), 0.0), F0);

    vec3 kS = F;
    vec3 kD = (vec3(1.0) - kS) * (1.0 - metallic);
    vec3 specular = (NDF * G * F) / max(4.0 * NdotV * NdotL, 0.001);

    vec3 sunRadiance = vec3(3.1, 2.80, 2.35);
    vec3 directLight = (kD * albedo / PI + specular) * sunRadiance * NdotL * shadowFactor;

    // Półprzezroczystość liści i igieł przy patrzeniu pod słońce
    if (subsurface > 0.01) {
        float backLight = pow(max(dot(V, -L), 0.0), 3.5);
        directLight += albedo * sunRadiance * backLight * subsurface * (0.35 + 0.65 * shadowFactor);
    }

    // Środowiskowe światło nieba + odbicie nieba (Fresnel sky IBL) + ciepłe odbicie od ziemi
    float hemi = 0.5 * N.y + 0.5;
    vec3 skyEnv = mix(vec3(0.09, 0.08, 0.07), vec3(0.24, 0.34, 0.52), hemi);
    vec3 skyReflect = mix(vec3(0.26, 0.36, 0.52), vec3(0.10, 0.24, 0.55), clamp(reflect(-V, N).y, 0.0, 1.0));
    vec3 envFresnel = fresnelSchlick(NdotV, F0) * (1.0 - roughness * 0.75);
    vec3 ambient = kD * albedo * skyEnv + envFresnel * skyReflect * 0.65;

    vec3 hdrColor = ambient + directLight;

    // Rozproszenie atmosferyczne w powietrzu (Aerial Perspective)
    float dist = length(ubo.cameraPos.xyz - inWorldPos);
    float fogFactor = 1.0 - exp(-pow(max(dist - 80.0, 0.0) * 0.00072, 1.35));

    vec3 viewDir = -V;
    float vh = clamp(viewDir.y, 0.0, 1.0);
    vec3 skyFog = mix(vec3(0.55, 0.72, 0.92), vec3(0.11, 0.28, 0.65), pow(vh, 0.52));
    float sunCos = max(dot(viewDir, L), 0.0);
    skyFog += vec3(1.1, 0.88, 0.58) * pow(sunCos, 8.0) * 0.38;

    outHDRColor = vec4(mix(hdrColor, skyFog, clamp(fogFactor, 0.0, 1.0)), 1.0);
}
