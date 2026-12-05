#pragma once
#include "particles.h"
#include "raymath.h"
#include <vector>
#include <cstdint>

// 與 GLSL 相同的 PCG 亂數，確保行為一致
inline float CpuRand(uint32_t& seed) {
    seed = seed * 747796405u + 2891336453u;
    uint32_t word = ((seed >> ((seed >> 28u) + 4u)) ^ seed) * 277803737u;
    word = (word >> 22u) ^ word;
    return (float)word / 4294967295.0f;
}

inline void UpdateParticlesCPU(
    std::vector<Particle>& particles,
    int activeCount,
    float dt,
    float elapsedTime,
    float flowSpeed,
    Vector3 sphereCenter,
    float sphereRadius,
    float noiseScale,
    float curlStrength
) {
    const Vector3 targetVel = { flowSpeed, 0.0f, 0.0f };
    const float margin = 0.05f;
    const float blend = 2.0f * dt;

    for (int i = 0; i < activeCount; i++) {
        Vector3 pos = { particles[i].position.x, particles[i].position.y, particles[i].position.z };
        Vector3 vel = { particles[i].velocity.x, particles[i].velocity.y, particles[i].velocity.z };

        // 1. 基礎流場（之後隊友實作 Curl Noise 後，可同步補在這裡做 CPU 對照）
        vel = Vector3Lerp(vel, targetVel, blend);

        // 2. 更新位置
        pos = Vector3Add(pos, Vector3Scale(vel, dt));

        // 3. Analytic Sphere SDF 碰撞與防穿牆
        Vector3 diff = Vector3Subtract(pos, sphereCenter);
        float dist = Vector3Length(diff) - sphereRadius;
        if (dist < margin) {
            Vector3 normal = Vector3Normalize(diff);
            pos = Vector3Add(sphereCenter, Vector3Scale(normal, sphereRadius + margin));

            float vDotN = Vector3DotProduct(vel, normal);
            if (vDotN < 0.0f) {
                vel = Vector3Subtract(vel, Vector3Scale(normal, vDotN));
            }
        }

        // 4. 邊界重生
        if (pos.x > 8.0f) {
            uint32_t seed = (uint32_t)i * 1973u + (uint32_t)(elapsedTime * 1000.0f) * 9277u;
            pos.x = -8.0f;
            pos.y = Lerp(-2.0f, 4.0f, CpuRand(seed));
            pos.z = Lerp(-3.0f, 3.0f, CpuRand(seed));
            vel = targetVel;
        }

        particles[i].position = { pos.x, pos.y, pos.z, 1.0f };
        particles[i].velocity = { vel.x, vel.y, vel.z, 0.0f };
    }
}