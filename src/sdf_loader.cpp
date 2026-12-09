#include "sdf_loader.h"
#include <windows.h>
#include <GL/gl.h>
#include <fstream>
#include <vector>
#include <iostream>

// OpenGL 1.2+ / 3.0+ parameters
#ifndef GL_TEXTURE_3D
#define GL_TEXTURE_3D 0x806F
#endif
#ifndef GL_TEXTURE_WRAP_R
#define GL_TEXTURE_WRAP_R 0x8072
#endif
#ifndef GL_CLAMP_TO_EDGE
#define GL_CLAMP_TO_EDGE 0x812F
#endif
#ifndef GL_RGBA16F
#define GL_RGBA16F 0x881A
#endif

#ifndef GL_WRITE_ONLY
#define GL_WRITE_ONLY 0x88B9
#endif
#ifndef GL_SHADER_IMAGE_ACCESS_BARRIER_BIT
#define GL_SHADER_IMAGE_ACCESS_BARRIER_BIT 0x00000020
#endif
#ifndef GL_TEXTURE_FETCH_BARRIER_BIT
#define GL_TEXTURE_FETCH_BARRIER_BIT 0x00000008
#endif

typedef void (APIENTRY* PFNGLTEXIMAGE3DPROC)(
    GLenum target, GLint level, GLint internalformat,
    GLsizei width, GLsizei height, GLsizei depth,
    GLint border, GLenum format, GLenum type, const void* pixels
);

struct SdfHeader {
    int res;
    float bboxMin[3];
    float bboxMax[3];
};

SdfVolume LoadSdfVolume(const char* binPath) {
    SdfVolume vol = {};

    std::ifstream file(binPath, std::ios::binary);
    if (!file.is_open()) {
        std::cerr << "[SDF] UNABLE TO OPEN FILE: " << binPath << std::endl;
        return vol;
    }

    SdfHeader header = {};
    file.read(reinterpret_cast<char*>(&header), sizeof(SdfHeader));
    if (!file || header.res <= 0) {
        std::cerr << "[SDF] INCORRECT HEADER FORMAT: " << binPath << std::endl;
        return vol;
    }

    size_t voxelCount = (size_t)header.res * header.res * header.res;
    std::vector<float> data(voxelCount * 4);
    file.read(reinterpret_cast<char*>(data.data()), data.size() * sizeof(float));
    if (!file) {
        std::cerr << "[SDF] FILE DATA INCOMPLETE: " << binPath << std::endl;
        return vol;
    }

    auto glTexImage3D = (PFNGLTEXIMAGE3DPROC)wglGetProcAddress("glTexImage3D");
    if (!glTexImage3D) {
        std::cerr << "[SDF] UNABLE TO LOAD glTexImage3D FUNCTION POINTER" << std::endl;
        return vol;
    }

    GLuint texId = 0;
    glGenTextures(1, &texId);
    glBindTexture(GL_TEXTURE_3D, texId);

    // trilinear interpolation 
    glTexParameteri(GL_TEXTURE_3D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
    glTexParameteri(GL_TEXTURE_3D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
    glTexParameteri(GL_TEXTURE_3D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
    glTexParameteri(GL_TEXTURE_3D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
    glTexParameteri(GL_TEXTURE_3D, GL_TEXTURE_WRAP_R, GL_CLAMP_TO_EDGE);

    glPixelStorei(GL_UNPACK_ALIGNMENT, 1);
    glTexImage3D(
        GL_TEXTURE_3D, 0, GL_RGBA16F,
        header.res, header.res, header.res,
        0, GL_RGBA, GL_FLOAT, data.data()
    );
    glBindTexture(GL_TEXTURE_3D, 0);

    vol.texId = texId;
    vol.res = header.res;
    for (int i = 0; i < 3; i++) {
        vol.bboxMin[i] = header.bboxMin[i];
        vol.bboxMax[i] = header.bboxMax[i];
    }
    vol.valid = true;

    std::cout << "[SDF] 成功載入 3D Texture (" << header.res << "^3), ID=" << texId << std::endl;
    return vol;
}

void UnloadSdfVolume(SdfVolume& vol) {
    if (vol.valid && vol.texId != 0) {
        GLuint id = vol.texId;
        glDeleteTextures(1, &id);
    }
    vol = {};
}

void BindSdfTexture(unsigned int texId) {
    glBindTexture(GL_TEXTURE_3D, texId);
}


typedef void (APIENTRY* PFNGLBINDIMAGETEXTUREPROC)(
    GLuint unit, GLuint texture, GLint level, GLboolean layered,
    GLint layer, GLenum access, GLenum format
);
typedef void (APIENTRY* PFNGLMEMORYBARRIERPROC)(GLbitfield barriers);

unsigned int CreateVelocityGrid3D(int width, int height, int depth) {
    auto glTexImage3D = (PFNGLTEXIMAGE3DPROC)wglGetProcAddress("glTexImage3D");
    if (!glTexImage3D) return 0;

    GLuint texId = 0;
    glGenTextures(1, &texId);
    glBindTexture(GL_TEXTURE_3D, texId);
    glTexParameteri(GL_TEXTURE_3D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
    glTexParameteri(GL_TEXTURE_3D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
    glTexParameteri(GL_TEXTURE_3D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
    glTexParameteri(GL_TEXTURE_3D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
    glTexParameteri(GL_TEXTURE_3D, GL_TEXTURE_WRAP_R, GL_CLAMP_TO_EDGE);
    glTexImage3D(GL_TEXTURE_3D, 0, GL_RGBA16F, width, height, depth, 0, GL_RGBA, GL_FLOAT, nullptr);
    glBindTexture(GL_TEXTURE_3D, 0);
    return texId;
}

void BindVelocityGridImage(unsigned int texId, int unit) {
    static auto pGlBindImageTexture = (PFNGLBINDIMAGETEXTUREPROC)wglGetProcAddress("glBindImageTexture");
    if (pGlBindImageTexture) {
        // 3D Texture's layered parameter should be GL_TRUE
        pGlBindImageTexture(unit, texId, 0, GL_TRUE, 0, GL_WRITE_ONLY, GL_RGBA16F);
    }
}

void MemoryBarrierForVelocityGrid() {
    static auto pGlMemoryBarrier = (PFNGLMEMORYBARRIERPROC)wglGetProcAddress("glMemoryBarrier");
    if (pGlMemoryBarrier) {
        pGlMemoryBarrier(GL_SHADER_IMAGE_ACCESS_BARRIER_BIT | GL_TEXTURE_FETCH_BARRIER_BIT);
    }
}

void UnloadTexture3D(unsigned int texId) {
    if (texId != 0) {
        GLuint id = texId;
        glDeleteTextures(1, &id);
    }
}