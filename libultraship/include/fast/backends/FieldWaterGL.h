#pragma once
#include "fast/FieldWaterShader.h"

// Included after the platform GL headers. A private VAO, VBO and snapshot
// keep water independent of Fast3D's prepared shader and index caches.
namespace Fast::FieldWater {
struct GLPass {
    GLuint program = 0, vao = 0, buffer = 0, fbo = 0, images[3]{};
    GLint params = -1;
    int width = 0, height = 0;
    bool failed = false;

    void Release() {
        if (program) glDeleteProgram(program);
        if (vao) glDeleteVertexArrays(1,&vao);
        if (buffer) glDeleteBuffers(1,&buffer);
        if (fbo) glDeleteFramebuffers(1,&fbo);
        if (images[0]) glDeleteTextures(3,images);
        *this = {};
    }
    bool Init() {
        auto shader = [](GLenum stage, const char* text) {
            GLuint id = glCreateShader(stage);
            glShaderSource(id,1,&text,nullptr);
            glCompileShader(id);
            GLint ok = 0;
            glGetShaderiv(id,GL_COMPILE_STATUS,&ok);
            if (!ok) { glDeleteShader(id); return GLuint(0); }
            return id;
        };
        GLuint vs = shader(GL_VERTEX_SHADER,GLVertex), fs = shader(GL_FRAGMENT_SHADER,Source(false).c_str());
        if (!vs || !fs) {
            if (vs) glDeleteShader(vs);
            if (fs) glDeleteShader(fs);
            return false;
        }
        program=glCreateProgram();
        glAttachShader(program,vs); glAttachShader(program,fs);
        glBindAttribLocation(program,0,"position"); glBindAttribLocation(program,1,"world");
        glBindAttribLocation(program,2,"materialClass");
        glLinkProgram(program);
        glDeleteShader(vs); glDeleteShader(fs);
        GLint ok = 0;
        glGetProgramiv(program,GL_LINK_STATUS,&ok);
        if (!ok) return false;
        glUseProgram(program);
        params=glGetUniformLocation(program,"params[0]");
        glUniform1i(glGetUniformLocation(program,"sceneTex"),0);
        glUniform1i(glGetUniformLocation(program,"depthTex"),1);
        glUniform1i(glGetUniformLocation(program,"waveTex"),2);
        glGenVertexArrays(1,&vao); glGenBuffers(1,&buffer);
        glBindVertexArray(vao); glBindBuffer(GL_ARRAY_BUFFER,buffer);
        glEnableVertexAttribArray(0); glEnableVertexAttribArray(1); glEnableVertexAttribArray(2);
        glVertexAttribPointer(0,4,GL_FLOAT,GL_FALSE,sizeof(Vertex),nullptr);
        glVertexAttribPointer(1,3,GL_FLOAT,GL_FALSE,sizeof(Vertex),reinterpret_cast<void*>(offsetof(Vertex,world)));
        glVertexAttribPointer(2,1,GL_FLOAT,GL_FALSE,sizeof(Vertex),reinterpret_cast<void*>(offsetof(Vertex,material)));
        glGenFramebuffers(1,&fbo); glGenTextures(3,images);
        for (int i=0;i<3;++i) {
            glActiveTexture(GL_TEXTURE0+i); glBindTexture(GL_TEXTURE_2D,images[i]);
            glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_MIN_FILTER,i==2?GL_LINEAR_MIPMAP_LINEAR:i?GL_NEAREST:GL_LINEAR);
            glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_MAG_FILTER,i==1?GL_NEAREST:GL_LINEAR);
            glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_WRAP_S,i==2?GL_REPEAT:GL_CLAMP_TO_EDGE);
            glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_WRAP_T,i==2?GL_REPEAT:GL_CLAMP_TO_EDGE);
        }
        glTexImage2D(GL_TEXTURE_2D,0,GL_RGBA8,Tile,Tile,0,GL_RGBA,GL_UNSIGNED_BYTE,Waves().data());
        glGenerateMipmap(GL_TEXTURE_2D);
        return params>=0 && vao && buffer && fbo && images[2];
    }
    struct State {
        GLint prog, array, vbo, active, tex[3], read, draw, func;
        GLboolean blend, depth, mask, scissor, decal, stencil, cull;
        State() {
            glGetIntegerv(GL_CURRENT_PROGRAM,&prog); glGetIntegerv(GL_VERTEX_ARRAY_BINDING,&array);
            glGetIntegerv(GL_ARRAY_BUFFER_BINDING,&vbo); glGetIntegerv(GL_ACTIVE_TEXTURE,&active);
            glGetIntegerv(GL_READ_FRAMEBUFFER_BINDING,&read); glGetIntegerv(GL_DRAW_FRAMEBUFFER_BINDING,&draw);
            glGetIntegerv(GL_DEPTH_FUNC,&func); glGetBooleanv(GL_DEPTH_WRITEMASK,&mask);
            depth=glIsEnabled(GL_DEPTH_TEST); blend=glIsEnabled(GL_BLEND); scissor=glIsEnabled(GL_SCISSOR_TEST);
            decal=glIsEnabled(GL_POLYGON_OFFSET_FILL); stencil=glIsEnabled(GL_STENCIL_TEST); cull=glIsEnabled(GL_CULL_FACE);
            for(int i=0;i<3;++i) {
                glActiveTexture(GL_TEXTURE0+i); glGetIntegerv(GL_TEXTURE_BINDING_2D,&tex[i]);
            }
        }
        static void Set(GLenum key, bool value) { if (value) glEnable(key); else glDisable(key); }
        ~State() {
            glBindFramebuffer(GL_DRAW_FRAMEBUFFER,draw); glBindFramebuffer(GL_READ_FRAMEBUFFER,read);
            glUseProgram(prog); glBindVertexArray(array); glBindBuffer(GL_ARRAY_BUFFER,vbo);
            for(int i=0;i<3;++i) { glActiveTexture(GL_TEXTURE0+i); glBindTexture(GL_TEXTURE_2D,tex[i]); }
            glActiveTexture(active);
            Set(GL_BLEND,blend); Set(GL_DEPTH_TEST,depth); Set(GL_SCISSOR_TEST,scissor);
            Set(GL_POLYGON_OFFSET_FILL,decal); Set(GL_STENCIL_TEST,stencil); Set(GL_CULL_FACE,cull);
            glDepthFunc(func); glDepthMask(mask);
        }
    };
    bool Draw(const Batch& b, int w, int h, bool invertY) {
        if (failed || w<=0 || h<=0 || b.vertices.empty() || b.vertices.size()>MaxWetTriangles*3) return false;
        State saved;
        if (!program && !Init()) { Release(); failed=true; return false; }
        for(int i=0;i<3;++i) { glActiveTexture(GL_TEXTURE0+i); glBindTexture(GL_TEXTURE_2D,images[i]); }
        if (!b.lightMode) {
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
            glBlitFramebuffer(0,0,w,h,0,0,w,h,GL_COLOR_BUFFER_BIT|GL_DEPTH_BUFFER_BIT,GL_NEAREST);
            glBindFramebuffer(GL_DRAW_FRAMEBUFFER,saved.draw);
            State::Set(GL_SCISSOR_TEST,saved.scissor);
        }
        State::Set(GL_BLEND,b.lightMode);
        glDisable(GL_STENCIL_TEST); glDisable(GL_CULL_FACE); glDisable(GL_POLYGON_OFFSET_FILL);
        glEnable(GL_DEPTH_TEST); glDepthFunc(GL_LEQUAL); glDepthMask(GL_FALSE);
        glUseProgram(program);
        auto u=b.params;
        // Inverted GL targets flip clip Y but keep the viewport origin.
        u.Target(float(w),float(h),false);
        if (invertY) u.viewport[3]*=-1;
        glUniform4fv(params,UniformCount,u.eyeTime);
        glBindVertexArray(vao); glBindBuffer(GL_ARRAY_BUFFER,buffer);
        glBufferData(GL_ARRAY_BUFFER,b.vertices.size()*sizeof(Vertex),b.vertices.data(),GL_STREAM_DRAW);
        glDrawArrays(GL_TRIANGLES,0,GLsizei(b.vertices.size()));
        return true;
    }
};
} // namespace Fast::FieldWater
