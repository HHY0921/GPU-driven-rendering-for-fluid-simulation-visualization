#include "raylib.h"
#include "rlgl.h" // 讓你能呼叫 Raylib 封裝的底層 OpenGL 與 Compute Shader
#include "raymath.h" // 計算 MVP 矩陣用
#include <iostream>
#include <vector>    // 存放初始粒子資料
#include <algorithm> // std::min 限制 dt 上限


// Since GLSL passes vectors as vec4, we don't use vec3
// instead we use vec4 and put last element in the vector as null/other function
struct Particle {
    Vector4 position; // x, y, z, w (mention aboved)
    Vector4 velocity; // vx, vy, vz, vw
    Vector4 color; // (r, g, b, a)
    // Color color;      //  Color used unsigned int so no
};

const int NUM_PARTICLES = 100000; // fps dropped to ~50 at 2 million particles and ~30 at 3 million
const float NOISE_SCALE = 1.0;
const float CURL_STRENGTH = 1.5;

int main() {
    // 建立 800x600 視窗
    InitWindow(800, 600, "GPU-Driven Fluid Simulation");
    SetTargetFPS(60);

    // 建立一個 3D 攝影機
    Camera3D camera = { 0 };
    camera.position = Vector3{ 10.0f, 10.0f, 10.0f };
    camera.target = Vector3{ 0.0f, 0.0f, 0.0f };      
    camera.up = Vector3{ 0.0f, 1.0f, 0.0f };        
    camera.fovy = 90.0f;                                
    camera.projection = CAMERA_PERSPECTIVE;             

    // 印出當前啟用的 OpenGL 版本 (專題除錯時非常重要)
    std::cout << "OpenGL Version: " << rlGetVersion() << std::endl;

    // ================= [初始化 Shader、SSBO 與空 VAO] =================
    // 1. 載入 Compute Shader（請確認路徑對應你的執行目錄）
    char* compCode = LoadFileText("../../src/shaders/particles.comp"); 
    unsigned int compShader = rlCompileShader(compCode, RL_COMPUTE_SHADER);
    unsigned int computeProgram = rlLoadComputeShaderProgram(compShader);
    UnloadFileText(compCode);

    // 2. 載入渲染用 Shader
    Shader renderShader = LoadShader("../../src/shaders/particles.vert", "../../src/shaders/particles.frag");

    // 3. 建立初始粒子資料並上傳至 SSBO
    std::vector<Particle> initParticles(NUM_PARTICLES);
    for (int i = 0; i < NUM_PARTICLES; i++) {
        initParticles[i].position = {
            (float)GetRandomValue(-800, 800) / 100.0f,
            (float)GetRandomValue(-200, 400) / 100.0f,
            (float)GetRandomValue(-300, 300) / 100.0f,
            1.0f
        };
        initParticles[i].velocity = { 3.0f, 0.0f, 0.0f, 0.0f };
        // 半透明淺藍色（搭配 Additive Blending，alpha 設低一點避免過曝）
        initParticles[i].color = { 0.1f, 0.5f, 1.0f, 0.25f };
    }
    unsigned int ssbo = rlLoadShaderBuffer(NUM_PARTICLES * sizeof(Particle), initParticles.data(), RL_DYNAMIC_COPY);

    // 4. 建立空的 VAO（OpenGL 4.3 Core Profile 繪製時強制需要綁定一個 VAO）
    unsigned int emptyVAO = rlLoadVertexArray();

    // 預先取得 Compute Shader 的 Uniform 位置
    int dtLoc = rlGetLocationUniform(computeProgram, "dt");
    int sphereCenterLoc = rlGetLocationUniform(computeProgram, "sphereCenter");
    int sphereRadiusLoc = rlGetLocationUniform(computeProgram, "sphereRadius");
    int timeLoc = rlGetLocationUniform(computeProgram, "time");

    int noiseLoc = rlGetLocationUniform(computeProgram, "noiseScale");
    int curlLoc = rlGetLocationUniform(computeProgram, "curlStrength");


    Vector3 spherePos = { 0.0f, 1.0f, 0.0f };
    float sphereRadius = 1.0f;
    // =========================================================================

    while (!WindowShouldClose()) {
        UpdateCamera(&camera, CAMERA_FREE); // 讓攝影機可以用滑鼠鍵盤漫遊

        // ================= [執行 Compute Shader] =================
        // 限制 dt 上限，防止 Lag 導致粒子穿牆
        float dt = std::min(GetFrameTime(), 0.033f);
        float elapsedTime = (float)GetTime();

        rlEnableShader(computeProgram);
        rlSetUniform(dtLoc, &dt, RL_SHADER_UNIFORM_FLOAT, 1);
        rlSetUniform(sphereCenterLoc, &spherePos, RL_SHADER_UNIFORM_VEC3, 1);
        rlSetUniform(sphereRadiusLoc, &sphereRadius, RL_SHADER_UNIFORM_FLOAT, 1);
        rlSetUniform(timeLoc, &elapsedTime, RL_SHADER_UNIFORM_FLOAT, 1);
        rlSetUniform(noiseLoc, &NOISE_SCALE, RL_SHADER_UNIFORM_FLOAT, 1);
        rlSetUniform(curlLoc, &CURL_STRENGTH, RL_SHADER_UNIFORM_FLOAT, 1);
        rlBindShaderBuffer(ssbo, 0);

        // 啟動 GPU 平行運算（向上取整確保涵蓋所有粒子）
        rlComputeShaderDispatch((NUM_PARTICLES + 255) / 256, 1, 1);
        rlDisableShader();
        // =================================================================

        BeginDrawing();
        ClearBackground(BLACK);

            BeginMode3D(camera);
                DrawGrid(10, 1.0f); // 畫一個網格當作地板
                DrawSphere(Vector3{0.0f, 1.0f, 0.0f}, 1.0f, RED); // 畫一顆紅色的球，這就是你們未來的「障礙物」

                // ================= [繪製 GPU 粒子] =================
                // 1. 強制清空 Raylib 佇列，避免狀態衝突
                rlDrawRenderBatchActive();

                // 2. 取得當前攝影機的 MVP 矩陣
                Matrix mvp = MatrixMultiply(rlGetMatrixModelview(), rlGetMatrixProjection());

                // 3. 開啟 Additive Blending 並關閉深度寫入（保留深度測試）
                BeginBlendMode(BLEND_ADDITIVE);
                rlDisableDepthMask();

                rlEnableShader(renderShader.id);
                rlSetUniformMatrix(renderShader.locs[SHADER_LOC_MATRIX_MVP], mvp);
                rlBindShaderBuffer(ssbo, 0);
                rlEnableVertexArray(emptyVAO);

                // 繪製所有粒子（每顆 3 個頂點）
                rlDrawVertexArray(0, NUM_PARTICLES * 3);

                // 4. 還原狀態，避免影響後面的 DrawFPS 與文字
                rlDisableVertexArray();
                rlDisableShader();
                rlEnableDepthMask();
                EndBlendMode();
                // ===========================================================


            EndMode3D();

            DrawFPS(10, 10);
            DrawText("Environment Setup Successful!", 10, 40, 20, LIGHTGRAY);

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


