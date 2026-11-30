#version 430 core

struct Particle {
    vec4 position;
    vec4 velocity;
    vec4 color;
};

layout(std430, binding = 0) readonly buffer ParticleBuffer {
    Particle particles[];
};

uniform mat4 mvp;
out vec4 vColor;

void main() {
    // 每 3 個頂點組成 1 顆粒子
    int pIdx = gl_VertexID / 3;
    int corner = gl_VertexID % 3;

    vec3 pos = particles[pIdx].position.xyz;
    vColor = particles[pIdx].color;

    // 粒子半徑調小，避免半透明 Overdraw 拖慢 FPS
    float size = 0.03;
    vec3 offset = vec3(0.0);
    if (corner == 0) offset = vec3(-size, -size, 0.0);
    if (corner == 1) offset = vec3( size, -size, 0.0);
    if (corner == 2) offset = vec3( 0.0,   size, 0.0);

    gl_Position = mvp * vec4(pos + offset, 1.0);
}