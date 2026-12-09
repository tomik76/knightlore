#version 460
layout(set = 0, binding = 0) uniform sampler2D uFinalLDR;
layout(location = 0) in vec2 inUV;
layout(location = 0) out vec4 outSwapchain;

void main() {
    outSwapchain = vec4(texture(uFinalLDR, inUV).rgb, 1.0);
}
