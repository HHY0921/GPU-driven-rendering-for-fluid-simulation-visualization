#pragma once
#include "raylib.h"
#include <vector>

// Since GLSL passes vectors as vec4, we don't use vec3
// instead we use vec4 and put last element in the vector as null/other function
// don't need color since speed represent color
struct Particle {
    Vector4 position; // xyz: 位置, w: 保留
    Vector4 velocity; // xyz: 速度, w: 保留
};

// 初始化或重置所有粒子
inline void InitParticles(std::vector<Particle>& particles, int count, float flowSpeed,
                            float nozzleWidth, float nozzleCenterY, float nozzleCenterZ) {
    particles.resize(count);
    for (int i = 0; i < count; i++) {
        particles[i].position = {
            (float)GetRandomValue(-800, 800) / 100.0f,
            (float)GetRandomValue((nozzleCenterY - (nozzleWidth / 2)) * 100, (nozzleCenterY + (nozzleWidth / 2)) * 100) / 100.0f,
            (float)GetRandomValue((nozzleCenterZ - (nozzleWidth / 2)) * 100, (nozzleCenterZ + (nozzleWidth / 2)) * 100) / 100.0f,
            1.0f
        };
        particles[i].velocity = { flowSpeed, 0.0f, 0.0f, 0.0f };
    }
}