#include "sdf_loader.h"
#include <windows.h>
#include <GL/gl.h>
#include <fstream>
#include <vector>
#include <iostream>

// OpenGL 1.2+ / 3.0+ 常數定義（標準 Windows gl.h 僅含 1.1）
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
        std::cerr << "[SDF] 無法開啟檔案: " << binPath << std::endl;
        return vol;
    }

    SdfHeader header = {};
    file.read(reinterpret_cast<char*>(&header), sizeof(SdfHeader));
    if (!file || header.res <= 0) {
        std::cerr << "[SDF] 檔頭格式錯誤: " << binPath << std::endl;
        return vol;
    }

    size_t voxelCount = (size_t)header.res * header.res * header.res;
    std::vector<float> data(voxelCount * 4);
    file.read(reinterpret_cast<char*>(data.data()), data.size() * sizeof(float));
    if (!file) {
        std::cerr << "[SDF] 檔案資料不完整: " << binPath << std::endl;
        return vol;
    }

    auto glTexImage3D = (PFNGLTEXIMAGE3DPROC)wglGetProcAddress("glTexImage3D");
    if (!glTexImage3D) {
        std::cerr << "[SDF] 無法載入 glTexImage3D 函式指標" << std::endl;
        return vol;
    }

    GLuint texId = 0;
    glGenTextures(1, &texId);
    glBindTexture(GL_TEXTURE_3D, texId);

    // 三線性內插 + 邊界夾緊（避免邊緣取樣出錯）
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
