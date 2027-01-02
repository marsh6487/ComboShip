// Headless fixture for the actual private GL water/fog pass. The Python EGL
// harness owns the context. These are desktop GL ABI declarations only, so
// minimal Mesa runners without GL development headers can run it too.
#include <array>
#include <cassert>
#include <cmath>
#include <cstddef>
#include <cstdio>
#include <vector>
using GLenum=unsigned; using GLuint=unsigned; using GLbitfield=unsigned;
using GLint=int; using GLsizei=int; using GLboolean=unsigned char;
using GLsizeiptr=std::ptrdiff_t;
enum : GLenum {
  GL_FALSE = 0,
  GL_TRUE = 1,
  GL_NO_ERROR = 0,
  GL_TRIANGLES = 4,
  GL_VERTEX_SHADER = 0x8B31,
  GL_FRAGMENT_SHADER = 0x8B30,
  GL_COMPILE_STATUS = 0x8B81,
  GL_LINK_STATUS = 0x8B82,
  GL_CURRENT_PROGRAM = 0x8B8D,
  GL_VERTEX_ARRAY_BINDING = 0x85B5,
  GL_ARRAY_BUFFER = 0x8892,
  GL_ARRAY_BUFFER_BINDING = 0x8894,
  GL_STREAM_DRAW = 0x88E0,
  GL_FLOAT = 0x1406,
  GL_UNSIGNED_BYTE = 0x1401,
  GL_UNSIGNED_INT_24_8 = 0x84FA,
  GL_TEXTURE0 = 0x84C0,
  GL_ACTIVE_TEXTURE = 0x84E0,
  GL_TEXTURE_2D = 0x0DE1,
  GL_TEXTURE_BINDING_2D = 0x8069,
  GL_TEXTURE_MIN_FILTER = 0x2801,
  GL_TEXTURE_MAG_FILTER = 0x2800,
  GL_TEXTURE_WRAP_S = 0x2802,
  GL_TEXTURE_WRAP_T = 0x2803,
  GL_TEXTURE_WIDTH = 0x1000,
  GL_NEAREST = 0x2600,
  GL_LINEAR = 0x2601,
  GL_LINEAR_MIPMAP_LINEAR = 0x2703,
  GL_CLAMP_TO_EDGE = 0x812F,
  GL_REPEAT = 0x2901,
  GL_RG = 0x8227,
  GL_RG8 = 0x822B,
  GL_RGBA = 0x1908,
  GL_RGB = 0x1907,
  GL_RGBA8 = 0x8058,
  GL_RGB8 = 0x8051,
  GL_RGBA32F = 0x8814,
  GL_DEPTH24_STENCIL8 = 0x88F0,
  GL_DEPTH_STENCIL = 0x84F9,
  GL_DEPTH_COMPONENT = 0x1902,
  GL_READ_FRAMEBUFFER = 0x8CA8,
  GL_DRAW_FRAMEBUFFER = 0x8CA9,
  GL_READ_FRAMEBUFFER_BINDING = 0x8CAA,
  GL_DRAW_FRAMEBUFFER_BINDING = 0x8CA6,
  GL_FRAMEBUFFER_COMPLETE = 0x8CD5,
  GL_COLOR_ATTACHMENT0 = 0x8CE0,
  GL_DEPTH_STENCIL_ATTACHMENT = 0x821A,
  GL_COLOR_BUFFER_BIT = 0x4000,
  GL_DEPTH_BUFFER_BIT = 0x100,
  GL_STENCIL_BUFFER_BIT = 0x400,
  GL_DEPTH_TEST = 0x0B71,
  GL_BLEND = 0x0BE2,
  GL_SCISSOR_TEST = 0x0C11,
  GL_BLEND_SRC_RGB = 0x80C9,
  GL_BLEND_DST_RGB = 0x80C8,
  GL_BLEND_SRC_ALPHA = 0x80CB,
  GL_BLEND_DST_ALPHA = 0x80CA,
  GL_BLEND_EQUATION_RGB = 0x8009,
  GL_BLEND_EQUATION_ALPHA = 0x883D,
  GL_FUNC_ADD = 0x8006,
  GL_SRC_ALPHA = 0x0302,
  GL_ONE_MINUS_SRC_ALPHA = 0x0303,
  GL_ONE = 1,
  GL_POLYGON_OFFSET_FILL = 0x8037,
  GL_STENCIL_TEST = 0x0B90,
  GL_CULL_FACE = 0x0B44,
  GL_DEPTH_FUNC = 0x0B74,
  GL_DEPTH_WRITEMASK = 0x0B72,
  GL_LEQUAL = 0x0203,
  GL_GREATER = 0x0204,
  GL_VIEWPORT = 0x0BA2,
  GL_SCISSOR_BOX = 0x0C10,
};
extern "C" {
void glBlendEquationSeparate(GLenum,GLenum);
void glBlendFuncSeparate(GLenum,GLenum,GLenum,GLenum);
GLuint glCreateShader(GLenum); GLuint glCreateProgram();
void glShaderSource(GLuint,GLsizei,const char* const*,const GLint*);
void glCompileShader(GLuint); void glGetShaderiv(GLuint,GLenum,GLint*);
void glAttachShader(GLuint,GLuint); void glBindAttribLocation(GLuint,GLuint,const char*);
void glLinkProgram(GLuint); void glGetProgramiv(GLuint,GLenum,GLint*);
void glDeleteShader(GLuint); void glDeleteProgram(GLuint); void glUseProgram(GLuint);
GLint glGetUniformLocation(GLuint,const char*); void glUniform1i(GLint,GLint);
void glUniform4fv(GLint,GLsizei,const float*); void glVertexAttribPointer(GLuint,GLint,GLenum,GLboolean,GLsizei,const void*);
void glEnableVertexAttribArray(GLuint); void glGenVertexArrays(GLsizei,GLuint*);
void glGenBuffers(GLsizei,GLuint*); void glGenFramebuffers(GLsizei,GLuint*); void glGenTextures(GLsizei,GLuint*);
void glDeleteVertexArrays(GLsizei,const GLuint*); void glDeleteBuffers(GLsizei,const GLuint*);
void glDeleteFramebuffers(GLsizei,const GLuint*); void glDeleteTextures(GLsizei,const GLuint*);
void glBindVertexArray(GLuint); void glBindBuffer(GLenum,GLuint); void glBindFramebuffer(GLenum,GLuint);
void glActiveTexture(GLenum); void glBindTexture(GLenum,GLuint); void glTexParameteri(GLenum,GLenum,GLint);
void glTexImage2D(GLenum,GLint,GLint,GLsizei,GLsizei,GLint,GLenum,GLenum,const void*);
void glTexSubImage2D(GLenum,GLint,GLint,GLint,GLsizei,GLsizei,GLenum,GLenum,const void*);
void glGetTexLevelParameteriv(GLenum,GLint,GLenum,GLint*); void glGenerateMipmap(GLenum);
void glFramebufferTexture2D(GLenum,GLenum,GLenum,GLuint,GLint); GLenum glCheckFramebufferStatus(GLenum);
void glBlitFramebuffer(GLint,GLint,GLint,GLint,GLint,GLint,GLint,GLint,GLbitfield,GLenum);
void glBufferData(GLenum,GLsizeiptr,const void*,GLenum); void glDrawArrays(GLenum,GLint,GLsizei);
void glGetIntegerv(GLenum,GLint*); void glGetBooleanv(GLenum,GLboolean*); GLboolean glIsEnabled(GLenum);
void glEnable(GLenum); void glDisable(GLenum); void glDepthFunc(GLenum); void glDepthMask(GLboolean);
void glViewport(GLint,GLint,GLsizei,GLsizei); void glScissor(GLint,GLint,GLsizei,GLsizei);
void glClearColor(float,float,float,float); void glClearDepth(double); void glClear(GLbitfield);
void glReadPixels(GLint,GLint,GLsizei,GLsizei,GLenum,GLenum,void*); GLenum glGetError();
}
#include "fast/FieldCascade.h"
#include "fast/FieldSky.h"
#include "fast/FieldRainRunoff.h"
#include "fast/backends/FieldWaterGL.h"

