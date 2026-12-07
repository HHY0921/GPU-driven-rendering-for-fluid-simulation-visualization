#pragma once
#include <cstdint>

struct DrawArraysIndirectCommand {
    uint32_t count;         // 每個實例的頂點數（固定為 3）
    uint32_t instanceCount; // 可見粒子數（每幀歸零，由 Compute Shader 累加）
    uint32_t first;         // 0
    uint32_t baseInstance;  // 0
};

// 確保 Compute Shader 寫入 SSBO 與 Indirect Command 完成後才進行繪製
void MemoryBarrierForIndirectDraw();

// 綁定 Indirect Command Buffer 並呼叫 glDrawArraysIndirect(GL_TRIANGLES, 0)
void DrawParticlesIndirect(unsigned int indirectBufferId);