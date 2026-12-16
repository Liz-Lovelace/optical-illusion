// Noise that fuses to a flat colour while your eye is still relative to the
// screen, and breaks up when your head, eyes or the screen move.
//
// Built twice: `optical-illusion` is fullscreen at the display's top refresh
// rate, and `optical-illusion-preview` (-DPREVIEW=1) shows the square we'd post
// on social media, at 60 Hz. See README.md.

#define GL_GLEXT_PROTOTYPES
#define GLFW_INCLUDE_GLCOREARB
#include <GLFW/glfw3.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static void die(const char *what, const char *detail) {
    fprintf(stderr, "optical-illusion: %s: %s\n", what, detail);
    glfwTerminate();
    exit(1);
}

#include "render.h"

#ifndef PREVIEW
#define PREVIEW 0
#endif

#if PREVIEW
// release/art.raw, linked straight into the binary.
__asm__(".section .rodata\nart_mask: .incbin \"release/art.raw\"\n.previous");
extern const unsigned char art_mask[];
#endif

// Cancels LCD ghosting on even cycles, at the cost of a faint tick every 2 s.
// For testing on our own screen only: set to 0 for video exports and the web.
#define ANTI_GHOST 1

#define VIDEO_HZ 60

#if PREVIEW
static const char *NAME = "optical-illusion-preview";
static const Settings DEFAULTS = {.cell = 4, .phases = 2, .hold = 1, .contrast = 30, .palette = 1};
#else
static const char *NAME = "optical-illusion";
static const Settings DEFAULTS = {.cell = 6, .phases = 2, .hold = 1, .contrast = 30, .palette = 1};
#endif

static Settings S;
static int paused;
static int view = VIEW_NOISE;

static int clampi(int v, int lo, int hi) { return v < lo ? lo : v > hi ? hi : v; }

static void sanitize(void) {
    S.cell = clampi(S.cell, 1, 200);
    S.phases = clampi(S.phases, 2, 16);
    S.hold = clampi(S.hold, 1, 9);
    S.contrast = clampi(S.contrast, 5, 100);
    S.palette = ((S.palette % N_PALETTES) + N_PALETTES) % N_PALETTES;
}

static void on_glfw_error(int code, const char *msg) {
    fprintf(stderr, "optical-illusion: GLFW error %d: %s\n", code, msg);
}

// ---- settings file -------------------------------------------------------

static const char *config_path(void) {
    static char path[4096];
    const char *home = getenv("HOME");
    snprintf(path, sizeof path, "%s/.config/%s.conf", home ? home : ".", NAME);
    return path;
}

static void load_settings(void) {
    S = DEFAULTS;
    FILE *f = fopen(config_path(), "r");
    if (!f) return;
    char line[256], key[32];
    int v;
    while (fgets(line, sizeof line, f)) {
        if (sscanf(line, "%31s %d", key, &v) != 2) continue;
        if (!strcmp(key, "contrast")) S.contrast = v;
        if (PREVIEW) continue;  // everything else is fixed in the preview
        if (!strcmp(key, "cell")) S.cell = v;
        else if (!strcmp(key, "phases")) S.phases = v;
        else if (!strcmp(key, "hold")) S.hold = v;
        else if (!strcmp(key, "palette")) S.palette = v;
    }
    fclose(f);
    sanitize();
}

// ---- input ---------------------------------------------------------------

static void on_key(GLFWwindow *w, int key, int scancode, int action, int mods) {
    (void)scancode; (void)mods;
    if (action == GLFW_RELEASE) return;
    switch (key) {
    case GLFW_KEY_ESCAPE: glfwSetWindowShouldClose(w, GLFW_TRUE); return;
    case GLFW_KEY_EQUAL: S.contrast += 5; break;
    case GLFW_KEY_MINUS: S.contrast -= 5; break;
    default:
        if (PREVIEW) return;
        switch (key) {
        case GLFW_KEY_UP:    S.cell++; break;
        case GLFW_KEY_DOWN:  S.cell--; break;
        case GLFW_KEY_RIGHT: S.phases++; break;
        case GLFW_KEY_LEFT:  S.phases--; break;
        case GLFW_KEY_C:     S.palette++; break;
        case GLFW_KEY_SPACE: if (action == GLFW_PRESS) paused = !paused; break;
        case GLFW_KEY_F: if (action == GLFW_PRESS) view = view == VIEW_FLASH ? VIEW_NOISE : VIEW_FLASH; break;
        case GLFW_KEY_G: if (action == GLFW_PRESS) view = view == VIEW_GREY ? VIEW_NOISE : VIEW_GREY; break;
        case GLFW_KEY_BACKSPACE: S = DEFAULTS; paused = 0; view = VIEW_NOISE; break;
        default:
            if (key >= GLFW_KEY_1 && key <= GLFW_KEY_9) S.hold = key - GLFW_KEY_0;
        }
    }
    sanitize();
}

// Highest refresh rate the monitor offers at its current resolution.
static int best_refresh(GLFWmonitor *mon, const GLFWvidmode *cur) {
    int n, best = cur->refreshRate;
    const GLFWvidmode *modes = glfwGetVideoModes(mon, &n);
    for (int i = 0; i < n; i++)
        if (modes[i].width == cur->width && modes[i].height == cur->height &&
            modes[i].refreshRate > best)
            best = modes[i].refreshRate;
    return best;
}

