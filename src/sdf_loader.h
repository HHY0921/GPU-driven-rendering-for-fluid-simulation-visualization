#pragma once
// #include "raylib.h"
struct SdfVolume {
    unsigned int texId = 0;
    int res = 0;
    float bboxMin[3] = { 0.0f, 0.0f, 0.0f }; // raylib.h conflict with <windows.h>, they both define CloseWindow and ShowCursor
    float bboxMax[3] = { 0.0f, 0.0f, 0.0f };
    bool valid = false;
};

// 讀取 bake_sdf.py 產出的 .bin 並建立 OpenGL GL_TEXTURE_3D (RGBA16F, LINEAR, CLAMP_TO_EDGE)
SdfVolume LoadSdfVolume(const char* binPath);
void UnloadSdfVolume(SdfVolume& vol);
void BindSdfTexture(unsigned int texId);

unsigned int CreateVelocityGrid3D(int width, int height, int depth);
void BindVelocityGridImage(unsigned int texId, int unit);
void MemoryBarrierForVelocityGrid();
void UnloadTexture3D(unsigned int texId);