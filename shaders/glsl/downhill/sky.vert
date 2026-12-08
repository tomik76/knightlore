#version 450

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

layout (location = 0) out vec3 outRayDir;

void main() {
    vec2 uv = vec2((gl_VertexIndex << 1) & 2, gl_VertexIndex & 2);
    vec2 ndc = uv * 2.0 - 1.0;
    vec4 farWorld = ubo.invViewProj * vec4(ndc, 1.0, 1.0);
    outRayDir = farWorld.xyz / farWorld.w - ubo.cameraPos.xyz;
    gl_Position = vec4(ndc, 0.99999, 1.0);
}
