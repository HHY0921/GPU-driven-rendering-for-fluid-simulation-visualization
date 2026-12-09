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

#include "../src/sdf_loader.h"
#include "../src/indirect_draw.h"

#include <cmath>
#include <string>


const int MAX_PARTICLES = 2000000;

// const int NUM_PARTICLES = 100000; // fps dropped to ~50 at 2 million particles and ~30 at 3 million
// const float NOISE_SCALE = 1.0;
// const float CURL_STRENGTH = 1.5;

// 從 View-Projection 矩陣萃取 6 個朝內的正規化視錐平面 (Left, Right, Bottom, Top, Near, Far)
void ExtractFrustumPlanes(const Camera3D& camera, Vector4 planes[6]) {
    Matrix view = GetCameraMatrix(camera);
    double aspect = (double)GetScreenWidth() / (double)GetScreenHeight();
    Matrix proj = MatrixPerspective(camera.fovy * DEG2RAD, aspect, 0.01, 1000.0);
    Matrix vp = MatrixMultiply(view, proj);

    // Raylib Matrix 結構中，m0, m4, m8, m12 為第 0 列 (Row 0)，以此類推
    planes[0] = { vp.m3 + vp.m0, vp.m7 + vp.m4, vp.m11 + vp.m8,  vp.m15 + vp.m12 }; // Left
    planes[1] = { vp.m3 - vp.m0, vp.m7 - vp.m4, vp.m11 - vp.m8,  vp.m15 - vp.m12 }; // Right
    planes[2] = { vp.m3 + vp.m1, vp.m7 + vp.m5, vp.m11 + vp.m9,  vp.m15 + vp.m13 }; // Bottom
    planes[3] = { vp.m3 - vp.m1, vp.m7 - vp.m5, vp.m11 - vp.m9,  vp.m15 - vp.m13 }; // Top
    planes[4] = { vp.m3 + vp.m2, vp.m7 + vp.m6, vp.m11 + vp.m10, vp.m15 + vp.m14 }; // Near
    planes[5] = { vp.m3 - vp.m2, vp.m7 - vp.m6, vp.m11 - vp.m10, vp.m15 - vp.m14 }; // Far

    for (int i = 0; i < 6; i++) {
        float len = std::sqrt(planes[i].x * planes[i].x + planes[i].y * planes[i].y + planes[i].z * planes[i].z);
        if (len > 1e-6f) {
            planes[i].x /= len;
            planes[i].y /= len;
            planes[i].z /= len;
            planes[i].w /= len;
        }
    }
}

