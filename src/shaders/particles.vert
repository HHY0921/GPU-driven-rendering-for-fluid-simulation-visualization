#version 430 core

struct Particle {
    vec4 position;
    vec4 velocity;
};

layout(std430, binding = 0) readonly buffer ParticleBuffer {
    Particle particles[];
};

layout(std430, binding = 1) readonly buffer VisibleIndicesBuffer {
    uint visibleIndices[];
};

uniform mat4 matView;
uniform mat4 matProj;
uniform int useCulling;

out vec4 vColor;
out vec2 vUV;

void main() {
    uint pIdx;
    int corner;

    if (useCulling != 0) {
        // GPU Indirect 模式：每個 Instance 代表 1 顆可見粒子，頂點 0~2 構成三角形
        pIdx = visibleIndices[gl_InstanceID];
        corner = gl_VertexID;
    } else {
        // CPU 模式維持原本索引方式
        pIdx = uint(gl_VertexID / 3);
        corner = gl_VertexID % 3;
    }

    vec3 pos = particles[pIdx].position.xyz;
    vec3 vel = particles[pIdx].velocity.xyz;

    float speed = length(vel);
    float t = clamp(speed / 8.0, 0.0, 1.0);
    vec3 slowColor = vec3(0.05, 0.35, 1.0);
    vec3 fastColor = vec3(1.0, 0.15, 0.05);
    vColor = vec4(mix(slowColor, fastColor, t), 0.35);

    vec2 uv = vec2(0.0);
    if (corner == 0) uv = vec2(-1.732, -1.0);
    if (corner == 1) uv = vec2( 1.732, -1.0);
    if (corner == 2) uv = vec2( 0.0,    2.0);
    vUV = uv;

    float radius = 0.03;
    vec4 viewPos = matView * vec4(pos, 1.0);
    viewPos.xy += uv * radius;

    gl_Position = matProj * viewPos;
}