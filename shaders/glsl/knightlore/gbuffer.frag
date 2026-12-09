#version 460
layout (location = 0) out vec4 outAlbedoAO;
layout (location = 1) out vec4 outNormalRoughness;
layout (location = 2) out vec4 outMetallicEmissive;

void main() {
    outAlbedoAO = vec4(0.8, 0.7, 0.6, 1.0);
    outNormalRoughness = vec4(0.0, 1.0, 0.0, 0.5);
    outMetallicEmissive = vec4(0.0, 0.0, 0.0, 0.0);
}
