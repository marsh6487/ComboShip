// Optional offline visual diagnostic: run the exact renderer lens pass on
// user-provided RGB footage, with no game assets or executable required.
#include "field_fog_gl_backend_test.cpp"
extern "C" {
static GLuint plateFbo, plateTextures[2];
static Fast::FieldWater::GLPass platePass;
void lens_plate_open(int w, int h) {
    glGenFramebuffers(1, &plateFbo);
    glGenTextures(2, plateTextures);
    glBindFramebuffer(GL_DRAW_FRAMEBUFFER, plateFbo);
    glBindFramebuffer(GL_READ_FRAMEBUFFER, plateFbo);
    glActiveTexture(GL_TEXTURE0);
    glBindTexture(GL_TEXTURE_2D, plateTextures[0]);
    glTexImage2D(GL_TEXTURE_2D, 0, GL_RGB8, w, h, 0, GL_RGB, GL_UNSIGNED_BYTE, nullptr);
    glFramebufferTexture2D(GL_DRAW_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, plateTextures[0], 0);
    glBindTexture(GL_TEXTURE_2D, plateTextures[1]);
    glTexImage2D(GL_TEXTURE_2D, 0, GL_DEPTH24_STENCIL8, w, h, 0, GL_DEPTH_STENCIL, GL_UNSIGNED_INT_24_8, nullptr);
    glFramebufferTexture2D(GL_DRAW_FRAMEBUFFER, GL_DEPTH_STENCIL_ATTACHMENT, GL_TEXTURE_2D, plateTextures[1], 0);
    glViewport(0, 0, w, h);
    glDisable(GL_SCISSOR_TEST);
    glDepthMask(GL_TRUE);
    glClearDepth(.75);
    glClear(GL_DEPTH_BUFFER_BIT);
    assert(glCheckFramebufferStatus(GL_DRAW_FRAMEBUFFER) == GL_FRAMEBUFFER_COMPLETE);
}
int64_t lens_plate_draw(int w, int h, float seconds, float rain, const unsigned char* input, unsigned char* output) {
    glActiveTexture(GL_TEXTURE0);
    glBindTexture(GL_TEXTURE_2D, plateTextures[0]);
    glTexSubImage2D(GL_TEXTURE_2D, 0, 0, 0, w, h, GL_RGB, GL_UNSIGNED_BYTE, input);
    auto b = Fast::FieldRain::Lens({ 0, 0, w, h }, rain, seconds, false, false);
    const auto rects = Fast::FieldWater::LensSnapshotRects(b, w, h, false);
    if (!b.vertices.empty()) {
        assert(rects.count && rects.pixels > 0);
        assert(platePass.Draw(b, w, h, false));
    }
    glReadPixels(0, 0, w, h, GL_RGB, GL_UNSIGNED_BYTE, output);
    assert(glGetError() == GL_NO_ERROR);
    return rects.pixels;
}
void lens_plate_close() {
    platePass.Release();
    glDeleteFramebuffers(1, &plateFbo);
    glDeleteTextures(2, plateTextures);
}
}
