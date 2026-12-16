// GLSL sources, kept apart from main.c so the pattern is easy to tweak.
// (Raw strings in C are a GCC extension: build with -std=gnu11.)

static const char *VERT_SRC = R"(#version 330 core
void main() {
    // One triangle that covers the whole screen.
    vec2 p = vec2((gl_VertexID << 1) & 2, gl_VertexID & 2);
    gl_Position = vec4(p * 2.0 - 1.0, 0.0, 1.0);
}
)";

static const char *FRAG_SRC = R"(#version 330 core
uniform ivec2 uOrigin;  // bottom-left pixel of the pattern
uniform int  uCell;     // cell size in pixels
uniform int  uPhases;   // cycle length: each cell is lit in 1 of uPhases steps
uniform int  uStep;     // current step, 0 .. uPhases-1
uniform bool uSync;     // all cells in step: the whole screen flashes
uniform vec3 uLit;      // sRGB
uniform vec3 uDark;     // sRGB
out vec4 color;

uint hash(uvec2 v) {    // pcg2d
    v = v * 1664525u + 1013904223u;
    v.x += v.y * 1664525u;
    v.y += v.x * 1664525u;
    v ^= v >> 16u;
    v.x += v.y * 1664525u;
    v.y += v.x * 1664525u;
    v ^= v >> 16u;
    return v.x;
}

void main() {
    // Every cell runs the same on/off waveform, only shifted in time by a fixed
    // random amount. So over one cycle all cells emit the same light, whatever
    // the panel's gamma or response time, and a still eye sees a flat field.
    uvec2 cell = uvec2(ivec2(gl_FragCoord.xy) - uOrigin) / uint(uCell);
    uint slot = uSync ? 0u : hash(cell) % uint(uPhases);
    color = vec4(slot == uint(uStep) ? uLit : uDark, 1.0);
}
)";

// The release picture: a mask, then its inverse.
static const char *ART_SRC = R"(#version 330 core
uniform sampler2D uMask;
uniform ivec2 uOrigin;
uniform float uSide;
uniform int   uFrame;   // 0 = mask, 1 = inverse, 2 = the average of the two
uniform float uDark;    // brightness of the dark parts, linear, relative to lit
uniform vec3  uLit;     // sRGB
out vec4 color;
void main() {
    vec2 uv = (gl_FragCoord.xy - vec2(uOrigin)) / uSide;
    float m = texture(uMask, vec2(uv.x, 1.0 - uv.y)).r;
    if (uFrame == 1) m = 1.0 - m;
    if (uFrame == 2) m = 0.5;
    // Blend in linear light, so soft edges also cancel exactly.
    color = vec4(uLit * pow(mix(uDark, 1.0, m), 1.0 / 2.2), 1.0);
}
)";
