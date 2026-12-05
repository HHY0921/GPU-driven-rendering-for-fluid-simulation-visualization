#include "raylib.h"
#include "rlgl.h" // 讓你能呼叫 Raylib 封裝的底層 OpenGL 與 Compute Shader
#include "raymath.h" // 計算 MVP 矩陣用

#include <iostream>
#include <vector>    // 存放初始粒子資料
#include <algorithm> // std::min 限制 dt 上限

#define RAYGUI_IMPLEMENTATION
#include "raygui.h"

#include "../src/particles.h"
#include "../src/cpu_sim.h"


const int MAX_PARTICLES = 1000000;

// const int NUM_PARTICLES = 100000; // fps dropped to ~50 at 2 million particles and ~30 at 3 million
// const float NOISE_SCALE = 1.0;
// const float CURL_STRENGTH = 1.5;

int main() {
    InitWindow(1280, 720, "GPU-Driven Fluid Simulation");
    SetTargetFPS(144); // set to 0 for unlimited

    // 建立一個 3D 攝影機
    Camera3D camera = { 0 };
    camera.position = Vector3{ 10.0f, 10.0f, 10.0f };
    camera.target = Vector3{ 0.0f, 0.0f, 0.0f };      
    camera.up = Vector3{ 0.0f, 1.0f, 0.0f };        
    camera.fovy = 90.0f;                                
    camera.projection = CAMERA_PERSPECTIVE;             

    std::cout << "OpenGL Version: " << rlGetVersion() << std::endl;

    // parameters for operation
    bool useGPU = true;
    float particleCountSlider = 100000.0f;
    float flowSpeed = 3.0f;
    float noiseScale = 1.0f;
    float curlStrength = 1.5f;

    Vector3 spherePos = { 0.0f, 1.0f, 0.0f };
    float sphereRadius = 1.0f;

    // ================= [初始化 Shader、SSBO 與空 VAO] =================
    char* compCode = LoadFileText("../../src/shaders/particles.comp"); 
    unsigned int compShader = rlCompileShader(compCode, RL_COMPUTE_SHADER);
    unsigned int computeProgram = rlLoadComputeShaderProgram(compShader);
    UnloadFileText(compCode);

    // 渲染用 Shader
    Shader renderShader = LoadShader("../../src/shaders/particles.vert", "../../src/shaders/particles.frag");

    // 建立初始粒子資料並上傳至 SSBO
    std::vector<Particle> cpuParticles;
    InitParticles(cpuParticles, MAX_PARTICLES, flowSpeed);
    
    unsigned int ssbo = rlLoadShaderBuffer(MAX_PARTICLES * sizeof(Particle), cpuParticles.data(), RL_DYNAMIC_COPY);
    unsigned int emptyVAO = rlLoadVertexArray(); // 建立空的 VAO（OpenGL 4.3 Core Profile 繪製時強制需要綁定一個 VAO）


    // 預先取得 Compute Shader 的 Uniform 位置
    int dtLoc = rlGetLocationUniform(computeProgram, "dt");
    int sphereCenterLoc = rlGetLocationUniform(computeProgram, "sphereCenter");
    int sphereRadiusLoc = rlGetLocationUniform(computeProgram, "sphereRadius");
    int timeLoc = rlGetLocationUniform(computeProgram, "time");

    int noiseLoc = rlGetLocationUniform(computeProgram, "noiseScale");
    int curlLoc = rlGetLocationUniform(computeProgram, "curlStrength");

    int flowSpeedLoc = rlGetLocationUniform(computeProgram, "flowSpeed");
    int activeParticlesLoc = rlGetLocationUniform(computeProgram, "activeParticles");

    int viewLoc = GetShaderLocation(renderShader, "matView");
    int projLoc = GetShaderLocation(renderShader, "matProj");
    
    // =========================================================================

    while (!WindowShouldClose()) {
        // 按住滑鼠右鍵時才轉動鏡頭，避免拖拉 UI 拉桿時畫面亂轉
        if (IsMouseButtonDown(MOUSE_BUTTON_RIGHT)) {
            UpdateCamera(&camera, CAMERA_FREE);
        }

        int activeParticles = (int)particleCountSlider;

        if (IsKeyPressed(KEY_TAB)) {
            useGPU = !useGPU;
            InitParticles(cpuParticles, MAX_PARTICLES, flowSpeed);
            rlUpdateShaderBuffer(ssbo, cpuParticles.data(), MAX_PARTICLES * sizeof(Particle), 0);
        }

        // ================= [執行 Compute Shader] =================
        // 限制 dt 上限，防止 Lag 導致粒子穿牆
        float dt = std::min(GetFrameTime(), 0.033f);
        float elapsedTime = (float)GetTime();


        if (useGPU) {
            rlEnableShader(computeProgram);
            rlSetUniform(dtLoc, &dt, RL_SHADER_UNIFORM_FLOAT, 1);
            rlSetUniform(sphereCenterLoc, &spherePos, RL_SHADER_UNIFORM_VEC3, 1);
            rlSetUniform(sphereRadiusLoc, &sphereRadius, RL_SHADER_UNIFORM_FLOAT, 1);
            rlSetUniform(timeLoc, &elapsedTime, RL_SHADER_UNIFORM_FLOAT, 1);
            rlSetUniform(noiseLoc, &noiseScale, RL_SHADER_UNIFORM_FLOAT, 1);
            rlSetUniform(curlLoc, &curlStrength, RL_SHADER_UNIFORM_FLOAT, 1);
            rlSetUniform(flowSpeedLoc, &flowSpeed, RL_SHADER_UNIFORM_FLOAT, 1);
            rlSetUniform(activeParticlesLoc, &activeParticles, RL_SHADER_UNIFORM_INT, 1);
            rlBindShaderBuffer(ssbo, 0);

            // activate GPU parallel（round up to ensure all particles included
            // total send amount = 6 floats + 1 int + 1 vec3 + 2 mat4 = 
            // 4 * 6 + 4 * 1 + 12 * 1 + 16 * 4 * 2 = 
            // 24 + 4 + 12 + 128 = 168 bytes per frame
            rlComputeShaderDispatch((activeParticles + 255) / 256, 1, 1);
            rlDisableShader();
        }else{
            // after CPU compute the coordinate -> send all of them to GPU
            // total send amount = 32 * activeParticles, roughly tens of MBs per frame
            UpdateParticlesCPU(cpuParticles, activeParticles, dt, elapsedTime, flowSpeed, spherePos, sphereRadius, noiseScale, curlStrength);
            rlUpdateShaderBuffer(ssbo, cpuParticles.data(), activeParticles * sizeof(Particle), 0);
        }

        BeginDrawing();
        ClearBackground(BLACK);

            BeginMode3D(camera);
                DrawGrid(10, 1.0f); // floor
                DrawSphere(spherePos, sphereRadius, RED); // object obstacle, currently red sphere

                // ================= [繪製 GPU 粒子] =================
                // 強制清空 Raylib 佇列，避免狀態衝突
                rlDrawRenderBatchActive();

                // 取得當前攝影機的 MVP 矩陣
                // Matrix mvp = MatrixMultiply(rlGetMatrixModelview(), rlGetMatrixProjection());
                Matrix view = rlGetMatrixModelview();
                Matrix proj = rlGetMatrixProjection();

                // 開啟 Additive Blending 並關閉深度寫入（保留深度測試）
                BeginBlendMode(BLEND_ADDITIVE);
                rlDisableDepthMask();

                rlEnableShader(renderShader.id);
                rlSetUniformMatrix(viewLoc, view);
                rlSetUniformMatrix(projLoc, proj);
                rlBindShaderBuffer(ssbo, 0);
                rlEnableVertexArray(emptyVAO);

                // 繪製所有粒子（每顆 3 個頂點）
                rlDrawVertexArray(0, activeParticles * 3);

                // 還原狀態，避免影響後面的 DrawFPS 與文字
                rlDisableVertexArray();
                rlDisableShader();
                rlEnableDepthMask();
                EndBlendMode();
                // ===========================================================
            EndMode3D();

            // ================= [UI 面板與數據顯示] =================
            DrawRectangle(10, 10, 310, 220, Fade(DARKGRAY, 0.75f));
            DrawRectangleLines(10, 10, 310, 220, GRAY);

            DrawFPS(20, 20);
            DrawText(TextFormat("Mode: %s (Press TAB)", useGPU ? "GPU Compute" : "CPU Baseline"), 20, 45, 18, useGPU ? GREEN : ORANGE);

            // 4 個控制拉桿
            GuiSliderBar({ 115, 100, 130, 20 }, "Particles", TextFormat("%d", activeParticles), &particleCountSlider, 1000.0f, (float)MAX_PARTICLES);
            GuiSliderBar({ 115, 130, 130, 20 }, "Speed", TextFormat("%.1f", flowSpeed), &flowSpeed, 0.0f, 15.0f);
            GuiSliderBar({ 115, 160, 130, 20 }, "NoiseScale", TextFormat("%.2f", noiseScale), &noiseScale, 0.1f, 5.0f);
            GuiSliderBar({ 115, 190, 130, 20 }, "CurlStr", TextFormat("%.2f", curlStrength), &curlStrength, 0.0f, 10.0f);
            // =======================================================

        EndDrawing();
    }

    // ================= [釋放 GPU 資源] =================
    rlUnloadShaderBuffer(ssbo);
    rlUnloadVertexArray(emptyVAO);
    rlUnloadShaderProgram(computeProgram);
    UnloadShader(renderShader);
    // ===========================================================

    CloseWindow();
    return 0;
}


