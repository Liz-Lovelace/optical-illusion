// Fullscreen noise that fuses to flat grey while your eye is still relative to
// the screen, and breaks up when your head, eyes or the screen move. Esc quits.
//
// This is a frozen snapshot with fixed settings. It needs only X11 and OpenGL
// 3.3, and it never changes the display mode: it draws one step per refresh at
// whatever rate the display is already running.

#define GL_GLEXT_PROTOTYPES
#include <GL/glcorearb.h>
#include <GL/glx.h>
#include <X11/Xatom.h>
#include <X11/Xlib.h>
#include <X11/Xutil.h>
#include <X11/keysym.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

// The look. Each cell is lit in 1 of PHASES consecutive frames.
#define CELL 23
#define PHASES 2
#define LIT 1.0f     // white
#define DARK 0.0f    // black
#define FUSED 0.73f  // what the two average to: 0.5 in linear light, gamma 2.2

// LCDs flip each pixel's drive polarity every refresh. With an even PHASES, a
// cell would always be lit on the same polarity, and the DC bias leaves a ghost
// of the pattern on the panel. One extra flat frame this often cancels it.
#define GHOST_FIX_SECONDS 2.0

#define STR2(x) #x
#define STR(x) STR2(x)

static const char *VERT =
    "#version 330 core\n"
    "void main() {\n"
    "    vec2 p = vec2((gl_VertexID << 1) & 2, gl_VertexID & 2);\n"
    "    gl_Position = vec4(p * 2.0 - 1.0, 0.0, 1.0);\n"
    "}\n";

static const char *FRAG =
    "#version 330 core\n"
    "uniform int uStep;\n"
    "uniform float uLit, uDark;\n"
    "out vec4 color;\n"
    "uint hash(uvec2 v) {\n"  // pcg2d
    "    v = v * 1664525u + 1013904223u;\n"
    "    v.x += v.y * 1664525u;\n"
    "    v.y += v.x * 1664525u;\n"
    "    v ^= v >> 16u;\n"
    "    v.x += v.y * 1664525u;\n"
    "    v.y += v.x * 1664525u;\n"
    "    v ^= v >> 16u;\n"
    "    return v.x;\n"
    "}\n"
    "void main() {\n"
    "    uint slot = hash(uvec2(gl_FragCoord.xy) / " STR(CELL) "u) % " STR(PHASES) "u;\n"
    "    color = vec4(vec3(slot == uint(uStep) ? uLit : uDark), 1.0);\n"
    "}\n";

static void die(const char *what) {
    fprintf(stderr, "optical-illusion: %s\n", what);
    exit(1);
}

static GLuint shader(GLenum type, const char *src) {
    GLuint s = glCreateShader(type);
    glShaderSource(s, 1, &src, NULL);
    glCompileShader(s);
    GLint ok;
    glGetShaderiv(s, GL_COMPILE_STATUS, &ok);
    if (!ok) {
        char log[2048];
        glGetShaderInfoLog(s, sizeof log, NULL, log);
        die(log);
    }
    return s;
}

static GLuint build_program(void) {
    GLuint p = glCreateProgram();
    glAttachShader(p, shader(GL_VERTEX_SHADER, VERT));
    glAttachShader(p, shader(GL_FRAGMENT_SHADER, FRAG));
    glLinkProgram(p);
    GLint ok;
    glGetProgramiv(p, GL_LINK_STATUS, &ok);
    if (!ok) die("shader link failed");
    return p;
}

static double now(void) {
    struct timespec t;
    clock_gettime(CLOCK_MONOTONIC, &t);
    return t.tv_sec + t.tv_nsec / 1e9;
}

// Swap exactly once per refresh, through whichever extension the driver has.
static void enable_vsync(Display *d, Window w) {
    PFNGLXSWAPINTERVALEXTPROC ext =
        (PFNGLXSWAPINTERVALEXTPROC)glXGetProcAddressARB((const GLubyte *)"glXSwapIntervalEXT");
    PFNGLXSWAPINTERVALMESAPROC mesa =
        (PFNGLXSWAPINTERVALMESAPROC)glXGetProcAddressARB((const GLubyte *)"glXSwapIntervalMESA");
    const char *have = glXQueryExtensionsString(d, DefaultScreen(d));
    if (have && strstr(have, "GLX_EXT_swap_control") && ext) ext(d, w, 1);
    else if (have && strstr(have, "GLX_MESA_swap_control") && mesa) mesa(1);
    else fprintf(stderr, "optical-illusion: no vsync control; the effect may look wrong\n");
}

static void hide_cursor(Display *d, Window w) {
    char zero = 0;
    XColor black = {0};
    Pixmap px = XCreateBitmapFromData(d, w, &zero, 1, 1);
    XDefineCursor(d, w, XCreatePixmapCursor(d, px, px, &black, &black, 0, 0));
    XFreePixmap(d, px);
}

