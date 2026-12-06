#version 450

layout (location = 0) in vec3 inWorldPos;
layout (location = 1) in vec3 inNormal;
layout (location = 2) in vec3 inColor;
layout (location = 3) in float inSurfaceType;

layout (set = 0, binding = 0) uniform UBO {
    mat4 projection;
    mat4 view;
    vec4 cameraPos;
    vec4 sunDir;
} ubo;

layout (location = 0) out vec4 outFragColor;

float hash21(vec2 p) {
    p = fract(p * vec2(123.34, 456.21));
    p += dot(p, p + 45.32);
    return fract(p.x * p.y);
}

void main() {
    vec3 N = normalize(inNormal);
    vec3 L = normalize(ubo.sunDir.xyz);

    float ndotl = max(dot(N, L), 0.0);
    float hemi = 0.5 * N.y + 0.5;
    vec3 ambient = mix(vec3(0.16, 0.20, 0.26), vec3(0.38, 0.46, 0.56), hemi);
    vec3 sunLight = vec3(1.05, 0.98, 0.88) * ndotl;

    // Proceduralny mikro-detal nawierzchni, żeby dobrze czuć prędkość przy ziemi
    vec3 baseCol = inColor;
    if (inSurfaceType < 2.5) {
        float scale = (inSurfaceType < 0.5) ? 4.5 : 2.2;
        float grain = hash21(floor(inWorldPos.xz * scale));
        baseCol *= (0.88 + 0.24 * grain);
    }

    vec3 lit = baseCol * (ambient + sunLight);

    // Mgła odległościowa zlewająca dalekie szczyty z kolorem nieba
    float dist = length(ubo.cameraPos.xyz - inWorldPos);
    float fogFactor = 1.0 - exp(-pow(dist * 0.0022, 1.5));
    vec3 skyColor = vec3(0.52, 0.72, 0.90);

    outFragColor = vec4(mix(lit, skyColor, clamp(fogFactor, 0.0, 1.0)), 1.0);
}
