#version 460
layout(location = 0) in vec2 inQuadUV;
layout(location = 1) in vec4 inColor;
layout(location = 0) out vec4 outHDR;

void main() {
    float d = length(inQuadUV * 2.0 - 1.0);
    float glow = exp(-d * d * 3.8) * smoothstep(1.0, 0.2, d);
    outHDR = vec4(inColor.rgb * glow * 1.8, inColor.a * glow);
}
