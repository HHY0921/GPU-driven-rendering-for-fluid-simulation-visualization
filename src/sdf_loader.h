#pragma once
// #include "raylib.h" // raylib.h conflict with <windows.h>, they both define CloseWindow and ShowCursor
struct SdfVolume {
    unsigned int texId = 0;
    int res = 0;
    float bboxMin[3] = { 0.0f, 0.0f, 0.0f }; 
    float bboxMax[3] = { 0.0f, 0.0f, 0.0f };
    bool valid = false;
};

// read .bin(sdf) from bake_sdf.py and create OpenGL GL_TEXTURE_3D (RGBA16F, LINEAR, CLAMP_TO_EDGE)
SdfVolume LoadSdfVolume(const char* binPath);
void UnloadSdfVolume(SdfVolume& vol);
void BindSdfTexture(unsigned int texId);

unsigned int CreateVelocityGrid3D(int width, int height, int depth);
void BindVelocityGridImage(unsigned int texId, int unit);
void MemoryBarrierForVelocityGrid();
void UnloadTexture3D(unsigned int texId);