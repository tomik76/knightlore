#version 460
layout(set = 0, binding = 2) uniform sampler2DArray uAtlas;

layout(location = 0) in vec2 inQuadUV;
layout(location = 1) in vec4 inColor;
layout(location = 2) flat in uint inLayer;

layout(location = 0) out vec4 outHDR;

void main() {
    vec4 tex = texture(uAtlas, vec3(inQuadUV, float(inLayer)));
    float alpha = inColor.a * tex.a;
    if (alpha < 0.004) discard;
    outHDR = vec4(inColor.rgb * tex.rgb, alpha);
}