extern "C" void field_fog_gl_backend_test() {
    using namespace Fast::FieldWater;
    constexpr int W=64, H=48;
    GLuint fb[2], surfaces[2], textures[4], vao, vbo;
    glGenFramebuffers(2,fb); glGenTextures(2,surfaces); glGenTextures(4,textures);
    glGenVertexArrays(1,&vao); glGenBuffers(1,&vbo);
    glBindFramebuffer(GL_DRAW_FRAMEBUFFER,fb[0]);
    glBindTexture(GL_TEXTURE_2D,surfaces[0]);
    glTexImage2D(GL_TEXTURE_2D,0,GL_RGB8,W,H,0,GL_RGB,GL_UNSIGNED_BYTE,nullptr);
    glFramebufferTexture2D(GL_DRAW_FRAMEBUFFER,GL_COLOR_ATTACHMENT0,GL_TEXTURE_2D,surfaces[0],0);
    glBindTexture(GL_TEXTURE_2D,surfaces[1]);
    glTexImage2D(GL_TEXTURE_2D,0,GL_DEPTH24_STENCIL8,W,H,0,GL_DEPTH_STENCIL,GL_UNSIGNED_INT_24_8,nullptr);
    glFramebufferTexture2D(GL_DRAW_FRAMEBUFFER,GL_DEPTH_STENCIL_ATTACHMENT,GL_TEXTURE_2D,surfaces[1],0);
    assert(glCheckFramebufferStatus(GL_DRAW_FRAMEBUFFER)==GL_FRAMEBUFFER_COMPLETE);
    glViewport(0,0,W,H); glDisable(GL_SCISSOR_TEST); glDepthMask(GL_TRUE);
    glClearColor(.14f,.26f,.14f,1.f); glClearDepth(.991);
    glClear(GL_COLOR_BUFFER_BIT|GL_DEPTH_BUFFER_BIT|GL_STENCIL_BUFFER_BIT);
    glBindFramebuffer(GL_READ_FRAMEBUFFER,fb[0]);
    std::vector<unsigned char> before(W*H*4), after(before.size());
    std::vector<float> depth(W*H), depthAfter(depth.size());
    glReadPixels(0,0,W,H,GL_RGBA,GL_UNSIGNED_BYTE,before.data());
    glReadPixels(0,0,W,H,GL_DEPTH_COMPONENT,GL_FLOAT,depth.data());

    // Deliberately use distinct read and draw FBOs, a nonzero active unit,
    // populated bindings in every overwritten slot, and nondefault state.
    glBindFramebuffer(GL_READ_FRAMEBUFFER,fb[1]);
    glBindVertexArray(vao); glBindBuffer(GL_ARRAY_BUFFER,vbo);
    for(unsigned i=0;i<4;++i) {
        glActiveTexture(GL_TEXTURE0+i); glBindTexture(GL_TEXTURE_2D,textures[i]);
    }
    glActiveTexture(GL_TEXTURE0+5);
    glScissor(3,2,W-6,H-4); glEnable(GL_SCISSOR_TEST);
    glEnable(GL_DEPTH_TEST); glEnable(GL_BLEND); glEnable(GL_POLYGON_OFFSET_FILL);
    glEnable(GL_STENCIL_TEST); glEnable(GL_CULL_FACE);
    glDepthFunc(GL_GREATER); glDepthMask(GL_TRUE);
    GLint program=0; glGetIntegerv(GL_CURRENT_PROGRAM,&program);
    auto equal=[&](GLenum key,GLint value) { GLint actual=0;glGetIntegerv(key,&actual);assert(actual==value); };
    auto restored=[&] {
        equal(GL_CURRENT_PROGRAM,program); equal(GL_VERTEX_ARRAY_BINDING,vao); equal(GL_ARRAY_BUFFER_BINDING,vbo);
        equal(GL_DRAW_FRAMEBUFFER_BINDING,fb[0]); equal(GL_READ_FRAMEBUFFER_BINDING,fb[1]);
        equal(GL_ACTIVE_TEXTURE,GL_TEXTURE0+5); equal(GL_DEPTH_FUNC,GL_GREATER);
        GLboolean mask=0;glGetBooleanv(GL_DEPTH_WRITEMASK,&mask);assert(mask);
        for(auto cap:{GL_DEPTH_TEST,GL_BLEND,GL_SCISSOR_TEST,GL_POLYGON_OFFSET_FILL,GL_STENCIL_TEST,GL_CULL_FACE})
            assert(glIsEnabled(cap));
        for(unsigned i=0;i<4;++i) {glActiveTexture(GL_TEXTURE0+i);equal(GL_TEXTURE_BINDING_2D,textures[i]);}
        glActiveTexture(GL_TEXTURE0+5);
        GLint view[4],scissor[4];glGetIntegerv(GL_VIEWPORT,view);glGetIntegerv(GL_SCISSOR_BOX,scissor);
        assert(view[0]==0 && view[1]==0 && view[2]==W && view[3]==H);
        assert(scissor[0]==3 && scissor[1]==2 && scissor[2]==W-6 && scissor[3]==H-4);
        assert(glGetError()==GL_NO_ERROR);
    };
    Batch b;
    b.fogGrid.assign(FogTile*FogTile,{0,0,1,0});
    b.vertices={{{-1,-1,0,1},{0,0,0},0},{{3,-1,0,1},{0,0,0},0},{{-1,3,0,1},{0,0,0},0}};
    b.params.eyeTime[2]=1.0f;
    b.params.rightX[0]=1; b.params.rightX[3]=1.65f*H/W;
    b.params.upY[2]=1; b.params.upY[3]=1.65f;
    b.params.forwardLight[1]=1; b.params.forwardLight[3]=1;
    b.params.depthMode[0]=1.002f; b.params.depthMode[1]=-.2002f;
    b.params.viewport[2]=W; b.params.viewport[3]=H;
    b.params.fog[0]=.29f; b.params.fog[1]=.31f; b.params.fog[2]=.43f; b.params.fog[3]=3;
    b.params.wetness[0]=1; b.params.wetness[2]=-32; b.params.wetness[3]=-32;
    GLPass pass;
    restored();
    // Cold allocation, then warm upload. The first is fog-off and must
    // preserve exact source color/depth; the second must visibly scatter.
    b.params.wetness[0]=0; assert(pass.Draw(b,W,H,false));restored();
    auto readback=[&] {
        glBindFramebuffer(GL_READ_FRAMEBUFFER,fb[0]);
        glReadPixels(0,0,W,H,GL_RGBA,GL_UNSIGNED_BYTE,after.data());
        glReadPixels(0,0,W,H,GL_DEPTH_COMPONENT,GL_FLOAT,depthAfter.data());
        glBindFramebuffer(GL_READ_FRAMEBUFFER,fb[1]);assert(depth==depthAfter);
    };
    readback(); assert(before==after);
    b.params.wetness[0]=1; assert(pass.Draw(b,W,H,false));restored();
    readback(); unsigned changed=0;
    for(size_t i=0;i<before.size();i+=4)
        changed+=before[i]!=after[i]||before[i+1]!=after[i+1]||before[i+2]!=after[i+2];
    assert(changed>100);
    unsigned foreground=0;
    for(size_t i=0;i<size_t(W)*2*4;i+=4)
        foreground+=before[i]!=after[i]||before[i+1]!=after[i+1]||before[i+2]!=after[i+2];
    assert(foreground>20); // below inherited native scissor
    std::puts("PASS fullscreen fog covers foreground outside stale scissor");
    // Warm shader and a real depth snapshot. Exercise the no-mist pass with
    // all controls, checking the original read/draw FBOs, bindings and depth.
    {
      const auto fogged = after;
      auto original = b.params;
      b.params.wetness[0] = 0.f;
      b.params.lightColor[0][3] = 1023.f;
      b.params.lightColor[1][3] = .5f;
      b.params.lightColor[2][3] = 1.f;
      b.params.lightColor[3][3] = 1.f;
      assert(pass.Draw(b, W, H, false));
      restored();
      readback();
      assert(after != fogged);
      const auto enhanced = after;
      b.params.lightColor[3][3] = 0.f;
      assert(pass.Draw(b, W, H, false));
      restored();
      readback();
      assert(after == enhanced);
      b.params.lightColor[0][3] = 1024.f;
      b.params.lightColor[3][3] = 1.f;
      b.shelter.origin[0] = 1.f;
      b.shelter.top[1] = 8.5f;
      b.shelter.top[2] = 1.f;
      b.shelter.top[3] = 3.9f;
      b.shelter.top[4] = b.shelter.top[7] = 1.f;
      assert(pass.Draw(b, W, H, false));
      restored();
      readback();
      assert(after != enhanced);
      const auto active = after;
      b.shelter = {};
      assert(pass.Draw(b, W, H, false));
      restored();
      readback();
      assert(after == active);
      std::puts("PASS actor GL constants uploaded and cleared without depth or "
                "state changes");
      b.params = original;
      std::puts("PASS environment GL pass preserves depth, bindings and "
                "zero-strength color");
    }
    // Unsupported/invalid fog packets and sticky shader failure must not
    // touch normal bindings, output, or the depth buffer.
    b.fogGrid.pop_back(); assert(!pass.Draw(b,W,H,false));restored();
    b.fogGrid.push_back({0,0,1,0}); pass.fogFailed=true;
    assert(!pass.Draw(b,W,H,false));restored();
    // Compare local waterfall snapshots against a forced full copy. The
    // extra off-screen degenerate triangle selects full capture without
    // affecting rasterization. Color/depth/state must be byte-for-byte equal.
    b.params.fog[3]=1.f;
    b.vertices={{{-.45f,-.4f,0,1},{-.8f,2,.2f},5},
                {{.25f,-.4f,0,1},{.8f,2,.2f},5},
                {{-.1f,.35f,0,1},{0,2,1.3f},5}};
    const auto box=LocalSnapshotBounds(b,W,H,false);
    assert(!box.Full(W,H));
    const auto pixelArea=(box.x1-box.x0)*(box.y1-box.y0);
    auto clearSource=[&] {
        glDisable(GL_SCISSOR_TEST); glClearColor(.24f,.47f,.55f,1.f);
        glClear(GL_COLOR_BUFFER_BIT);
        glEnable(GL_SCISSOR_TEST);
    };
    clearSource(); assert(pass.Draw(b,W,H,false)); restored(); readback();
    const auto cropped=after;
    const Vertex outside{{-3,-3,0,1},{0,0,0},0};
    b.vertices.insert(b.vertices.end(),3,outside);
    assert(LocalSnapshotBounds(b,W,H,false).Full(W,H));
    clearSource(); assert(pass.Draw(b,W,H,false)); restored(); readback();
    assert(cropped==after);
    unsigned materialPixels=0;
    for(size_t i=0;i<after.size();i+=4)
        materialPixels+=after[i]!=61||after[i+1]!=120||after[i+2]!=140;
    assert(materialPixels>10);
    std::printf("PASS local GL waterfall snapshot identical to full copy (%d of %d pixels copied)\n",pixelArea,W*H);
    {
      Batch curtain = b;
      curtain.active = curtain.actor = true;
      curtain.Policy(FIELD_DOMAIN_CURTAIN);
      const auto profile = CascadeFor(curtain, "", 10, 0, 0);
      std::copy(profile.begin(), profile.end(), curtain.shelter.origin);
      curtain.iceLayers = CascadeTile();
      clearSource();
      assert(pass.Draw(curtain, W, H, false));
      restored();
      readback();
      const auto textured = after;
      assert(textured != cropped);
      curtain.params.eyeTime[3] += .2f;
      clearSource();
      assert(pass.Draw(curtain, W, H, false));
      restored();
      readback();
      assert(textured != after);
      clearSource();
      assert(pass.Draw(b, W, H, false));
      restored();
      readback();
      assert(cropped == after);
      std::puts("PASS Lake froth changes pixels, animates, preserves depth, "
                "restores bindings and leaves subsequent draw unchanged");
    }
    // Refractive lens beads copy only small color regions, never depth.
    // Force nonstandard caller blend state and verify exact restoration.
    clearSource(); readback();
    const auto dryLens = after;
    glBlendFuncSeparate(GL_ONE,GL_ONE,GL_ONE,GL_ONE);
    glBlendEquationSeparate(0x800B,0x800B); // reverse subtract
    auto rainLens=Fast::FieldRain::Lens({0,0,W,H},1.f,1.0f,false,false);
    // Use one bead so even this tiny diagnostic render target has a valid
    // non-fallback color rectangle. Preserve the same native scissor.
    size_t first=0;
    while(first<rainLens.vertices.size() && rainLens.vertices[first].material!=Fast::FieldRain::LensDrop) first+=6;
    assert(first<rainLens.vertices.size());
    const std::vector<Vertex> single(rainLens.vertices.begin()+first,rainLens.vertices.begin()+first+6);
    rainLens.vertices=single; rainLens.receiverRanges.clear(); rainLens.RecordReceiverScissor(0,Fast::FieldWater::ReceiverScissor{0,0,W,H});
    const auto copies=LensSnapshotRects(rainLens,W,H,false);
    assert(copies.count==1 && copies.pixels>0 && copies.pixels<W*H/10);
    assert(pass.Draw(rainLens,W,H,false));
    restored();
    equal(GL_BLEND_SRC_RGB,GL_ONE); equal(GL_BLEND_DST_RGB,GL_ONE);
    equal(GL_BLEND_SRC_ALPHA,GL_ONE); equal(GL_BLEND_DST_ALPHA,GL_ONE);
    equal(GL_BLEND_EQUATION_RGB,0x800B); equal(GL_BLEND_EQUATION_ALPHA,0x800B);
    readback();
    unsigned lensPixels=0;
    for(size_t i=0;i<after.size();i+=4)
        lensPixels+=after[i]!=dryLens[i] || after[i+1]!=dryLens[i+1] || after[i+2]!=dryLens[i+2];
    assert(lensPixels>0);
    glBlendEquationSeparate(GL_FUNC_ADD,GL_FUNC_ADD);
    glBlendFuncSeparate(GL_SRC_ALPHA,GL_ONE_MINUS_SRC_ALPHA,GL_ONE,GL_ONE_MINUS_SRC_ALPHA);
    std::printf("PASS GLPass refractive rain lens: %u blended pixels, bounded color copy, unchanged depth, restored blend/scissor state\n",lensPixels);
    pass.Release();restored();
    glBindFramebuffer(GL_DRAW_FRAMEBUFFER,0); glBindFramebuffer(GL_READ_FRAMEBUFFER,0);
    glDeleteFramebuffers(2,fb);glDeleteTextures(2,surfaces);glDeleteTextures(4,textures);
    glDeleteVertexArrays(1,&vao);glDeleteBuffers(1,&vbo);
    std::printf("PASS exact GLPass cold/warm fog + fallback: %u changed pixels, untouched depth and restored backend bindings/state\n",changed);
    std::fflush(stdout);
}