int main(void) {
    load_settings();

    glfwSetErrorCallback(on_glfw_error);
    if (!glfwInit()) return 1;

    GLFWmonitor *mon = glfwGetPrimaryMonitor();
    if (!mon) die("no monitor", "GLFW found no display");
    const GLFWvidmode mode = *glfwGetVideoMode(mon);
    // The rate is set once, as the window opens, and GLFW restores the old one on
    // exit (see the reset there). Don't switch it while running.
    const int hz = PREVIEW ? VIDEO_HZ : best_refresh(mon, &mode);

    glfwWindowHint(GLFW_CONTEXT_VERSION_MAJOR, 3);
    glfwWindowHint(GLFW_CONTEXT_VERSION_MINOR, 3);
    glfwWindowHint(GLFW_OPENGL_PROFILE, GLFW_OPENGL_CORE_PROFILE);
    glfwWindowHint(GLFW_REFRESH_RATE, hz);
    glfwWindowHint(GLFW_AUTO_ICONIFY, GLFW_FALSE);
    glfwWindowHint(GLFW_DEPTH_BITS, 0);
    glfwWindowHint(GLFW_STENCIL_BITS, 0);
    glfwWindowHintString(GLFW_X11_CLASS_NAME, NAME);
    glfwWindowHintString(GLFW_X11_INSTANCE_NAME, NAME);

    GLFWwindow *win = glfwCreateWindow(mode.width, mode.height, NAME, mon, NULL);
    if (!win) die("window creation failed", "see the GLFW error above");
    glfwMakeContextCurrent(win);
    glfwSwapInterval(1);  // exactly one new image per screen refresh
    glfwSetInputMode(win, GLFW_CURSOR, GLFW_CURSOR_HIDDEN);
    glfwSetKeyCallback(win, on_key);
    render_init();
#if PREVIEW
    art_init(art_mask);
#endif

    // Steps are counted in displayed frames, not clock time, so no step is ever
    // skipped and every cell gets its turn.
    unsigned long tick = 0;
    int since_slip = 0;
    long frames = 0, late = 0;
    double start = 0, prev = 0;
    const double settle = glfwGetTime() + 1.0;

    while (!glfwWindowShouldClose(win)) {
        // LCDs flip the drive polarity of each pixel every refresh (some every
        // two). If our cycle is an even number of refreshes, a cell can be lit
        // only on, say, the positive ones. That leaves a DC bias which builds up
        // into a ghost of the pattern (image retention). Slipping in one extra
        // refresh every 2 s swaps the polarity, so the bias averages out. Odd
        // cycles balance by themselves. The extra refresh shows the colour the
        // cycle fuses to; repeating a pattern frame would be visible as a flash.
        int slip = 0;
        if (ANTI_GHOST && !paused && S.phases * S.hold % 2 == 0 && ++since_slip >= 2 * hz) {
            since_slip = 0;
            slip = 1;
        }
        const int shown = slip && view != VIEW_GREY ? VIEW_FUSED : view;

        int w, h;
        glfwGetFramebufferSize(win, &w, &h);
        if (PREVIEW) {
            const int side = w / 4;
            glClearColor(0, 0, 0, 1);
            glClear(GL_COLOR_BUFFER_BIT);
            draw_art((w - side) / 2, (h - side) / 2, side, &S, tick, shown);
        } else {
            draw_pattern(0, 0, w, h, &S, tick, shown);
        }

        glfwSwapBuffers(win);
        glfwPollEvents();
        if (!paused && !slip) tick++;

        // Timing stats, ignoring the first second while the display settles.
        const double now = glfwGetTime();
        if (start == 0) {
            if (now > settle) start = now;
        } else {
            frames++;
            if (now - prev > 1.5 / hz) late++;
        }
        prev = now;
    }

    const double seconds = start > 0 ? prev - start : 0;
    const int ran_hz = glfwGetVideoMode(mon)->refreshRate;
    glfwDestroyWindow(win);
    const int after_hz = glfwGetVideoMode(mon)->refreshRate;
    glfwTerminate();

    // On this laptop (amdgpu) X goes back to 144 Hz here but the panel really
    // stays at 60: the modes differ only in blanking, and the driver skips the
    // full reset. Powering the screen off and on forces one.
    if (after_hz != ran_hz &&
        system("xset dpms force off; sleep 2; xset dpms force on") != 0)
        fprintf(stderr, "optical-illusion: could not reset the display\n");

    FILE *f = fopen(config_path(), "w");
    if (!f) {
        perror(config_path());
        return 1;
    }
    fprintf(f, "cell %d\nphases %d\nhold %d\ncontrast %d\npalette %d\n",
            S.cell, S.phases, S.hold, S.contrast, S.palette);
    fprintf(f, "# last run: wanted %d Hz, display was %d Hz, measured %.1f fps, %ld late of %ld frames\n",
            hz, ran_hz, seconds > 0 ? frames / seconds : 0.0, late, frames);
    fprintf(f, "# display: %d Hz before, %d Hz after\n", mode.refreshRate, after_hz);
    fclose(f);
    return 0;
}
