#version 450

layout(location = 0) in vec3 inFragPos;
layout(location = 1) in vec3 inNormal;
layout(location = 2) in vec3 inColor;

layout(location = 0) out vec4 outFragColor;

void main()
{
	const vec3 lightPos = vec3(50.0, 100.0, 50.0);
	vec3 norm = normalize(inNormal);
	vec3 lightDir = normalize(lightPos - inFragPos);
	float diff = max(dot(norm, lightDir), 0.0);
	outFragColor = vec4((0.3 + diff) * inColor, 1.0);
}
