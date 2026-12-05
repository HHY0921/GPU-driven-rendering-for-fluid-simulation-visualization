#version 430 core

struct Particle {
    vec4 position;
    vec4 velocity;
};

layout(std430, binding = 0) readonly buffer ParticleBuffer {
    Particle particles[];
};

uniform mat4 matView;
uniform mat4 matProj;

out vec4 vColor;
out vec2 vUV;

void main() {
    // 每 3 個頂點組成 1 顆粒子
    int pIdx = gl_VertexID / 3;
    int corner = gl_VertexID % 3;

    vec3 pos = particles[pIdx].position.xyz;
    vec3 vel = particles[pIdx].velocity.xyz;

    // 依速度映射顏色：慢(藍) -> 快(紅)
    float speed = length(vel);
    float t = clamp(speed / 8.0, 0.0, 1.0); // 速度 0~8 映射到 0~1，可依需求調整分母
    vec3 slowColor = vec3(0.05, 0.35, 1.0); // 藍
    vec3 fastColor = vec3(1.0, 0.15, 0.05); // 紅
    vColor = vec4(mix(slowColor, fastColor, t), 0.35);

    // 用單一三角形包住半徑為 1 的內切圓（UV 空間）
    vec2 uv = vec2(0.0);
    if (corner == 0) uv = vec2(-1.732, -1.0);
    if (corner == 1) uv = vec2( 1.732, -1.0);
    if (corner == 2) uv = vec2( 0.0,    2.0);
    vUV = uv;

    // 在 View Space 展開，確保粒子永遠面向攝影機（Billboard）
    float radius = 0.03;
    vec4 viewPos = matView * vec4(pos, 1.0);
    viewPos.xy += uv * radius;

    gl_Position = matProj * viewPos;
}