#include "third_person_receiver_fixture.h"
#include <cstdlib>
#include <string>

extern "C" void field_third_person_gl_test() {
    using namespace Fast::FieldWater;
    using namespace ThirdPersonReceiver;
    constexpr GLenum depthClamp = 0x864F;
    GLuint fbo, images[2], vao, vbo;
    glGenFramebuffers(1, &fbo);
    glGenTextures(2, images);
    glGenVertexArrays(1, &vao);
    glGenBuffers(1, &vbo);
    glBindFramebuffer(GL_DRAW_FRAMEBUFFER, fbo);
    glBindFramebuffer(GL_READ_FRAMEBUFFER, fbo);
    glBindTexture(GL_TEXTURE_2D, images[0]);
    glTexImage2D(GL_TEXTURE_2D, 0, GL_RGB8, Width, Height, 0, GL_RGB, GL_UNSIGNED_BYTE, nullptr);
    glFramebufferTexture2D(GL_DRAW_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, images[0], 0);
    glBindTexture(GL_TEXTURE_2D, images[1]);
    glTexImage2D(GL_TEXTURE_2D, 0, GL_DEPTH24_STENCIL8, Width, Height, 0, GL_DEPTH_STENCIL, GL_UNSIGNED_INT_24_8,
                 nullptr);
    glFramebufferTexture2D(GL_DRAW_FRAMEBUFFER, GL_DEPTH_STENCIL_ATTACHMENT, GL_TEXTURE_2D, images[1], 0);
    assert(glCheckFramebufferStatus(GL_DRAW_FRAMEBUFFER) == GL_FRAMEBUFFER_COMPLETE);
    glViewport(0, 0, Width, Height);
    for (auto cap : { GL_SCISSOR_TEST, GL_BLEND, GL_POLYGON_OFFSET_FILL, GL_CULL_FACE, GL_STENCIL_TEST })
        glDisable(cap);
    glEnable(GL_DEPTH_TEST);
    glEnable(depthClamp);
    glDepthFunc(GL_LEQUAL);
    auto shader = [](GLenum type, const char* source) {
        GLuint id = glCreateShader(type);
        glShaderSource(id, 1, &source, nullptr);
        glCompileShader(id);
        GLint ok;
        glGetShaderiv(id, GL_COMPILE_STATUS, &ok);
        assert(ok);
        return id;
    };
    GLuint vs = shader(GL_VERTEX_SHADER, GLVertex);
    GLuint fs =
        shader(GL_FRAGMENT_SHADER,
               "#version 150\nuniform vec4 nativeColor; out vec4 outputColor; void main(){outputColor=nativeColor;}");
    GLuint native = glCreateProgram();
    glAttachShader(native, vs);
    glAttachShader(native, fs);
    glBindAttribLocation(native, 0, "position");
    glLinkProgram(native);
    GLint linked;
    glGetProgramiv(native, GL_LINK_STATUS, &linked);
    assert(linked);
    glDeleteShader(vs);
    glDeleteShader(fs);
    auto colorLoc = glGetUniformLocation(native, "nativeColor");
    auto nativeDraw = [&](const std::vector<Vertex>& verts, const std::array<float, 4>& color, bool write) {
        if (verts.empty())
            return;
        glDepthMask(write ? GL_TRUE : GL_FALSE);
        glUseProgram(native);
        glBindVertexArray(vao);
        glBindBuffer(GL_ARRAY_BUFFER, vbo);
        glBufferData(GL_ARRAY_BUFFER, verts.size() * sizeof(Vertex), verts.data(), GL_STREAM_DRAW);
        glEnableVertexAttribArray(0);
        glVertexAttribPointer(0, 4, GL_FLOAT, GL_FALSE, sizeof(Vertex), nullptr);
        glUniform4fv(colorLoc, 1, color.data());
        glDrawArrays(GL_TRIANGLES, 0, GLsizei(verts.size()));
    };
    std::vector<unsigned char> before(Width * Height * 4), after(before.size());
    std::vector<float> depth(Width * Height), depthAfter(depth.size());
    GLPass pass;
    for (const Pose& pose : Poses)
      for (float material : {2.f, 4.f, 6.f, 10.f, 11.f}) {
        const bool architecture = material >= 10.f;
        if (architecture && pose.name != Poses[0].name)
          continue;
        auto scene = Build(pose, material, false);
        const bool layered = material == 4.f || material == 6.f;
        if (layered) {
          auto layers = std::make_shared<IceLayers>();
          layers->size = 32;
          for (int y = 0; y < 32; ++y)
            for (int x = 0; x < 32; ++x) {
              layers->rg.push_back(x < 16 ? 102 : 122);
              layers->rg.push_back(y < 16 ? 101 : 123);
            }
          scene.receiver.iceLayers = layers;
          scene.receiver.params.eyeTime[3] = 0.f;
        }
        const bool deferred = material != 4.f;
        if (deferred)
          scene.receiver.RecordReceiverScissor(
              0, ReceiverScissor{0, 0, Width, Height});
        auto drawNative = [&] {
          glDisable(GL_SCISSOR_TEST);
          glDepthMask(GL_TRUE);
          glClearDepth(1.);
          glClearColor(.12f, .14f, .15f, 1.f);
          glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT |
                  GL_STENCIL_BUFFER_BIT);
          nativeDraw(scene.substrate, GroundColor, true);
          nativeDraw(scene.ground, GroundColor, material != 4.f);
          nativeDraw(scene.player, PlayerColor, true);
        };
        drawNative();
        glReadPixels(0, 0, Width, Height, GL_RGBA, GL_UNSIGNED_BYTE,
                     before.data());
        glReadPixels(0, 0, Width, Height, GL_DEPTH_COMPONENT, GL_FLOAT,
                     depth.data());
        auto replay = [&](std::vector<unsigned char> &result) {
          if (deferred) {
            glEnable(GL_SCISSOR_TEST);
            glScissor(0, 52, Width, Height - 52);
          }
          assert(pass.Draw(scene.receiver, Width, Height, false));
          if (deferred) {
            GLint box[4];
            glGetIntegerv(GL_SCISSOR_BOX, box);
            assert(glIsEnabled(GL_SCISSOR_TEST) && box[0] == 0 &&
                   box[1] == 52 && box[2] == Width && box[3] == Height - 52);
          }
          glReadPixels(0, 0, Width, Height, GL_RGBA, GL_UNSIGNED_BYTE,
                       result.data());
          glReadPixels(0, 0, Width, Height, GL_DEPTH_COMPONENT, GL_FLOAT,
                       depthAfter.data());
          assert(depth == depthAfter);
        };
        replay(after);
        if (layered && pose.name == Poses[0].name) {
          std::vector<unsigned char> moved(after.size()), loop(after.size());
          drawNative();
          scene.receiver.params.eyeTime[3] = 1.6f;
          replay(moved);
          assert(moved != after);
          drawNative();
          scene.receiver.params.eyeTime[3] = 6.4f;
          replay(loop);
          assert(loop == after);
          std::printf("PASS class %.0f layered ice: both motion and exact "
                      "128-frame return, depth preserved\n",
                      material);
        }
        if (architecture) {
          std::vector<unsigned char> still(before.size()), dry(before.size()), contact(before.size());
          drawNative();
          scene.receiver.params.lightColor[0][3] = 32770.f * 16.f + 4.f;
          replay(contact);
          drawNative();
          scene.receiver.params.wetness[1] = 0.f;
          scene.receiver.params.eyeTime[3] = 1.1f;
          scene.receiver.params.lightColor[0][3] = 32770.f * 16.f + 4.f;
          replay(still);
          drawNative();
          scene.receiver.params.wetness[0] = 0.f;
          replay(dry);
          assert(
              ValidateArchitecture("GL", material, before, after, still, dry, contact));
        } else {
          assert(Validate("GL", pose, material, false, before, after));
        }
        if (material == 2.f) {
          std::vector<unsigned char> still(before.size()), sky(before.size());
          drawNative();
          scene.receiver.params.wetness[1] = 0.f;
          replay(still);
          drawNative();
          scene.receiver.params.wetness[1] = .8f;
          scene.receiver.params.fog[0] = .86f;
          scene.receiver.params.fog[1] = .66f;
          scene.receiver.params.fog[2] = .22f;
          replay(sky);
          assert(ValidateOptics("GL", pose, false, before, after, still, sky));
          if (pose.name == Poses[0].name)
            assert(RejectInjectedBanner("GL", pose, false, before, after, still,
                                        sky));
        }
        if (const char *out = std::getenv("COMBOSHIP_RECEIVER_PREVIEW_DIR")) {
          std::string stem = std::string(out) + "/gl-" + pose.name + "-" +
                             std::to_string(int(material));
          SavePpm((stem + "-native.ppm").c_str(), before, false);
          SavePpm((stem + "-material.ppm").c_str(), after, false);
        }
      }
    pass.Release();
    glDisable(depthClamp);
    glUseProgram(0);
    glDeleteProgram(native);
    glBindFramebuffer(GL_DRAW_FRAMEBUFFER, 0);
    glBindFramebuffer(GL_READ_FRAMEBUFFER, 0);
    glDeleteFramebuffers(1, &fbo);
    glDeleteTextures(2, images);
    glDeleteVertexArrays(1, &vao);
    glDeleteBuffers(1, &vbo);
}


