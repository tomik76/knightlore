#version 450

layout (location = 0) in vec2 inUV;
layout (set = 0, binding = 1) uniform sampler2D srcTex;

layout (push_constant) uniform BlurPush {
    vec4 dirParams; // xy = kierunek (1,0) albo (0,1)
} push;

layout (location = 0) out vec4 outColor;

void main() {
    vec2 texel = 1.0 / vec2(textureSize(srcTex, 0));
    vec2 stepUV = push.dirParams.xy * texel * 1.75;

    const float weights[5] = float[5](0.227027, 0.1945946, 0.1216216, 0.054054, 0.016216);
    vec3 result = texture(srcTex, inUV).rgb * weights[0];
    for (int i = 1; i < 5; ++i) {
        result += texture(srcTex, inUV + stepUV * float(i)).rgb * weights[i];
        result += texture(srcTex, inUV - stepUV * float(i)).rgb * weights[i];
    }
    outColor = vec4(result, 1.0);
}
