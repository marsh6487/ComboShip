#pragma once
#include "fast/FieldWaterShader.h"

// Included after the platform GL headers. A private VAO, VBO and snapshot
// keep water independent of Fast3D's prepared shader and index caches.
namespace Fast::FieldWater {
struct GLPass {
    GLuint program = 0, fogProgram = 0, skyProgram = 0, vao = 0, buffer = 0, fbo = 0, images[6]{};
    std::shared_ptr<const IceLayers> loadedIce{}, loadedSky{};
    GLint params = -1, fogParams = -1, skyParams = -1, fogActors = -1, coverLocation = -2;
    int width = 0, height = 0;
    bool failed = false, fogFailed = false, skyFailed = false, fogAllocated = false;

    void Release() {
        if (program) glDeleteProgram(program);
        if (fogProgram) glDeleteProgram(fogProgram);
        if (skyProgram)
            glDeleteProgram(skyProgram);
        if (vao) glDeleteVertexArrays(1,&vao);
        if (buffer) glDeleteBuffers(1,&buffer);
        if (fbo) glDeleteFramebuffers(1,&fbo);
        if (images[0])
            glDeleteTextures(6, images);
        *this = {};
    }
    static GLuint Program(bool fog, GLint& uniforms, bool sky = false) {
        auto shader = [](GLenum stage, const char* text) {
            GLuint id = glCreateShader(stage);
            glShaderSource(id,1,&text,nullptr);
            glCompileShader(id);
            GLint ok = 0;
            glGetShaderiv(id,GL_COMPILE_STATUS,&ok);
            if (!ok) { glDeleteShader(id); return GLuint(0); }
            return id;
        };
        GLuint vs = shader(GL_VERTEX_SHADER, GLVertex),
               fs = shader(GL_FRAGMENT_SHADER, Source(false, false, fog, sky).c_str());
        if (!vs || !fs) {
            if (vs) glDeleteShader(vs);
            if (fs) glDeleteShader(fs);
            return 0;
        }
        GLuint prog=glCreateProgram();
        glAttachShader(prog,vs); glAttachShader(prog,fs);
        glBindAttribLocation(prog,0,"position"); glBindAttribLocation(prog,1,"world");
        glBindAttribLocation(prog,2,"materialClass");
        glLinkProgram(prog);
        glDeleteShader(vs); glDeleteShader(fs);
        GLint ok = 0;
        glGetProgramiv(prog,GL_LINK_STATUS,&ok);
        if (!ok) { glDeleteProgram(prog); return 0; }
        glUseProgram(prog);
        uniforms=glGetUniformLocation(prog,"params[0]");
        glUniform1i(glGetUniformLocation(prog,"sceneTex"),0);
        glUniform1i(glGetUniformLocation(prog,"depthTex"),1);
        glUniform1i(glGetUniformLocation(prog,"waveTex"),2);
        glUniform1i(glGetUniformLocation(prog, fog ? "fogTex" : "iceTex"), 3);
        if (uniforms<0) { glDeleteProgram(prog); return 0; }
        return prog;
    }
    bool Init() {
        program=Program(false,params);
        if (!program) return false;
        glGenVertexArrays(1,&vao); glGenBuffers(1,&buffer);
        glBindVertexArray(vao); glBindBuffer(GL_ARRAY_BUFFER,buffer);
        glEnableVertexAttribArray(0); glEnableVertexAttribArray(1); glEnableVertexAttribArray(2);
        glVertexAttribPointer(0,4,GL_FLOAT,GL_FALSE,sizeof(Vertex),nullptr);
        glVertexAttribPointer(1,3,GL_FLOAT,GL_FALSE,sizeof(Vertex),reinterpret_cast<void*>(offsetof(Vertex,world)));
        glVertexAttribPointer(2,1,GL_FLOAT,GL_FALSE,sizeof(Vertex),reinterpret_cast<void*>(offsetof(Vertex,material)));
        glGenFramebuffers(1, &fbo);
        glGenTextures(6, images);
        for (int i=0;i<4;++i) {
            glActiveTexture(GL_TEXTURE0+i); glBindTexture(GL_TEXTURE_2D,images[i]);
            glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_MIN_FILTER,i==2?GL_LINEAR_MIPMAP_LINEAR:i==1?GL_NEAREST:GL_LINEAR);
            glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_MAG_FILTER,i==1?GL_NEAREST:GL_LINEAR);
            glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_WRAP_S,i==2?GL_REPEAT:GL_CLAMP_TO_EDGE);
            glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_WRAP_T,i==2?GL_REPEAT:GL_CLAMP_TO_EDGE);
        }
        glActiveTexture(GL_TEXTURE0+2);
        glTexImage2D(GL_TEXTURE_2D,0,GL_RGBA8,Tile,Tile,0,GL_RGBA,GL_UNSIGNED_BYTE,Waves().data());
        glGenerateMipmap(GL_TEXTURE_2D);
        return params>=0 && vao && buffer && fbo && images[2];
    }
    struct State {
        GLint prog, array, vbo, active, tex[4], read, draw, func;
        GLboolean blend, depth, mask, scissor, decal, stencil, cull;
        GLint factors[4], equations[2];
        bool restoreBlend=false;
        State() {
            glGetIntegerv(GL_CURRENT_PROGRAM,&prog); glGetIntegerv(GL_VERTEX_ARRAY_BINDING,&array);
            glGetIntegerv(GL_ARRAY_BUFFER_BINDING,&vbo); glGetIntegerv(GL_ACTIVE_TEXTURE,&active);
            glGetIntegerv(GL_READ_FRAMEBUFFER_BINDING,&read); glGetIntegerv(GL_DRAW_FRAMEBUFFER_BINDING,&draw);
            glGetIntegerv(GL_DEPTH_FUNC,&func); glGetBooleanv(GL_DEPTH_WRITEMASK,&mask);
            depth=glIsEnabled(GL_DEPTH_TEST); blend=glIsEnabled(GL_BLEND); scissor=glIsEnabled(GL_SCISSOR_TEST);
            decal=glIsEnabled(GL_POLYGON_OFFSET_FILL); stencil=glIsEnabled(GL_STENCIL_TEST); cull=glIsEnabled(GL_CULL_FACE);
            for(int i=0;i<4;++i) {
                glActiveTexture(GL_TEXTURE0+i); glGetIntegerv(GL_TEXTURE_BINDING_2D,&tex[i]);
            }
        }
        static void Set(GLenum key, bool value) { if (value) glEnable(key); else glDisable(key); }
        void OverlayBlend() {
            glGetIntegerv(GL_BLEND_SRC_RGB,&factors[0]); glGetIntegerv(GL_BLEND_DST_RGB,&factors[1]);
            glGetIntegerv(GL_BLEND_SRC_ALPHA,&factors[2]); glGetIntegerv(GL_BLEND_DST_ALPHA,&factors[3]);
            glGetIntegerv(GL_BLEND_EQUATION_RGB,&equations[0]); glGetIntegerv(GL_BLEND_EQUATION_ALPHA,&equations[1]);
            glBlendEquationSeparate(GL_FUNC_ADD,GL_FUNC_ADD);
            glBlendFuncSeparate(GL_SRC_ALPHA,GL_ONE_MINUS_SRC_ALPHA,GL_ONE,GL_ONE_MINUS_SRC_ALPHA);
            restoreBlend=true;
        }
        ~State() {
            if (restoreBlend) {
                glBlendEquationSeparate(equations[0],equations[1]);
                glBlendFuncSeparate(factors[0],factors[1],factors[2],factors[3]);
            }
            glBindFramebuffer(GL_DRAW_FRAMEBUFFER,draw); glBindFramebuffer(GL_READ_FRAMEBUFFER,read);
            glUseProgram(prog); glBindVertexArray(array); glBindBuffer(GL_ARRAY_BUFFER,vbo);
            for(int i=0;i<4;++i) { glActiveTexture(GL_TEXTURE0+i); glBindTexture(GL_TEXTURE_2D,tex[i]); }
            glActiveTexture(active);
            Set(GL_BLEND,blend); Set(GL_DEPTH_TEST,depth); Set(GL_SCISSOR_TEST,scissor);
            Set(GL_POLYGON_OFFSET_FILL,decal); Set(GL_STENCIL_TEST,stencil); Set(GL_CULL_FACE,cull);
            glDepthFunc(func); glDepthMask(mask);
        }
    };
    bool Draw(const Batch& b, int w, int h, bool invertY) {
        if (failed || w<=0 || h<=0 || b.vertices.empty() || b.vertices.size()>MaxWetTriangles*3) return false;
        const bool fog=b.FogMode();
        const bool sky = b.vertices.front().material > 23.5f;
        if (sky && skyFailed)
            return false;
        if (b.params.fog[3]>2.5f && (!fog || fogFailed)) return false;
        State saved;
        if (!program && !Init()) { Release(); failed=true; return false; }
        if (fog && !fogProgram) {
            fogProgram=Program(true,fogParams);
            if (!fogProgram) { fogFailed=true; return false; }
            fogActors = glGetUniformLocation(fogProgram, "coverData[0]");
        }
        if (sky && !skyProgram) {
            skyProgram = Program(false, skyParams, true);
            if (!skyProgram) {
                skyFailed = true;
                return false;
            }
        }
        for(int i=0;i<4;++i) { glActiveTexture(GL_TEXTURE0+i); glBindTexture(GL_TEXTURE_2D,images[i]); }
        if (fog) {
            glActiveTexture(GL_TEXTURE0+3);
            if (!fogAllocated) {
                glTexImage2D(GL_TEXTURE_2D,0,GL_RGBA32F,FogTile,FogTile,0,GL_RGBA,GL_FLOAT,b.fogGrid.data());
                GLint allocated=0;
                glGetTexLevelParameteriv(GL_TEXTURE_2D,0,GL_TEXTURE_WIDTH,&allocated);
                if (allocated!=GLint(FogTile)) { fogFailed=true; return false; }
                fogAllocated=true;
            } else {
                glTexSubImage2D(GL_TEXTURE_2D,0,0,0,FogTile,FogTile,GL_RGBA,GL_FLOAT,b.fogGrid.data());
            }
        }
        if (!fog && b.iceLayers) {
            glActiveTexture(GL_TEXTURE0 + 3);
            auto& loaded = sky ? loadedSky : loadedIce;
            glBindTexture(GL_TEXTURE_2D, images[sky ? 5 : 4]);
            if (loaded != b.iceLayers) {
                const auto& ice = *b.iceLayers;
                glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR_MIPMAP_LINEAR);
                glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
                glTexImage2D(GL_TEXTURE_2D, 0, GL_RG8, ice.size, ice.size, 0, GL_RG, GL_UNSIGNED_BYTE, ice.rg.data());
                glGenerateMipmap(GL_TEXTURE_2D);
                GLint allocated = 0;
                glGetTexLevelParameteriv(GL_TEXTURE_2D, 0, GL_TEXTURE_WIDTH, &allocated);
                if (allocated != GLint(ice.size)) {
                    if (sky)
                        skyFailed = true;
                    return false;
                }
                loaded = b.iceLayers;
            }
        }
        if (sky && !b.iceLayers)
            return false;
        const auto lensCopies=LensSnapshotRects(b,w,h,false);
        const bool lens=lensCopies.count!=0;
        if (!b.lightMode || lens || sky) {
            glBindFramebuffer(GL_READ_FRAMEBUFFER,saved.draw);
            glBindFramebuffer(GL_DRAW_FRAMEBUFFER,fbo);
            if (width!=w || height!=h) {
                glActiveTexture(GL_TEXTURE0);
                glTexImage2D(GL_TEXTURE_2D,0,GL_RGB8,w,h,0,GL_RGB,GL_UNSIGNED_BYTE,nullptr);
                glFramebufferTexture2D(GL_DRAW_FRAMEBUFFER,GL_COLOR_ATTACHMENT0,GL_TEXTURE_2D,images[0],0);
                glActiveTexture(GL_TEXTURE0+1);
                glTexImage2D(GL_TEXTURE_2D,0,GL_DEPTH24_STENCIL8,w,h,0,GL_DEPTH_STENCIL,GL_UNSIGNED_INT_24_8,nullptr);
                glFramebufferTexture2D(GL_DRAW_FRAMEBUFFER,GL_DEPTH_STENCIL_ATTACHMENT,GL_TEXTURE_2D,images[1],0);
                if (glCheckFramebufferStatus(GL_DRAW_FRAMEBUFFER)!=GL_FRAMEBUFFER_COMPLETE) return false;
                width=w; height=h;
            }
            glDisable(GL_SCISSOR_TEST);
            if (sky) {
                // Preserve the native rendered sky, including Alt Assets and time/weather transitions.
                // Color only: the depth buffer must not be copied or changed.
                glBlitFramebuffer(0, 0, w, h, 0, 0, w, h, GL_COLOR_BUFFER_BIT, GL_NEAREST);
            } else if(lens) {
                for(unsigned i=0;i<lensCopies.count;++i) {
                    const auto& r=lensCopies.rects[i];
                    glBlitFramebuffer(r.x0,r.y0,r.x1,r.y1,r.x0,r.y0,r.x1,r.y1,GL_COLOR_BUFFER_BIT,GL_NEAREST);
                }
            } else {
                const auto box=LocalSnapshotBounds(b,w,h,false);
                glBlitFramebuffer(box.x0,box.y0,box.x1,box.y1,box.x0,box.y0,box.x1,box.y1,
                                  GL_COLOR_BUFFER_BIT|GL_DEPTH_BUFFER_BIT,GL_NEAREST);
            }
            glBindFramebuffer(GL_DRAW_FRAMEBUFFER,saved.draw);
            State::Set(GL_SCISSOR_TEST,saved.scissor);
        }
        State::Set(GL_BLEND,b.lightMode);
        if (b.lightMode && b.vertices.front().material>12.5f) saved.OverlayBlend();
        glDisable(GL_STENCIL_TEST); glDisable(GL_CULL_FACE); glDisable(GL_POLYGON_OFFSET_FILL);
        State::Set(GL_DEPTH_TEST,!fog); glDepthFunc(GL_LEQUAL); glDepthMask(GL_FALSE);
        glUseProgram(sky ? skyProgram : fog ? fogProgram : program);
        auto u=b.params;
        if (!fog && b.iceLayers)
            u.wetness[2] = 2.f;
        if (b.LensMode() && !lens) u.fog[3]=-1.f;
        // Inverted GL targets flip clip Y but keep the viewport origin.
        u.Target(float(w), float(h), false);
        if (invertY)
            u.viewport[3] *= -1;
        glUniform4fv(sky ? skyParams : fog ? fogParams : params, sky ? 13 : UniformCount, u.eyeTime);
        if (fog) {
            // Fog has a private layout for actor lights, mist height, wind and strike bearing.
            glUniform4fv(fogActors, b.shelter.origin[3] > 0.f ? 14 : 10, b.shelter.origin);
            glUniform4fv(glGetUniformLocation(fogProgram, "effectStrength[0]"), 4, b.shelter.effectStrength.data());
        } else if (!sky) {
            if (coverLocation == -2)
                coverLocation = glGetUniformLocation(program, "coverData[0]");
            glUniform4fv(coverLocation, b.shelter.origin[2] > 0.f ? 14 : 1, b.shelter.origin);
        }
        glBindVertexArray(vao);
        glBindBuffer(GL_ARRAY_BUFFER, buffer);
        glBufferData(GL_ARRAY_BUFFER, b.vertices.size() * sizeof(Vertex), b.vertices.data(), GL_STREAM_DRAW);
        if (fog) {
            GLint view[4], scissor[4];
            glGetIntegerv(GL_VIEWPORT, view);
            glGetIntegerv(GL_SCISSOR_BOX, scissor);
            const auto* v = b.params.viewport;
            glViewport(GLint(v[0]), GLint(v[1]), GLsizei(v[2]), GLsizei(v[3]));
            glEnable(GL_SCISSOR_TEST);
            glScissor(GLint(v[0]), GLint(v[1]), GLsizei(v[2]), GLsizei(v[3]));
            glDrawArrays(GL_TRIANGLES, 0, GLsizei(b.vertices.size()));
            glScissor(scissor[0], scissor[1], scissor[2], scissor[3]);
            glViewport(view[0], view[1], view[2], view[3]);
        } else if (b.receiverRanges.empty()) {
            glDrawArrays(GL_TRIANGLES, 0, GLsizei(b.vertices.size()));
        } else {
            // Match native scene capture in both backends; restore the
            // later caller's rectangle and enable state after replay.
            GLint prior[4];
            glGetIntegerv(GL_SCISSOR_BOX, prior);
            glEnable(GL_SCISSOR_TEST);
            for (const auto& range : b.receiverRanges) {
                const auto& r = range.scissor;
                glScissor(r.x, r.y, r.width, r.height);
                glDrawArrays(GL_TRIANGLES, GLint(range.first), GLsizei(range.count));
            }
            glScissor(prior[0], prior[1], prior[2], prior[3]);
        }
        return true;
    }
};
} // namespace Fast::FieldWater