int main(void) {
    Display *d = XOpenDisplay(NULL);
    if (!d) die("cannot open the X display");
    const int scr = DefaultScreen(d);

    const int fb_attr[] = {GLX_X_RENDERABLE, True, GLX_DOUBLEBUFFER, True,
                           GLX_DRAWABLE_TYPE, GLX_WINDOW_BIT, GLX_RENDER_TYPE, GLX_RGBA_BIT,
                           GLX_X_VISUAL_TYPE, GLX_TRUE_COLOR,
                           GLX_RED_SIZE, 8, GLX_GREEN_SIZE, 8, GLX_BLUE_SIZE, 8, None};
    int n = 0;
    GLXFBConfig *fbs = glXChooseFBConfig(d, scr, fb_attr, &n);
    if (!fbs || !n) die("no usable OpenGL framebuffer config");
    // Skip 32-bit visuals, which a compositor would blend as transparent.
    GLXFBConfig fb = fbs[0];
    XVisualInfo *vi = NULL;
    for (int i = 0; i < n; i++) {
        XVisualInfo *v = glXGetVisualFromFBConfig(d, fbs[i]);
        if (v && v->depth == 24) { vi = v; fb = fbs[i]; break; }
        if (v) XFree(v);
    }
    if (!vi) vi = glXGetVisualFromFBConfig(d, fb);
    if (!vi) die("no usable X visual");
    XFree(fbs);

    XSetWindowAttributes at = {0};
    at.colormap = XCreateColormap(d, RootWindow(d, scr), vi->visual, AllocNone);
    at.event_mask = KeyPressMask | StructureNotifyMask;
    Window w = XCreateWindow(d, RootWindow(d, scr), 0, 0, DisplayWidth(d, scr), DisplayHeight(d, scr),
                             0, vi->depth, InputOutput, vi->visual,
                             CWColormap | CWEventMask | CWBorderPixel | CWBackPixel, &at);
    XStoreName(d, w, "optical illusion");
    XClassHint cls = {"optical-illusion", "optical-illusion"};
    XSetClassHint(d, w, &cls);
    hide_cursor(d, w);

    // Ask the window manager for fullscreen, and any compositor to step aside.
    Atom fs = XInternAtom(d, "_NET_WM_STATE_FULLSCREEN", False);
    XChangeProperty(d, w, XInternAtom(d, "_NET_WM_STATE", False), XA_ATOM, 32, PropModeReplace,
                    (unsigned char *)&fs, 1);
    long bypass = 1;
    XChangeProperty(d, w, XInternAtom(d, "_NET_WM_BYPASS_COMPOSITOR", False), XA_CARDINAL, 32,
                    PropModeReplace, (unsigned char *)&bypass, 1);
    Atom close_msg = XInternAtom(d, "WM_DELETE_WINDOW", False);
    XSetWMProtocols(d, w, &close_msg, 1);
    XMapRaised(d, w);

    PFNGLXCREATECONTEXTATTRIBSARBPROC create = (PFNGLXCREATECONTEXTATTRIBSARBPROC)
        glXGetProcAddressARB((const GLubyte *)"glXCreateContextAttribsARB");
    const int ctx_attr[] = {GLX_CONTEXT_MAJOR_VERSION_ARB, 3, GLX_CONTEXT_MINOR_VERSION_ARB, 3,
                            GLX_CONTEXT_PROFILE_MASK_ARB, GLX_CONTEXT_CORE_PROFILE_BIT_ARB, None};
    GLXContext ctx = create ? create(d, fb, NULL, True, ctx_attr) : NULL;
    if (!ctx || !glXMakeCurrent(d, w, ctx)) die("OpenGL 3.3 is not available");
    enable_vsync(d, w);

    GLuint vao, prog = build_program();
    glGenVertexArrays(1, &vao);
    glBindVertexArray(vao);
    glUseProgram(prog);
    const GLint uStep = glGetUniformLocation(prog, "uStep");
    const GLint uLit = glGetUniformLocation(prog, "uLit");
    const GLint uDark = glGetUniformLocation(prog, "uDark");

    // Steps are counted in displayed frames, not clock time, so none is skipped.
    unsigned step = 0;
    double last_fix = now();
    for (int running = 1; running;) {
        while (XPending(d)) {
            XEvent e;
            XNextEvent(d, &e);
            if (e.type == KeyPress && XLookupKeysym(&e.xkey, 0) == XK_Escape) running = 0;
            else if (e.type == ClientMessage && (Atom)e.xclient.data.l[0] == close_msg) running = 0;
            else if (e.type == ConfigureNotify) glViewport(0, 0, e.xconfigure.width, e.xconfigure.height);
        }
        const double t = now();
        const int fix = PHASES % 2 == 0 && t - last_fix >= GHOST_FIX_SECONDS;
        if (fix) last_fix = t;
        else step = (step + 1) % PHASES;
        glUniform1i(uStep, (int)step);
        glUniform1f(uLit, fix ? FUSED : LIT);
        glUniform1f(uDark, fix ? FUSED : DARK);
        glDrawArrays(GL_TRIANGLES, 0, 3);
        glXSwapBuffers(d, w);
    }

    glXMakeCurrent(d, None, NULL);
    glXDestroyContext(d, ctx);
    XDestroyWindow(d, w);
    XCloseDisplay(d);
    return 0;
}
