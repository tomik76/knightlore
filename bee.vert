#version 450

layout(location = 0) in vec3 inPos;
layout(location = 1) in vec3 inNormal;

layout(location = 0) out vec3 outFragPos;
layout(location = 1) out vec3 outNormal;
layout(location = 2) out vec3 outColor;

layout(binding = 0) uniform UBO {
	mat4 projection;
	mat4 view;
} ubo;

// Per-object data: 64 + 16 = 80 bytes (the spec guarantees at least 128)
layout(push_constant) uniform Push {
	mat4 model;
	vec4 color;
} pc;

void main()
{
	vec4 world = pc.model * vec4(inPos, 1.0);
	outFragPos = world.xyz;
	outNormal = mat3(transpose(inverse(pc.model))) * inNormal;
	outColor = pc.color.rgb;
	gl_Position = ubo.projection * ubo.view * world;
}
