#version 460
layout (location = 0) in vec3 inPos;

layout(push_constant) uniform PushConstants {
    mat4 lightSpaceMatrix;
} pushConstants;

void main() {
    gl_Position = pushConstants.lightSpaceMatrix * vec4(inPos, 1.0);
}
