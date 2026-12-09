#version 460
layout (location = 0) in vec3 inPos;
layout (location = 1) in vec3 inNormal;
layout (location = 2) in vec3 inTangent;
layout (location = 3) in vec2 inUV;
layout (location = 4) in float inAO;

layout (location = 0) out vec4 outAlbedoAO;
layout (location = 1) out vec4 outNormalRoughness;
layout (location = 2) out vec4 outMetallicEmissive;

layout(push_constant) uniform PushConstants {
    mat4 model;
    mat4 view;
    mat4 projection;
} pushConstants;

void main() {
    gl_Position = pushConstants.projection * pushConstants.view * pushConstants.model * vec4(inPos, 1.0);
    outAlbedoAO = vec4(0.8, 0.7, 0.6, inAO);
    outNormalRoughness = vec4(normalize(inNormal), 0.5);
    outMetallicEmissive = vec4(0.0, 0.0, 0.0, 0.0);
}