int main() {
    InitWindow(1280, 720, "GPU-Driven Fluid Simulation");
    SetTargetFPS(0); // set to 0 for unlimited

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

    float nozzleWidth = 8.0f;
    float nozzleCenterY = 3.0f;
    float nozzleCenterZ = 0.0f;

    Vector3 spherePos = { 0.0f, 1.0f, 0.0f };
    float sphereRadius = 1.0f;

    // 模型與 3D SDF 狀態
    bool useCustomModel = false;
    Model customModel = { 0 };
    SdfVolume customSdf = {};

    // UI 輸入框狀態
    char modelNameInput[64] = "bunny";
    bool textBoxEditMode = false;
    std::string modelStatusText = "Active: Sphere";

    bool requestImport = false;
    bool requestReset = false;

    // ================= [初始化 Shader、SSBO 與空 VAO] =================
    char* compCode = LoadFileText("../../src/shaders/particles.comp"); 
    unsigned int compShader = rlCompileShader(compCode, RL_COMPUTE_SHADER);
    unsigned int computeProgram = rlLoadComputeShaderProgram(compShader);
    UnloadFileText(compCode);

    // pass 1 compute shader 
    char* gridCompCode = LoadFileText("../../src/shaders/velocity_grid.comp");
    unsigned int gridCompShader = rlCompileShader(gridCompCode, RL_COMPUTE_SHADER);
    unsigned int gridProgram = rlLoadComputeShaderProgram(gridCompShader);
    UnloadFileText(gridCompCode);

    unsigned int velocityGridTex = CreateVelocityGrid3D(64, 32, 32);

    // 渲染用 Shader
    Shader renderShader = LoadShader("../../src/shaders/particles.vert", "../../src/shaders/particles.frag");

    // 建立初始粒子資料並上傳至 SSBO
    std::vector<Particle> cpuParticles;
    InitParticles(cpuParticles, MAX_PARTICLES, flowSpeed, nozzleWidth, nozzleCenterY, nozzleCenterZ);
    
    unsigned int ssbo = rlLoadShaderBuffer(MAX_PARTICLES * sizeof(Particle), cpuParticles.data(), RL_DYNAMIC_COPY);
    unsigned int emptyVAO = rlLoadVertexArray(); // 建立空的 VAO（OpenGL 4.3 Core Profile 繪製時強制需要綁定一個 VAO）

    unsigned int visibleIndicesSSBO = rlLoadShaderBuffer(MAX_PARTICLES * sizeof(uint32_t), nullptr, RL_DYNAMIC_COPY);
    DrawArraysIndirectCommand initCmd = { 3, 0, 0, 0 };
    unsigned int indirectCmdBuffer = rlLoadShaderBuffer(sizeof(DrawArraysIndirectCommand), &initCmd, RL_DYNAMIC_DRAW);

    // 新增 Uniform 位置
    

    // 預先取得 Compute Shader 的 Uniform 位置
    int frustumPlanesLoc = rlGetLocationUniform(computeProgram, "frustumPlanes");
    int useCullingLoc = GetShaderLocation(renderShader, "useCulling");

    int dtLoc = rlGetLocationUniform(computeProgram, "dt");
    int sphereCenterLoc = rlGetLocationUniform(computeProgram, "sphereCenter");
    int sphereRadiusLoc = rlGetLocationUniform(computeProgram, "sphereRadius");
    int timeLoc = rlGetLocationUniform(computeProgram, "time");

    int noiseLoc = rlGetLocationUniform(computeProgram, "noiseScale");
    int curlLoc = rlGetLocationUniform(computeProgram, "curlStrength");

    int nozzleWidthLoc = rlGetLocationUniform(computeProgram, "nozzleWidth");
    int nozzleYLoc = rlGetLocationUniform(computeProgram, "nozzleCenterY");
    int nozzleZLoc = rlGetLocationUniform(computeProgram, "nozzleCenterZ");

    int flowSpeedLoc = rlGetLocationUniform(computeProgram, "flowSpeed");
    int activeParticlesLoc = rlGetLocationUniform(computeProgram, "activeParticles");
    constexpr int sdfTextureSlot = 1; // Matches sdfTex's binding in particles.comp.
    int useCustomModelLoc = rlGetLocationUniform(computeProgram, "useCustomModel");
    int bboxMinLoc = rlGetLocationUniform(computeProgram, "bboxMin");
    int bboxMaxLoc = rlGetLocationUniform(computeProgram, "bboxMax");

    int viewLoc = GetShaderLocation(renderShader, "matView");
    int projLoc = GetShaderLocation(renderShader, "matProj");

    // pass 1 uniform location
    int gSphereCenterLoc   = rlGetLocationUniform(gridProgram, "sphereCenter");
    int gSphereRadiusLoc   = rlGetLocationUniform(gridProgram, "sphereRadius");
    int gFlowSpeedLoc      = rlGetLocationUniform(gridProgram, "flowSpeed");
    int gUseCustomModelLoc = rlGetLocationUniform(gridProgram, "useCustomModel");
    int gBboxMinLoc        = rlGetLocationUniform(gridProgram, "bboxMin");
    int gBboxMaxLoc        = rlGetLocationUniform(gridProgram, "bboxMax");
    int gNoiseLoc          = rlGetLocationUniform(gridProgram, "noiseScale");
    int gCurlLoc           = rlGetLocationUniform(gridProgram, "curlStrength");
    int gTimeLoc           = rlGetLocationUniform(gridProgram, "time");
    
    // =========================================================================

    

    while (!WindowShouldClose()) {

        if (requestImport) { // importing custom model (moved outside UI to prevent crash)
            requestImport = false;
            std::string name(modelNameInput);
            std::string objPath = "../../assets/models/" + name + ".glb";
            std::string binPath = "../../assets/sdfs/" + name + ".bin";

            if (FileExists(objPath.c_str()) && FileExists(binPath.c_str())) {
                if (useCustomModel) {
                    UnloadModel(customModel);
                    UnloadSdfVolume(customSdf);
                }

                std::cout << "[DEBUG] 1. Loading OBJ..." << std::endl;
                customModel = LoadModel(objPath.c_str());

                std::cout << "[DEBUG] 2. Loading SDF..." << std::endl;
                customSdf = LoadSdfVolume(binPath.c_str());

                std::cout << "[DEBUG] 3. Done!" << std::endl;
                if (customSdf.valid) {
                    useCustomModel = true;
                    modelStatusText = "Loaded: " + name;
                } else {
                    UnloadModel(customModel);
                    useCustomModel = false;
                    modelStatusText = "Error: SDF load failed";
                }
            } else {
                modelStatusText = "Not found: " + name;
            }
        }

        if (requestReset) {
            requestReset = false;
            if (useCustomModel) {
                UnloadModel(customModel);
                UnloadSdfVolume(customSdf);
                useCustomModel = false;
            }
            modelStatusText = "Active: Sphere";
        }


        // 按住滑鼠右鍵時才轉動鏡頭，避免拖拉 UI 拉桿時畫面亂轉
        if (IsMouseButtonDown(MOUSE_BUTTON_RIGHT)) {
            UpdateCamera(&camera, CAMERA_FREE);
        }

        int activeParticles = (int)particleCountSlider;

        if (!textBoxEditMode && IsKeyPressed(KEY_TAB)) {
            useGPU = !useGPU;
            InitParticles(cpuParticles, MAX_PARTICLES, flowSpeed, nozzleWidth, nozzleCenterY, nozzleCenterZ);
            rlUpdateShaderBuffer(ssbo, cpuParticles.data(), MAX_PARTICLES * sizeof(Particle), 0);
        }

        // ================= [執行 Compute Shader] =================
        // 限制 dt 上限，防止 Lag 導致粒子穿牆
        float dt = std::min(GetFrameTime(), 0.033f);
        float elapsedTime = (float)GetTime();


        if (useGPU) {// activate GPU parallel（round up to ensure all particles included
            // total send amount = 6 floats + 1 int + 1 vec3 + 2 mat4 = 
            // 4 * 6 + 4 * 1 + 12 * 1 + 16 * 4 * 2 = 
            // 24 + 4 + 12 + 128 = 168 bytes per frame (NEED RECALCULATION)
            int modelMode = (useCustomModel && customSdf.valid) ? 1 : 0;
            rlEnableShader(gridProgram);
            rlSetUniform(gSphereCenterLoc, &spherePos, RL_SHADER_UNIFORM_VEC3, 1);
            rlSetUniform(gSphereRadiusLoc, &sphereRadius, RL_SHADER_UNIFORM_FLOAT, 1);
            rlSetUniform(gFlowSpeedLoc, &flowSpeed, RL_SHADER_UNIFORM_FLOAT, 1);
            rlSetUniform(gUseCustomModelLoc, &modelMode, RL_SHADER_UNIFORM_INT, 1);
            rlSetUniform(gNoiseLoc, &noiseScale, RL_SHADER_UNIFORM_FLOAT, 1);
            rlSetUniform(gCurlLoc, &curlStrength, RL_SHADER_UNIFORM_FLOAT, 1);
            rlSetUniform(gTimeLoc, &elapsedTime, RL_SHADER_UNIFORM_FLOAT, 1);

            BindVelocityGridImage(velocityGridTex, 0);

            if (modelMode != 0) {
                rlSetUniform(gBboxMinLoc, customSdf.bboxMin, RL_SHADER_UNIFORM_VEC3, 1);
                rlSetUniform(gBboxMaxLoc, customSdf.bboxMax, RL_SHADER_UNIFORM_VEC3, 1);
                rlActiveTextureSlot(sdfTextureSlot);
                BindSdfTexture(customSdf.texId);
            }

            rlComputeShaderDispatch(8, 8, 8);
            MemoryBarrierForVelocityGrid(); // 等待 3D 速度場寫入完成
            rlDisableShader();

            // ================= [Pass 2: 粒子查表更新 + Frustum Culling] =================

            // 每幀開始前將 instanceCount 歸零
            DrawArraysIndirectCommand resetCmd = { 3, 0, 0, 0 };
            rlUpdateShaderBuffer(indirectCmdBuffer, &resetCmd, sizeof(DrawArraysIndirectCommand), 0);

            // 計算攝影機 6 個視錐平面
            Vector4 frustumPlanes[6];
            ExtractFrustumPlanes(camera, frustumPlanes);

            rlEnableShader(computeProgram);
            rlSetUniform(dtLoc, &dt, RL_SHADER_UNIFORM_FLOAT, 1);
            rlSetUniform(sphereCenterLoc, &spherePos, RL_SHADER_UNIFORM_VEC3, 1);
            rlSetUniform(sphereRadiusLoc, &sphereRadius, RL_SHADER_UNIFORM_FLOAT, 1);
            rlSetUniform(timeLoc, &elapsedTime, RL_SHADER_UNIFORM_FLOAT, 1);

            rlSetUniform(nozzleWidthLoc, &nozzleWidth, RL_SHADER_UNIFORM_FLOAT, 1);
            rlSetUniform(nozzleYLoc, &nozzleCenterY, RL_SHADER_UNIFORM_FLOAT, 1);
            rlSetUniform(nozzleZLoc, &nozzleCenterZ, RL_SHADER_UNIFORM_FLOAT, 1);

            rlSetUniform(flowSpeedLoc, &flowSpeed, RL_SHADER_UNIFORM_FLOAT, 1);
            rlSetUniform(activeParticlesLoc, &activeParticles, RL_SHADER_UNIFORM_INT, 1);
            rlSetUniform(frustumPlanesLoc, frustumPlanes, RL_SHADER_UNIFORM_VEC4, 6);
            rlSetUniform(useCustomModelLoc, &modelMode, RL_SHADER_UNIFORM_INT, 1);

            rlBindShaderBuffer(ssbo, 0);
            rlBindShaderBuffer(visibleIndicesSSBO, 1);
            rlBindShaderBuffer(indirectCmdBuffer, 2);

            if (modelMode != 0) {
                rlSetUniform(bboxMinLoc, customSdf.bboxMin, RL_SHADER_UNIFORM_VEC3, 1);
                rlSetUniform(bboxMaxLoc, customSdf.bboxMax, RL_SHADER_UNIFORM_VEC3, 1);
                rlActiveTextureSlot(sdfTextureSlot);
                BindSdfTexture(customSdf.texId);
            }

            // 綁定 Pass 1 算好的 3D 速度場到 binding = 2
            rlActiveTextureSlot(2);
            BindSdfTexture(velocityGridTex);

            rlComputeShaderDispatch((activeParticles + 255) / 256, 1, 1);
            MemoryBarrierForIndirectDraw(); // 等待 GPU 寫入完成

            BindSdfTexture(0);
            if (modelMode != 0) {
                rlActiveTextureSlot(sdfTextureSlot);
                BindSdfTexture(0);
            }
            rlActiveTextureSlot(0);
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

                if (useCustomModel) {
                    // 畫出載入的模型（加一層淡線框方便觀察輪廓）
                    DrawModel(customModel, Vector3{ 0.0f, 0.0f, 0.0f }, 1.0f, LIGHTGRAY);
                    DrawModelWires(customModel, Vector3{ 0.0f, 0.0f, 0.0f }, 1.0f, DARKGRAY);
                } else {
                    DrawSphere(spherePos, sphereRadius, RED); // object obstacle, currently red sphere
                }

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
                int cullingFlag = useGPU ? 1 : 0;
                rlSetUniform(useCullingLoc, &cullingFlag, RL_SHADER_UNIFORM_INT, 1);

                rlBindShaderBuffer(ssbo, 0);
                rlBindShaderBuffer(visibleIndicesSSBO, 1);
                rlEnableVertexArray(emptyVAO);

                if (useGPU) {
                    DrawParticlesIndirect(indirectCmdBuffer);
                } else {
                    rlDrawVertexArray(0, activeParticles * 3);
                }

                // 繪製所有粒子（每顆 3 個頂點）
                // rlDrawVertexArray(0, activeParticles * 3);

                // 還原狀態，避免影響後面的 DrawFPS 與文字
                rlDisableVertexArray();
                rlDisableShader();
                rlEnableDepthMask();
                EndBlendMode();
                // ===========================================================
            EndMode3D();

            // ================= [UI 面板與數據顯示] =================
            DrawRectangle(10, 10, 310, 400, Fade(DARKGRAY, 0.75f));
            DrawRectangleLines(10, 10, 310, 400, GRAY);

            DrawFPS(20, 20);
            DrawText(TextFormat("Mode: %s (Press TAB)", useGPU ? "GPU Compute" : "CPU Baseline"), 20, 45, 18, useGPU ? GREEN : ORANGE);

            // 4 control slider
            GuiSliderBar({ 115, 100, 130, 20 }, "Particles", TextFormat("%d", activeParticles), &particleCountSlider, 1000.0f, (float)MAX_PARTICLES);
            GuiSliderBar({ 115, 130, 130, 20 }, "Speed", TextFormat("%.1f", flowSpeed), &flowSpeed, 0.0f, 15.0f);
            GuiSliderBar({ 115, 160, 130, 20 }, "NoiseScale", TextFormat("%.2f", noiseScale), &noiseScale, 0.1f, 5.0f);
            GuiSliderBar({ 115, 190, 130, 20 }, "CurlStr", TextFormat("%.2f", curlStrength), &curlStrength, 0.0f, 10.0f);

            GuiSliderBar({ 115, 330, 130, 10 }, "Tunnel Nozzle Width", TextFormat("%.2f", nozzleWidth), &nozzleWidth, 0.0f, 16.0f);
            GuiSliderBar({ 115, 350, 130, 10 }, "Nozzle Y", TextFormat("%.2f", nozzleCenterY), &nozzleCenterY, -1.0f, 7.0f);
            GuiSliderBar({ 115, 370, 130, 10 }, "Nozzle Z", TextFormat("%.2f", nozzleCenterZ), &nozzleCenterZ, -4.0f, 4.0f);

            // Import model
            DrawText("Model Name:", 20, 225, 14, LIGHTGRAY);
            if (GuiTextBox({ 115, 220, 185, 25 }, modelNameInput, 64, textBoxEditMode)) {
                textBoxEditMode = !textBoxEditMode;
            }

            // 按鈕 1：匯入指定名稱的 .glb 與 .bin
            if (GuiButton({ 20, 255, 135, 30 }, "Import Model")) {
                textBoxEditMode = false;
                requestImport = true;
            }

            // 按鈕 2：切回原本的球體
            if (GuiButton({ 165, 255, 135, 30 }, "Reset Sphere")) {
                textBoxEditMode = false;
                requestReset = true;
            }

            DrawText(modelStatusText.c_str(), 20, 298, 16, YELLOW);

            // =======================================================

        EndDrawing();
    }

    // ================= [釋放 GPU 資源] =================
    rlUnloadShaderBuffer(ssbo);
    rlUnloadShaderBuffer(visibleIndicesSSBO);
    rlUnloadShaderBuffer(indirectCmdBuffer);
    rlUnloadVertexArray(emptyVAO);
    rlUnloadShaderProgram(computeProgram);
    rlUnloadShaderProgram(gridProgram);
    UnloadTexture3D(velocityGridTex);
    UnloadShader(renderShader);
    // ===========================================================

    if (useCustomModel) {
        UnloadModel(customModel);
        UnloadSdfVolume(customSdf);
    }

    CloseWindow();
    return 0;
}


