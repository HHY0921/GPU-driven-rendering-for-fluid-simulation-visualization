#pragma once
#include "raylib.h"
#include <vector>

// Since GLSL passes vectors as vec4, we don't use vec3
// instead we use vec4 and put last element in the vector as null/other function
struct Particle {
    Vector4 position; // xyz: 位置, w: 保留
    Vector4 velocity; // xyz: 速度, w: 保留
    Vector4 color;    // rgba: 0.0 ~ 1.0
};

// 初始化或重置所有粒子
inline void InitParticles(std::vector<Particle>& particles, int count, float flowSpeed) {
    particles.resize(count);
    for (int i = 0; i < count; i++) {
        particles[i].position = {
            (float)GetRandomValue(-800, 800) / 100.0f,
            (float)GetRandomValue(-200, 400) / 100.0f,
            (float)GetRandomValue(-300, 300) / 100.0f,
            1.0f
        };
        particles[i].velocity = { flowSpeed, 0.0f, 0.0f, 0.0f };
        particles[i].color = { 0.1f, 0.5f, 1.0f, 0.25f };
    }
}