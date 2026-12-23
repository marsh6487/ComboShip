#pragma once

#include "fast/backends/MedallionResources.h"

namespace Fast {
// Fast3D owns units 0–5. Reserve 6 and 7 for the volume and background.
// Capture only the first water body pass, before any limbs are submitted.
struct MedallionGL {
    GLuint field = 0, scene = 0, target = 0, fallback = 0, source = 0;
    int width = 0, height = 0;
    bool captured = false, valid = false, bound = false;
    GLuint boundScene = 0;

    void BeginFrame() {
        captured = valid = bound = false;
        boundScene = 0;
    }

    void Release() {
        GLuint textures[] = { field, scene, fallback };
        glDeleteTextures(3, textures);
        if (target) glDeleteFramebuffers(1, &target);
        *this = {};
    }

    static void Configure(GLenum type, GLenum wrap) {
        glTexParameteri(type, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
        glTexParameteri(type, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
        glTexParameteri(type, GL_TEXTURE_WRAP_S, wrap);
        glTexParameteri(type, GL_TEXTURE_WRAP_T, wrap);
    }

    void Capture(GLuint framebuffer, int w, int h) {
        captured = true;
        source = framebuffer;
        if (!fallback) {
            glGenTextures(1, &fallback);
            glBindTexture(GL_TEXTURE_2D, fallback);
            Configure(GL_TEXTURE_2D, GL_CLAMP_TO_EDGE);
            const unsigned pixel = 0;
            glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA8, 1, 1, 0, GL_RGBA, GL_UNSIGNED_BYTE, &pixel);
        }
        if (w < 2 || h < 2) return;
        GLint read, draw;
        glGetIntegerv(GL_READ_FRAMEBUFFER_BINDING, &read);
        glGetIntegerv(GL_DRAW_FRAMEBUFFER_BINDING, &draw);
        const bool scissor = glIsEnabled(GL_SCISSOR_TEST);
        if (!target) glGenFramebuffers(1, &target);
        glBindFramebuffer(GL_DRAW_FRAMEBUFFER, target);
        if (!scene || width != w || height != h) {
            if (scene) glDeleteTextures(1, &scene);
            glGenTextures(1, &scene);
            glBindTexture(GL_TEXTURE_2D, scene);
            Configure(GL_TEXTURE_2D, GL_CLAMP_TO_EDGE);
            glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA8, w, h, 0, GL_RGBA, GL_UNSIGNED_BYTE, nullptr);
            glFramebufferTexture2D(GL_DRAW_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, scene, 0);
            width = w;
            height = h;
        }
        glBindFramebuffer(GL_READ_FRAMEBUFFER, source);
        if (target && scene && glCheckFramebufferStatus(GL_DRAW_FRAMEBUFFER) == GL_FRAMEBUFFER_COMPLETE &&
            glCheckFramebufferStatus(GL_READ_FRAMEBUFFER) == GL_FRAMEBUFFER_COMPLETE) {
            if (scissor) glDisable(GL_SCISSOR_TEST);
            // Equal extents allow the same operation to resolve an MSAA source.
            glBlitFramebuffer(0, 0, w, h, 0, 0, w, h, GL_COLOR_BUFFER_BIT, GL_NEAREST);
            if (scissor) glEnable(GL_SCISSOR_TEST);
            valid = true;
        }
        glBindFramebuffer(GL_READ_FRAMEBUFFER, read);
        glBindFramebuffer(GL_DRAW_FRAMEBUFFER, draw);
    }

    void Bind(bool water, GLuint framebuffer, int w, int h) {
        const GLuint desired = valid && framebuffer == source && w == width && h == height ? scene : fallback;
        if (bound && (!water || (captured && boundScene == desired))) return;
        GLint active;
        glGetIntegerv(GL_ACTIVE_TEXTURE, &active);
        if (!bound) {
            glActiveTexture(GL_TEXTURE6);
            if (!field) {
                constexpr int n = MedallionField::Size;
                glGenTextures(1, &field);
                glBindTexture(GL_TEXTURE_3D, field);
                Configure(GL_TEXTURE_3D, GL_REPEAT);
                glTexParameteri(GL_TEXTURE_3D, GL_TEXTURE_WRAP_R, GL_REPEAT);
                glTexImage3D(GL_TEXTURE_3D, 0, GL_RGBA8, n, n, n, 0, GL_RGBA, GL_UNSIGNED_BYTE,
                             MedallionField::Data().data());
            } else {
                glBindTexture(GL_TEXTURE_3D, field);
            }
            bound = true;
        }
        if (water) {
            glActiveTexture(GL_TEXTURE7);
            if (!captured) Capture(framebuffer, w, h);
            boundScene = valid && framebuffer == source && w == width && h == height ? scene : fallback;
            glBindTexture(GL_TEXTURE_2D, boundScene);
        }
        glActiveTexture(active);
    }
};
} // namespace Fast
