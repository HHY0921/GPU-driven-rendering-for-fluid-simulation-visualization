#include "indirect_draw.h"
#include <windows.h>
#include <GL/gl.h>
#include <iostream>

#ifndef GL_DRAW_INDIRECT_BUFFER
#define GL_DRAW_INDIRECT_BUFFER 0x8F3F
#endif
#ifndef GL_COMMAND_BARRIER_BIT
#define GL_COMMAND_BARRIER_BIT 0x00000040
#endif
#ifndef GL_SHADER_STORAGE_BARRIER_BIT
#define GL_SHADER_STORAGE_BARRIER_BIT 0x00002000
#endif

typedef void (APIENTRY* PFNGLBINDBUFFERPROC)(GLenum target, GLuint buffer);
typedef void (APIENTRY* PFNGLDRAWARRAYSINDIRECTPROC)(GLenum mode, const void* indirect);
typedef void (APIENTRY* PFNGLMEMORYBARRIERPROC)(GLbitfield barriers);

static PFNGLBINDBUFFERPROC pGlBindBuffer = nullptr;
static PFNGLDRAWARRAYSINDIRECTPROC pGlDrawArraysIndirect = nullptr;
static PFNGLMEMORYBARRIERPROC pGlMemoryBarrier = nullptr;

static void LoadIndirectGLFunctions() {
    if (!pGlBindBuffer)
        pGlBindBuffer = (PFNGLBINDBUFFERPROC)wglGetProcAddress("glBindBuffer");
    if (!pGlDrawArraysIndirect)
        pGlDrawArraysIndirect = (PFNGLDRAWARRAYSINDIRECTPROC)wglGetProcAddress("glDrawArraysIndirect");
    if (!pGlMemoryBarrier)
        pGlMemoryBarrier = (PFNGLMEMORYBARRIERPROC)wglGetProcAddress("glMemoryBarrier");
}

void MemoryBarrierForIndirectDraw() {
    LoadIndirectGLFunctions();
    if (pGlMemoryBarrier) {
        pGlMemoryBarrier(GL_COMMAND_BARRIER_BIT | GL_SHADER_STORAGE_BARRIER_BIT);
    }
}

void DrawParticlesIndirect(unsigned int indirectBufferId) {
    LoadIndirectGLFunctions();
    if (!pGlBindBuffer || !pGlDrawArraysIndirect) return;

    pGlBindBuffer(GL_DRAW_INDIRECT_BUFFER, indirectBufferId);
    pGlDrawArraysIndirect(GL_TRIANGLES, nullptr);
    pGlBindBuffer(GL_DRAW_INDIRECT_BUFFER, 0);
}