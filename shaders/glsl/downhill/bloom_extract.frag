#version 450

layout (location = 0) in vec2 inUV;
layout (set = 0, binding = 1) uniform sampler2D hdrTex;
layout (location = 0) out vec4 outColor;

void main() {
    vec3 col = texture(hdrTex, inUV).rgb;
    float lum = dot(col, vec3(0.2126, 0.7152, 0.0722));
    float contrib = max(0.0, lum - 1.05) / max(lum, 1e-4);
    outColor = vec4(col * contrib, 1.0);
}