// Actual sky backend with native color already present in the framebuffer.
// A nonuniform test pattern catches a missing snapshot, Y inversion, or RGB
// overwrite. The inset viewport and stale scissors emulate native sky tiles.
extern "C" void field_sky_gl_backend_test() {
    using namespace Fast;
    using namespace Fast::FieldWater;
    constexpr int W = 544, H = 320, X = 17, Y = 19, VW = 512, VH = 288;
    GLuint fb, textures[2];
    glGenFramebuffers(1, &fb);
    glGenTextures(2, textures);
    glBindFramebuffer(GL_DRAW_FRAMEBUFFER, fb);
    glBindFramebuffer(GL_READ_FRAMEBUFFER, fb);
    glActiveTexture(GL_TEXTURE0);
    glBindTexture(GL_TEXTURE_2D, textures[0]);
    std::vector<unsigned char> native(W * H * 4);
    for (int y = 0; y < H; ++y)
        for (int x = 0; x < W; ++x) {
            const size_t i = (size_t(y) * W + x) * 4;
            const bool dark = x < W / 2;
            native[i] = dark ? 5 + (y % 8) : 130 + (y % 19);
            native[i + 1] = dark ? 8 + (x % 8) : 155 + (x % 19);
            native[i + 2] = dark ? 15 + (y % 9) : 180 + (y % 20);
            native[i + 3] = 255;
        }
    glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA8, W, H, 0, GL_RGBA, GL_UNSIGNED_BYTE, native.data());
    glFramebufferTexture2D(GL_DRAW_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, textures[0], 0);
    glBindTexture(GL_TEXTURE_2D, textures[1]);
    glTexImage2D(GL_TEXTURE_2D, 0, GL_DEPTH24_STENCIL8, W, H, 0, GL_DEPTH_STENCIL, GL_UNSIGNED_INT_24_8, nullptr);
    glFramebufferTexture2D(GL_DRAW_FRAMEBUFFER, GL_DEPTH_STENCIL_ATTACHMENT, GL_TEXTURE_2D, textures[1], 0);
    assert(glCheckFramebufferStatus(GL_DRAW_FRAMEBUFFER) == GL_FRAMEBUFFER_COMPLETE);
    glViewport(X, Y, VW, VH);
    glDisable(GL_SCISSOR_TEST);
    glDepthMask(GL_TRUE);
    glClearDepth(.87);
    glClear(GL_DEPTH_BUFFER_BIT | GL_STENCIL_BUFFER_BIT);
    std::vector<float> depth(W * H), afterDepth(depth.size());
    glReadPixels(0, 0, W, H, GL_DEPTH_COMPONENT, GL_FLOAT, depth.data());
    GLPass pass;
    auto render = [&](bool mm, int cloud, int stars, uint32_t tint,
                      uint32_t frame, uint16_t clock, bool invert = false,
                      bool below = false, float yaw = 0.f,
                      float elevation = .55f, unsigned storm = 0) {
      glActiveTexture(GL_TEXTURE0);
      glBindTexture(GL_TEXTURE_2D, textures[0]);
      glTexSubImage2D(GL_TEXTURE_2D, 0, 0, 0, W, H, GL_RGBA, GL_UNSIGNED_BYTE,
                      native.data());
      glEnable(GL_SCISSOR_TEST);
      glScissor(X + 6, Y + 7, VW - 20, VH - 20);
      Batch batch;
      const float pitch = below ? -1.15f : elevation;
      auto &u = batch.params;
      u.rightX[0] = std::cos(yaw);
      u.rightX[1] = -std::sin(yaw);
      u.rightX[3] = 1.73205f * VH / VW;
      u.upY[0] = -std::sin(yaw) * std::sin(pitch);
      u.upY[1] = -std::cos(yaw) * std::sin(pitch);
      u.upY[2] = std::cos(pitch);
      u.upY[3] = 1.73205f;
      u.forwardLight[0] = std::sin(yaw) * std::cos(pitch);
      u.forwardLight[1] = std::cos(yaw) * std::cos(pitch);
      u.forwardLight[2] = std::sin(pitch);
      u.viewport[0] = X;
      u.viewport[1] = Y;
      u.viewport[2] = VW;
      u.viewport[3] = VH;
      FieldSky::Build(batch, FieldSkyHost_Flags(storm, 1, mm, 0), frame, clock,
                      tint, invert, false, cloud, stars);
      batch.RecordReceiverScissor(0, ReceiverScissor{X, Y, VW, VH});
      assert(pass.Draw(batch, W, H, invert));
      GLint box[4];
      glGetIntegerv(GL_SCISSOR_BOX, box);
      assert(glIsEnabled(GL_SCISSOR_TEST) && box[0] == X + 6 &&
             box[1] == Y + 7 && box[2] == VW - 20 && box[3] == VH - 20);
      std::vector<unsigned char> result(native.size());
      glReadPixels(0, 0, W, H, GL_RGBA, GL_UNSIGNED_BYTE, result.data());
      glReadPixels(0, 0, W, H, GL_DEPTH_COMPONENT, GL_FLOAT, afterDepth.data());
      assert(depth == afterDepth && glGetError() == GL_NO_ERROR);
      for (int y = 0; y < H; ++y)
        for (int x = 0; x < W; ++x)
          if (x < X || x >= X + VW || y < Y || y >= Y + VH) {
            const size_t i = (size_t(y) * W + x) * 4;
            assert(std::equal(native.begin() + i, native.begin() + i + 4,
                              result.begin() + i));
          }
      return result;
    };
    const auto plain = render(true, 0, 0, 0xffffff, 180, 1311);
    const auto stars = render(true, 0, 100, 0xffffff, 180, 1311);
    const auto clouds = render(true, 100, 0, 0xffffff, 180, 1311);
    const auto combined = render(true, 100, 100, 0xffffff, 180, 1311);
    const auto moved = render(true, 100, 100, 0xffffff, 212, 1311);
    assert(plain != stars && plain != clouds && stars != combined && clouds != combined && combined != moved);
    // A bright authored sky must not extinguish the new celestial pass.
    // At a fixed view and clock, individual high-contrast stars must also change over time.
    unsigned darkChanges = 0, brightChanges = 0;
    for (int y = Y; y < Y + VH; ++y)
        for (int x = X; x < X + VW; ++x) {
            const size_t i = (size_t(y) * W + x) * 4;
            bool changed = !std::equal(plain.begin() + i, plain.begin() + i + 3, stars.begin() + i);
            (x < W / 2 ? darkChanges : brightChanges) += changed;
        }
    assert(darkChanges > 200 && brightChanges > 200);
    const auto starsLater = render(true, 0, 100, 0xffffff, 192, 1311);
    unsigned twinkling = 0;
    for (int y = Y; y < Y + VH; ++y)
        for (int x = X; x < X + VW; ++x) {
            size_t i = (size_t(y) * W + x) * 4;
            twinkling += int(stars[i + 2]) - int(plain[i + 2]) > 40 &&
                         std::abs(int(starsLater[i + 2]) - int(stars[i + 2])) > 10;
        }
    assert(twinkling > 20);
    for (bool mm : {false, true}) {
        const auto rainyNative = render(mm, 0, 0, 0xffffff, 180, 1311, false, false, 0.f, .55f, 220);
        const auto rainyClouds = render(mm, 100, 0, 0xffffff, 180, 1311, false, false, 0.f, .55f, 220);
        const auto rainyNight = render(mm, 100, 100, 0xffffff, 180, 1311, false, false, 0.f, .55f, 220);
        const auto rainyMoved = render(mm, 100, 0, 0xffffff, 212, 1311, false, false, 0.f, .55f, 220);
        unsigned replaced = 0, moving = 0, celestial = 0;
        for (size_t i = 0; i < rainyNight.size(); i += 4) {
            replaced += std::abs(int(rainyClouds[i + 2]) - int(rainyNative[i + 2])) > 12;
            moving += std::abs(int(rainyClouds[i + 2]) - int(rainyMoved[i + 2])) > 4;
            celestial += int(rainyNight[i + 2]) - int(rainyClouds[i + 2]) > 5;
        }
        std::printf("GL %s rain: %u replaced, %u moving clouds, %u celestial pixels\n",
                    mm ? "MM" : "OoT", replaced, moving, celestial);
        assert(replaced > VW * VH / 5 && moving > VW * VH / 50 && celestial > VW * VH / 100);
    }
    // A sky-only, upward-looking test can miss the gameplay regression:
    // at a slightly downward 60-degree camera, the star field occupies
    // less than half the viewport. Require coherent multi-pixel pulses,
    // not merely a changing one-pixel noise field or drifting nebula.
    for (bool mm : {false, true}) {
        constexpr float gameplayPitch = -.10f;
        const auto onlyA = render(mm, 100, 0, 0xffffff, 180, 1311, false, false, 0.f, gameplayPitch, 220);
        const auto onA = render(mm, 100, 100, 0xffffff, 180, 1311, false, false, 0.f, gameplayPitch, 220);
        const auto onlyB = render(mm, 100, 0, 0xffffff, 192, 1311, false, false, 0.f, gameplayPitch, 220);
        const auto onB = render(mm, 100, 100, 0xffffff, 192, 1311, false, false, 0.f, gameplayPitch, 220);
        auto emission = [&](const auto& on, const auto& only, int x, int y) {
            size_t i = (size_t(y) * W + x) * 4;
            return std::max({int(on[i]) - int(only[i]), int(on[i + 1]) - int(only[i + 1]),
                             int(on[i + 2]) - int(only[i + 2])});
        };
        unsigned coherent = 0;
        for (int y = Y + VH * 3 / 5 + 4; y < Y + VH - 4; ++y) {
            for (int x = X + 4; x < X + VW - 4; ++x) {
                int a = emission(onA, onlyA, x, y), b = emission(onB, onlyB, x, y);
                if (std::max(a, b) < 65 || std::abs(a - b) < 32) continue;
                const auto& peak = a > b ? onA : onB;
                const auto& only = a > b ? onlyA : onlyB;
                int ring = emission(peak, only, x - 4, y) + emission(peak, only, x + 4, y) +
                           emission(peak, only, x, y - 4) + emission(peak, only, x, y + 4);
                if (std::max(a, b) - ring / 4 < 30) continue;
                int sign = a > b ? 1 : -1;
                int neighbours = 0;
                for (int dy = -1; dy <= 1; ++dy)
                    for (int dx = -1; dx <= 1; ++dx)
                        neighbours += sign * (emission(onA, onlyA, x + dx, y + dy) -
                                              emission(onB, onlyB, x + dx, y + dy)) > 16;
                coherent += neighbours >= 6;
            }
        }
        std::printf("GL %s 60-degree gameplay rain: %u coherent multi-pixel star-pulse centres\n",
                    mm ? "MM" : "OoT", coherent);
        assert(coherent >= 90);
    }
    assert(render(true, 100, 100, 0xff0808, 180, 1311) == combined);
    assert(render(false, 100, 100, 0xff0808, 180, 1311) !=
           render(false, 100, 100, 0x08ff08, 180, 1311));
    assert(render(true, 100, 100, 0xffffff, 180, 1311, false, true) == native);
    assert(render(true, 100, 100, 0xffffff, 180, 1311, true, true) == native);
    // A legacy Market sky face can extend below the mathematical horizon.
    // The independent 3D Market composition must cover those old texels too.
    const auto market =
        render(false, 100, 0, FIELD_SKY_MARKET_BACKGROUND | 0xffffff, 180,
               32768, false, true);
    assert(market != native);
    assert(render(false, 100, 0, 0xffffff, 180, 32768, false, true) == native);
    // Keep overcast visible, but limit changes between stationary-camera
    // frames. A late-session weather transition must not teleport the field.
    const auto stormBefore = render(false, 100, 0, 0xffffff, 2400, 32768, false,
                                    false, 1.57f, .88f, 255);
    const auto stormAfter = render(false, 100, 0, 0xffffff, 2450, 32768, false,
                                   false, 1.57f, .88f, 255);
    unsigned long long motionTotal = 0;
    unsigned motionPixels = 0;
    for (int y = Y; y < Y + VH; ++y)
      for (int x = X; x < X + VW; ++x) {
        const size_t i = (size_t(y) * W + x) * 4;
        unsigned peak = 0;
        for (size_t ch = 0; ch < 3; ++ch) {
          const unsigned delta =
              std::abs(int(stormBefore[i + ch]) - int(stormAfter[i + ch]));
          motionTotal += delta;
          peak = std::max(peak, delta);
        }
        motionPixels += peak > 30;
      }
    const double motionMean = double(motionTotal) / (3 * VW * VH);
    std::printf(
        "GL noon storm 2.5 seconds: mean %.2f LSB, %u high-contrast changes\n",
        motionMean, motionPixels);
    assert(motionMean > .10 && motionMean < 15. && motionPixels < VW * VH / 5);
    // Daytime celestial slider should not brighten the artwork.
    assert(render(true, 100, 0, 0xffffff, 180, 32768) ==
           render(true, 100, 100, 0xffffff, 180, 32768));
    // Sunset/dawn palettes used to switch from warm orange to cold blue
    // at warmSky=.38, causing a discontinuity in one clock tick. Render
    // across that exact sunrise threshold with the camera and time fixed.
    for (bool mm : {false, true}) {
        const auto atMinute = [&](unsigned minute) {
            return render(mm, 100, 100, 0xffffff, 180, uint16_t(minute * 65536u / 1440u),
                          false, false, 1.57f, .43f, 0);
        };
        const auto before = atMinute(446);
        const auto after = atMinute(447);
        unsigned long long total = 0;
        unsigned abrupt = 0;
        for (int y = Y; y < Y + VH; ++y)
            for (int x = X; x < X + VW; ++x) {
                const size_t i = (size_t(y) * W + x) * 4;
                unsigned peak = 0;
                for (size_t ch = 0; ch < 3; ++ch) {
                    const unsigned delta = std::abs(int(before[i + ch]) - int(after[i + ch]));
                    total += delta;
                    peak = std::max(peak, delta);
                }
                abrupt += peak > 24;
            }
        const double mean = double(total) / (3 * VW * VH);
        std::printf("GL %s dawn continuity 07:26-07:27: mean %.2f LSB, %u abrupt pixels\n",
                    mm ? "MM" : "OoT", mean, abrupt);
        assert(mean < 4.0 && abrupt < VW * VH / 50);
    }
    // Sweep overlap in eight 45-degree camera headings plus the zenith.
    // Compare against the identical sky with only cloud motion disabled.
    // Even with a narrow stale scissor, every heading must have responsive
    // cloud pixels; no localized, screen-space UV-sized patch is sufficient.
    for (bool mm : {false, true}) {
      for (unsigned step = 0; step < 9; ++step) {
        const float yaw = float(step) * .7853981634f;
        const float pitch = step == 8 ? 1.5707963268f : .55f;
        const unsigned storm = step == 8 ? 180 : 0;
        const auto off = render(mm, 0, 0, 0xffffff, 180, 32768, false, false,
                                yaw, pitch, storm);
        const auto on = render(mm, 100, 0, 0xffffff, 180, 32768, false, false,
                               yaw, pitch, storm);
        unsigned changed = 0;
        for (int y = Y; y < Y + VH; ++y)
          for (int x = X; x < X + VW; ++x) {
            const size_t i = (size_t(y) * W + x) * 4;
            changed += std::abs(int(on[i]) - int(off[i])) > 1 ||
                       std::abs(int(on[i + 1]) - int(off[i + 1])) > 1 ||
                       std::abs(int(on[i + 2]) - int(off[i + 2])) > 1;
          }
        std::printf(
            "GL %s cloud coverage %u: %.1f%% of viewport changed (>1 LSB)\n",
            mm ? "MM" : "OoT", step, 100.0 * changed / (VW * VH));
        assert(changed > VW * VH / 20);
      }
    }
    std::printf("PASS actual GL sky snapshot: %u dark-base star pixels, %u bright-base star pixels; native depth and offset viewport unchanged, moon isolation and moving independent layers\n",
                darkChanges, brightChanges);
    pass.Release();
    glDisable(GL_SCISSOR_TEST);
    glBindFramebuffer(GL_DRAW_FRAMEBUFFER, 0);
    glBindFramebuffer(GL_READ_FRAMEBUFFER, 0);
    glDeleteFramebuffers(1, &fb);
    glDeleteTextures(2, textures);
}
