// Everything that draws. Shared by the app and anything that renders offscreen.
// The includer provides the GL prototypes and die().
#pragma once
#include <math.h>
#include "shaders.h"

typedef struct {
    int cell;      // pixels
    int phases;    // steps per cycle
    int hold;      // screen refreshes per step
    int contrast;  // percent; 100 = dark cells are fully black
    int palette;
} Settings;

static const float PALETTES[][3] = {
    {1.00f, 1.00f, 1.00f},  // white
    {0.60f, 0.52f, 1.00f},  // violet, the hue of the source video
    {0.20f, 1.00f, 0.45f},  // green
    {1.00f, 0.45f, 0.15f},  // orange
};
#define N_PALETTES ((int)(sizeof PALETTES / sizeof PALETTES[0]))

enum { VIEW_NOISE, VIEW_FLASH, VIEW_GREY, VIEW_FUSED };

static GLuint pattern_prog, art_prog;

static GLuint compile(GLenum type, const char *src) {
    GLuint s = glCreateShader(type);
    glShaderSource(s, 1, &src, NULL);
    glCompileShader(s);
    GLint ok;
    glGetShaderiv(s, GL_COMPILE_STATUS, &ok);
    if (!ok) {
        char log[2048];
        glGetShaderInfoLog(s, sizeof log, NULL, log);
        die("shader compile failed", log);
    }
    return s;
}

static GLuint build_program(const char *frag) {
    GLuint p = glCreateProgram();
    glAttachShader(p, compile(GL_VERTEX_SHADER, VERT_SRC));
    glAttachShader(p, compile(GL_FRAGMENT_SHADER, frag));
    glLinkProgram(p);
    GLint ok;
    glGetProgramiv(p, GL_LINK_STATUS, &ok);
    if (!ok) {
        char log[2048];
        glGetProgramInfoLog(p, sizeof log, NULL, log);
        die("program link failed", log);
    }
    return p;
}

static void render_init(void) {
    GLuint vao;
    glGenVertexArrays(1, &vao);
    glBindVertexArray(vao);
    pattern_prog = build_program(FRAG_SRC);
}

// mask: ART_SIZE x ART_SIZE bytes, top row first, 255 = lit in the first frame.
#define ART_SIZE 960
static inline void art_init(const unsigned char *mask) {
    GLuint tex;
    art_prog = build_program(ART_SRC);
    glGenTextures(1, &tex);
    glBindTexture(GL_TEXTURE_2D, tex);
    glPixelStorei(GL_UNPACK_ALIGNMENT, 1);
    glTexImage2D(GL_TEXTURE_2D, 0, GL_R8, ART_SIZE, ART_SIZE, 0, GL_RED, GL_UNSIGNED_BYTE, mask);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
}

// Scale factor for the dark cells, and for the flat colour a full cycle fuses
// to. Contrast is in linear light, so convert to (approximate) sRGB.
static float dark_scale(const Settings *s) {
    return powf(1.0f - s->contrast / 100.0f, 1.0f / 2.2f);
}
static float fused_scale(const Settings *s) {
    const float dark = 1.0f - s->contrast / 100.0f;
    return powf((1.0f + (s->phases - 1) * dark) / s->phases, 1.0f / 2.2f);
}

static void draw_pattern(int x, int y, int w, int h, const Settings *s, unsigned long tick, int view) {
    const float *c = PALETTES[s->palette];
    float lit[3], dark[3];
    for (int i = 0; i < 3; i++) {
        lit[i] = c[i];
        dark[i] = c[i] * dark_scale(s);
        if (view == VIEW_GREY) lit[i] = dark[i] = 0.5f;
        if (view == VIEW_FUSED) lit[i] = dark[i] = c[i] * fused_scale(s);
    }
    glViewport(x, y, w, h);
    glUseProgram(pattern_prog);
    glUniform2i(glGetUniformLocation(pattern_prog, "uOrigin"), x, y);
    glUniform1i(glGetUniformLocation(pattern_prog, "uCell"), s->cell);
    glUniform1i(glGetUniformLocation(pattern_prog, "uPhases"), s->phases);
    glUniform1i(glGetUniformLocation(pattern_prog, "uStep"), (int)(tick / s->hold % s->phases));
    glUniform1i(glGetUniformLocation(pattern_prog, "uSync"), view == VIEW_FLASH);
    glUniform3fv(glGetUniformLocation(pattern_prog, "uLit"), 1, lit);
    glUniform3fv(glGetUniformLocation(pattern_prog, "uDark"), 1, dark);
    glDrawArrays(GL_TRIANGLES, 0, 3);
}

// The picture for social media: the mask and its inverse on alternate frames.
static inline void draw_art(int x, int y, int side, const Settings *s, unsigned long tick, int view) {
    glViewport(x, y, side, side);
    glUseProgram(art_prog);
    glUniform2i(glGetUniformLocation(art_prog, "uOrigin"), x, y);
    glUniform1f(glGetUniformLocation(art_prog, "uSide"), side);
    glUniform1i(glGetUniformLocation(art_prog, "uFrame"), view == VIEW_FUSED ? 2 : (int)(tick / s->hold % 2));
    glUniform1f(glGetUniformLocation(art_prog, "uDark"), 1.0f - s->contrast / 100.0f);
    glUniform3fv(glGetUniformLocation(art_prog, "uLit"), 1, PALETTES[s->palette]);
    glDrawArrays(GL_TRIANGLES, 0, 3);
}
