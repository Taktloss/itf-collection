/*
 * itf_touch.c – virtuelle Touch-Tasten für Spieler 1 (Android).
 *
 * Eingebautes Mod-Plugin „itf.touch“ (Paket itf.input.touch). Es ändert die
 * psxrecomp-Runtime nicht, sondern nutzt nur deren Mod-Schnittstelle:
 *   - Eingabe: psx_mod_set_controller_source(0, …). Die Runtime verknüpft die
 *     Quelle mit Tastatur/Gamepad (gedrückt, wenn eins von beiden drückt),
 *     danach greift die Pulsdehnung wie bei echten Tasten.
 *   - Zeichnen: psx_host_set_hud_draw_cb, über dem Spielbild und unter dem
 *     Spielmenü, auf dem GL-Thread (unter Android GLES 3).
 *   - Touch lesen: SDL_AddEventWatch. Der Watch läuft unter Android im
 *     Java-Thread, der die Ereignisse einspeist; deshalb sind Finger-Tabelle
 *     und gemerkte Drücke durch eine Sperre bzw. atomar geschützt. Kurze
 *     Tipps zwischen zwei Abfragen gehen nicht verloren (gemerkte Drücke).
 *
 * Layout: Textdatei aus der Umgebungsvariable ITF_TOUCH_LAYOUT (setzt die
 * Android-Activity; der Editor auf der Startseite schreibt sie). Ohne Datei
 * gilt das eingebaute Standard-Layout unten; es muss zu
 * android/java/org/itfcollection/app/TouchLayout.java (DEFAULTS) passen.
 *
 *   visibility=auto|always|off
 *   opacity=0.0..1.0
 *   <taste> x y größe sichtbar      (x, y: Mitte als Anteil von Breite/Höhe,
 *                                    größe: Radius als Anteil der Höhe)
 *
 * Aktiv nur unter Android oder mit ITF_TOUCH=1 (Desktop-Test), nie im
 * Capture-Modus (Referenzbilder bleiben gleich).
 */
#include <SDL3/SDL.h>

#include <stdatomic.h>
#include <stddef.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "host_overlay.h"
#include "mod_plugins.h"
#include "psx_capture.h"
#include "psx_runtime_menu.h"

#ifndef APIENTRY
#if defined(_WIN32)
#define APIENTRY __stdcall
#else
#define APIENTRY
#endif
#endif

/* ---- Tasten ------------------------------------------------------------- */

/* PS1-Bitnummern im Pad-Wort (0 = gedrückt, sio.h). */
enum {
    PAD_SELECT = 0, PAD_START = 3, PAD_UP = 4, PAD_RIGHT = 5, PAD_DOWN = 6,
    PAD_LEFT = 7, PAD_L2 = 8, PAD_R2 = 9, PAD_L1 = 10, PAD_R1 = 11,
    PAD_TRIANGLE = 12, PAD_CIRCLE = 13, PAD_CROSS = 14, PAD_SQUARE = 15,
    PAD_NONE = -1
};

enum Shape { SHAPE_CIRCLE = 0, SHAPE_BOX = 1, SHAPE_PILL = 2 };
enum Icon {
    ICON_SQUARE = 0, ICON_CIRCLE, ICON_CROSS, ICON_TRIANGLE,
    ICON_UP, ICON_DOWN, ICON_LEFT, ICON_RIGHT, ICON_START, ICON_SELECT,
    ICON_MENU
};

typedef struct TouchButton {
    const char *id;   /* Name in der Layout-Datei */
    int pad_bit;      /* PAD_NONE: Sonderfunktion (Menü) */
    int shape, icon;
    float x, y, size; /* Mitte (Anteil Breite/Höhe), Radius (Anteil Höhe) */
    int visible;
} TouchButton;

#define BUTTON_COUNT 11
#define MENU_INDEX 10

/* Standard-Layout, gleich TouchLayout.DEFAULTS (Android-Editor). */
static const TouchButton k_default[BUTTON_COUNT] = {
    {"square",   PAD_SQUARE,   SHAPE_CIRCLE, ICON_SQUARE,   0.11f, 0.78f, 0.130f, 1},
    {"circle",   PAD_CIRCLE,   SHAPE_CIRCLE, ICON_CIRCLE,   0.89f, 0.78f, 0.130f, 1},
    {"cross",    PAD_CROSS,    SHAPE_CIRCLE, ICON_CROSS,    0.11f, 0.47f, 0.085f, 1},
    {"triangle", PAD_TRIANGLE, SHAPE_CIRCLE, ICON_TRIANGLE, 0.89f, 0.47f, 0.085f, 1},
    {"up",       PAD_UP,       SHAPE_BOX,    ICON_UP,       0.07f, 0.10f, 0.050f, 1},
    {"down",     PAD_DOWN,     SHAPE_BOX,    ICON_DOWN,     0.07f, 0.30f, 0.050f, 1},
    {"left",     PAD_LEFT,     SHAPE_BOX,    ICON_LEFT,     0.03f, 0.20f, 0.050f, 1},
    {"right",    PAD_RIGHT,    SHAPE_BOX,    ICON_RIGHT,    0.11f, 0.20f, 0.050f, 1},
    {"start",    PAD_START,    SHAPE_PILL,   ICON_START,    0.50f, 0.07f, 0.045f, 1},
    {"select",   PAD_SELECT,   SHAPE_PILL,   ICON_SELECT,   0.40f, 0.07f, 0.045f, 0},
    {"menu",     PAD_NONE,     SHAPE_PILL,   ICON_MENU,     0.93f, 0.07f, 0.045f, 1},
};

enum Visibility { VIS_AUTO = 0, VIS_ALWAYS = 1, VIS_OFF = 2 };

static TouchButton s_btn[BUTTON_COUNT];
static int s_visibility = VIS_AUTO;
static float s_opacity = 0.6f;

/* Gemeinsamer Zustand Watch-Thread ↔ Hauptthread ↔ GL-Thread. */
static atomic_int s_shown;        /* Tasten sichtbar (automatisch) */
static atomic_uint s_latched;     /* seit der letzten Abfrage gedrückt */
static atomic_uint s_held;        /* jetzt gehalten (aus der Finger-Tabelle) */
static atomic_int s_menu_request; /* Menütaste getippt, F10 senden */
static atomic_int s_view_w, s_view_h;
static atomic_int s_synth_keys;   /* eigene F10-Ereignisse nicht als Tastatur werten */

#define MAX_FINGERS 10
typedef struct { SDL_FingerID id; int button; } Finger;
static Finger s_fingers[MAX_FINGERS];
static SDL_SpinLock s_finger_lock;

/* ---- Layout-Datei ------------------------------------------------------- */

static void layout_defaults(void) {
    memcpy(s_btn, k_default, sizeof s_btn);
    s_visibility = VIS_AUTO;
    s_opacity = 0.6f;
}

static void layout_load(void) {
    layout_defaults();
    const char *path = SDL_getenv("ITF_TOUCH_LAYOUT");
    if (!path || !*path) return;
    FILE *f = fopen(path, "r");
    if (!f) return;
    char line[256];
    while (fgets(line, sizeof line, f)) {
        char *p = line;
        while (*p == ' ' || *p == '\t') p++;
        if (*p == '#' || *p == '\n' || *p == '\0') continue;
        char key[32] = "", val[32] = "";
        if (sscanf(p, "visibility=%31s", val) == 1) {
            s_visibility = !strcmp(val, "always") ? VIS_ALWAYS
                         : !strcmp(val, "off") ? VIS_OFF : VIS_AUTO;
            continue;
        }
        float o;
        if (sscanf(p, "opacity=%f", &o) == 1) {
            s_opacity = o < 0.1f ? 0.1f : o > 1.0f ? 1.0f : o;
            continue;
        }
        float x, y, size;
        int vis;
        if (sscanf(p, "%31s %f %f %f %d", key, &x, &y, &size, &vis) != 5) continue;
        for (int i = 0; i < BUTTON_COUNT; i++) {
            if (strcmp(key, s_btn[i].id) != 0) continue;
            s_btn[i].x = x < 0.0f ? 0.0f : x > 1.0f ? 1.0f : x;
            s_btn[i].y = y < 0.0f ? 0.0f : y > 1.0f ? 1.0f : y;
            s_btn[i].size = size < 0.02f ? 0.02f : size > 0.3f ? 0.3f : size;
            s_btn[i].visible = vis != 0;
        }
    }
    fclose(f);
}

/* ---- Touch-Ereignisse --------------------------------------------------- */

static float view_aspect(void) {
    const int w = atomic_load(&s_view_w), h = atomic_load(&s_view_h);
    return (w > 0 && h > 0) ? (float)w / (float)h : 1.6f;
}

/* Taste unter dem Punkt (Anteile von Breite/Höhe), großzügig, nächste gewinnt. */
static int hit_button(float nx, float ny) {
    const float aspect = view_aspect();
    int best = -1;
    float best_d = 1e9f;
    for (int i = 0; i < BUTTON_COUNT; i++) {
        const TouchButton *b = &s_btn[i];
        if (!b->visible) continue;
        /* In Höheneinheiten rechnen, damit Kreise rund bleiben. */
        const float dx = (nx - b->x) * aspect, dy = ny - b->y;
        float d;
        if (b->shape == SHAPE_CIRCLE) {
            d = SDL_sqrtf(dx * dx + dy * dy) / b->size;
        } else {
            const float hx = b->shape == SHAPE_PILL ? b->size * 2.0f : b->size;
            const float ax = SDL_fabsf(dx) / hx, ay = SDL_fabsf(dy) / b->size;
            d = ax > ay ? ax : ay;
        }
        if (d < 1.25f && d < best_d) { best_d = d; best = i; }
    }
    return best;
}

static void fingers_update_held(void) {
    unsigned held = 0;
    for (int i = 0; i < MAX_FINGERS; i++) {
        const int b = s_fingers[i].button;
        if (s_fingers[i].id && b >= 0 && s_btn[b].pad_bit != PAD_NONE)
            held |= 1u << s_btn[b].pad_bit;
    }
    atomic_store(&s_held, held);
}

static void finger_set(SDL_FingerID id, int button, int down) {
    SDL_LockSpinlock(&s_finger_lock);
    int slot = -1, free_slot = -1;
    for (int i = 0; i < MAX_FINGERS; i++) {
        if (s_fingers[i].id == id) slot = i;
        else if (!s_fingers[i].id && free_slot < 0) free_slot = i;
    }
    if (down) {
        if (slot < 0) slot = free_slot;
        if (slot >= 0) {
            const int before = s_fingers[slot].id ? s_fingers[slot].button : -1;
            s_fingers[slot].id = id;
            s_fingers[slot].button = button;
            /* Neue Taste unter dem Finger: als Druck merken (auch Wischen
             * von □ nach ○ zählt). */
            if (button >= 0 && button != before) {
                if (s_btn[button].pad_bit != PAD_NONE)
                    atomic_fetch_or(&s_latched, 1u << s_btn[button].pad_bit);
                else if (before < 0)
                    atomic_store(&s_menu_request, 1);
            }
        }
    } else if (slot >= 0) {
        s_fingers[slot].id = 0;
        s_fingers[slot].button = -1;
    }
    fingers_update_held();
    SDL_UnlockSpinlock(&s_finger_lock);
}

static int menu_open(void) {
    return psx_host_ui_capture_active() || psx_runtime_menu_is_open();
}

static bool SDLCALL touch_event_watch(void *userdata, SDL_Event *ev) {
    (void)userdata;
    switch (ev->type) {
    case SDL_EVENT_FINGER_DOWN:
    case SDL_EVENT_FINGER_MOTION: {
        if (s_visibility == VIS_OFF) break;
        /* Offenes Spielmenü (recomp-ui oder Ersatzmenü der Runtime):
         * Berührungen gehören dem Menü, keine Taste und keine
         * Menü-Anforderung auslösen. */
        if (menu_open()) {
            finger_set(ev->tfinger.fingerID, -1, 0);
            break;
        }
        if (ev->type == SDL_EVENT_FINGER_DOWN) atomic_store(&s_shown, 1);
        const int b = hit_button(ev->tfinger.x, ev->tfinger.y);
        finger_set(ev->tfinger.fingerID, b, 1);
        break;
    }
    case SDL_EVENT_FINGER_UP:
    case SDL_EVENT_FINGER_CANCELED:
        finger_set(ev->tfinger.fingerID, -1, 0);
        break;
    case SDL_EVENT_GAMEPAD_BUTTON_DOWN:
        atomic_store(&s_shown, 0);
        break;
    case SDL_EVENT_GAMEPAD_AXIS_MOTION:
        if (ev->gaxis.value > 16000 || ev->gaxis.value < -16000)
            atomic_store(&s_shown, 0);
        break;
    case SDL_EVENT_KEY_DOWN: {
        const SDL_Keycode k = ev->key.key;
        if (k == SDLK_F10 && atomic_load(&s_synth_keys) > 0) break;
        if (k == SDLK_AC_BACK || k == SDLK_VOLUMEUP || k == SDLK_VOLUMEDOWN ||
            k == SDLK_MUTE || k == SDLK_F10) break;
        atomic_store(&s_shown, 0);
        break;
    }
    default:
        break;
    }
    return true; /* nur beobachten, nie verbrauchen */
}

/* Menütaste: F10 öffnet bzw. schließt das Spielmenü (recomp-ui). */
static void send_menu_key(void) {
    if (!atomic_exchange(&s_menu_request, 0)) return;
    atomic_fetch_add(&s_synth_keys, 2);
    SDL_Event e;
    SDL_zero(e);
    e.type = SDL_EVENT_KEY_DOWN;
    e.key.key = SDLK_F10;
    e.key.scancode = SDL_SCANCODE_F10;
    e.key.down = true;
    SDL_PushEvent(&e);
    e.type = SDL_EVENT_KEY_UP;
    e.key.down = false;
    SDL_PushEvent(&e);
    atomic_fetch_sub(&s_synth_keys, 2);
}

/* ---- Pad-Quelle (Hauptthread, einmal pro Frame) ------------------------- */

static int touch_controller_source(PSXModControllerState *state) {
    state->struct_size = sizeof *state;
    state->lx = state->ly = state->rx = state->ry = 128;
    state->analog = 0; /* ITF ignoriert Analog-Pads */
    unsigned pressed = atomic_exchange(&s_latched, 0) | atomic_load(&s_held);
    if (menu_open()) pressed = 0;
    state->buttons = 0xffffu & ~pressed;
    send_menu_key();
    return 1;
}

/* ---- Zeichnen (GL-Thread) ----------------------------------------------- */

/* Eigene GL-Typen und Konstanten: funktioniert mit Desktop-GL und GLES 3,
 * ohne plattformabhängige Header. Alle Funktionen über SDL_GL_GetProcAddress. */
typedef unsigned int GLenum_, GLuint_;
typedef int GLint_, GLsizei_;
typedef unsigned char GLboolean_;
typedef float GLfloat_;
typedef ptrdiff_t GLsizeiptr_;

#define T_GL_TRIANGLE_STRIP 0x0005
#define T_GL_FLOAT 0x1406
#define T_GL_BLEND 0x0BE2
#define T_GL_DEPTH_TEST 0x0B71
#define T_GL_CULL_FACE 0x0B44
#define T_GL_SCISSOR_TEST 0x0C11
#define T_GL_STENCIL_TEST 0x0B90
#define T_GL_SRC_ALPHA 0x0302
#define T_GL_ONE_MINUS_SRC_ALPHA 0x0303
#define T_GL_ONE 1
#define T_GL_FUNC_ADD 0x8006
#define T_GL_VIEWPORT 0x0BA2
#define T_GL_COLOR_WRITEMASK 0x0C23
#define T_GL_CURRENT_PROGRAM 0x8B8D
#define T_GL_VERTEX_ARRAY_BINDING 0x85B5
#define T_GL_ARRAY_BUFFER 0x8892
#define T_GL_ARRAY_BUFFER_BINDING 0x8894
#define T_GL_STATIC_DRAW 0x88E4
#define T_GL_BLEND_SRC_RGB 0x80C9
#define T_GL_BLEND_DST_RGB 0x80C8
#define T_GL_BLEND_SRC_ALPHA 0x80CB
#define T_GL_BLEND_DST_ALPHA 0x80CA
#define T_GL_BLEND_EQUATION_RGB 0x8009
#define T_GL_BLEND_EQUATION_ALPHA 0x883D
#define T_GL_VERTEX_SHADER 0x8B31
#define T_GL_FRAGMENT_SHADER 0x8B30
#define T_GL_COMPILE_STATUS 0x8B81
#define T_GL_LINK_STATUS 0x8B82
#define T_GL_VERSION 0x1F02

static struct {
    int tried, ok, es;
    GLuint_ prog, vao, vbo;
    GLint_ u_view, u_rect, u_shape, u_icon, u_alpha, u_pressed, u_color;
    const unsigned char *(APIENTRY *GetString)(GLenum_);
    void (APIENTRY *GetIntegerv)(GLenum_, GLint_ *);
    GLboolean_ (APIENTRY *IsEnabled)(GLenum_);
    void (APIENTRY *Enable)(GLenum_);
    void (APIENTRY *Disable)(GLenum_);
    void (APIENTRY *BlendFuncSeparate)(GLenum_, GLenum_, GLenum_, GLenum_);
    void (APIENTRY *BlendEquationSeparate)(GLenum_, GLenum_);
    void (APIENTRY *Viewport)(GLint_, GLint_, GLsizei_, GLsizei_);
    void (APIENTRY *ColorMask)(GLboolean_, GLboolean_, GLboolean_, GLboolean_);
    GLuint_ (APIENTRY *CreateShader)(GLenum_);
    void (APIENTRY *ShaderSource)(GLuint_, GLsizei_, const char *const *, const GLint_ *);
    void (APIENTRY *CompileShader)(GLuint_);
    void (APIENTRY *GetShaderiv)(GLuint_, GLenum_, GLint_ *);
    void (APIENTRY *GetShaderInfoLog)(GLuint_, GLsizei_, GLsizei_ *, char *);
    void (APIENTRY *DeleteShader)(GLuint_);
    GLuint_ (APIENTRY *CreateProgram)(void);
    void (APIENTRY *AttachShader)(GLuint_, GLuint_);
    void (APIENTRY *BindAttribLocation)(GLuint_, GLuint_, const char *);
    void (APIENTRY *LinkProgram)(GLuint_);
    void (APIENTRY *GetProgramiv)(GLuint_, GLenum_, GLint_ *);
    void (APIENTRY *UseProgram)(GLuint_);
    GLint_ (APIENTRY *GetUniformLocation)(GLuint_, const char *);
    void (APIENTRY *Uniform1i)(GLint_, GLint_);
    void (APIENTRY *Uniform1f)(GLint_, GLfloat_);
    void (APIENTRY *Uniform2f)(GLint_, GLfloat_, GLfloat_);
    void (APIENTRY *Uniform3f)(GLint_, GLfloat_, GLfloat_, GLfloat_);
    void (APIENTRY *Uniform4f)(GLint_, GLfloat_, GLfloat_, GLfloat_, GLfloat_);
    void (APIENTRY *GenVertexArrays)(GLsizei_, GLuint_ *);
    void (APIENTRY *BindVertexArray)(GLuint_);
    void (APIENTRY *GenBuffers)(GLsizei_, GLuint_ *);
    void (APIENTRY *BindBuffer)(GLenum_, GLuint_);
    void (APIENTRY *BufferData)(GLenum_, GLsizeiptr_, const void *, GLenum_);
    void (APIENTRY *VertexAttribPointer)(GLuint_, GLint_, GLenum_, GLboolean_, GLsizei_, const void *);
    void (APIENTRY *EnableVertexAttribArray)(GLuint_);
    void (APIENTRY *DrawArrays)(GLenum_, GLint_, GLsizei_);
} gl;

static const char *k_vs =
    "in vec2 a_pos;\n"
    "uniform vec2 u_view;  /* Fenster in Pixeln */\n"
    "uniform vec4 u_rect;  /* Mitte (Pixel, y nach unten), halbe Größe */\n"
    "out vec2 v_p;         /* Pixel relativ zur Mitte, y nach oben */\n"
    "void main(){\n"
    "  vec2 px = u_rect.xy + a_pos * (u_rect.zw + 2.0);\n"
    "  v_p = vec2(px.x - u_rect.x, u_rect.y - px.y);\n"
    "  gl_Position = vec4(px.x / u_view.x * 2.0 - 1.0, 1.0 - px.y / u_view.y * 2.0, 0.0, 1.0);\n"
    "}\n";

static const char *k_fs =
    "in vec2 v_p;\n"
    "out vec4 frag;\n"
    "uniform vec4 u_rect;\n"
    "uniform int u_shape, u_icon, u_pressed;\n"
    "uniform float u_alpha;\n"
    "uniform vec3 u_color;\n"
    "float sd_box(vec2 p, vec2 b, float r){ vec2 q = abs(p) - b + r;\n"
    "  return length(max(q, 0.0)) + min(max(q.x, q.y), 0.0) - r; }\n"
    "float sd_seg(vec2 p, vec2 a, vec2 b){ vec2 pa = p - a, ba = b - a;\n"
    "  float h = clamp(dot(pa, ba) / dot(ba, ba), 0.0, 1.0); return length(pa - ba * h); }\n"
    "float sd_tri(vec2 p, float r){ const float k = 1.7320508; p.x = abs(p.x) - r; p.y = p.y + r / k;\n"
    "  if (p.x + k * p.y > 0.0) p = vec2(p.x - k * p.y, -k * p.x - p.y) / 2.0;\n"
    "  p.x -= clamp(p.x, -2.0 * r, 0.0); return -length(p) * sign(p.y); }\n"
    "vec2 rot(vec2 p, int dir){ /* 0 hoch, 1 runter, 2 links, 3 rechts */\n"
    "  if (dir == 1) return vec2(p.x, -p.y); if (dir == 2) return vec2(p.y, -p.x);\n"
    "  if (dir == 3) return vec2(-p.y, p.x); return p; }\n"
    "void main(){\n"
    "  vec2 h = u_rect.zw; float s = min(h.x, h.y);\n"
    "  float d = u_shape == 0 ? length(v_p) - s\n"
    "          : sd_box(v_p, h, u_shape == 2 ? h.y : s * 0.3);\n"
    "  float fill = clamp(0.5 - d, 0.0, 1.0);\n"
    "  float ring = clamp(1.5 - abs(d + 1.0), 0.0, 1.0);\n"
    "  float w = max(1.5, s * 0.09);\n"
    "  float ic;\n"
    "  float q = s * (u_shape == 0 ? 0.42 : 0.5);\n"
    "  if (u_icon == 0) ic = abs(sd_box(v_p, vec2(q * 0.8), 0.0)) - w * 0.5;\n"
    "  else if (u_icon == 1) ic = abs(length(v_p) - q * 0.85) - w * 0.5;\n"
    "  else if (u_icon == 2) ic = min(sd_seg(v_p, vec2(-q, -q) * 0.8, vec2(q, q) * 0.8),\n"
    "                                sd_seg(v_p, vec2(-q, q) * 0.8, vec2(q, -q) * 0.8)) - w * 0.5;\n"
    "  else if (u_icon == 3) ic = abs(sd_tri(v_p + vec2(0.0, q * 0.12), q * 0.85)) - w * 0.5;\n"
    "  else if (u_icon <= 7) ic = sd_tri(rot(v_p, u_icon - 4), q * 0.55);\n"
    "  else if (u_icon == 8) ic = sd_tri(rot(v_p, 3), q * 0.5);\n"
    "  else if (u_icon == 9) ic = sd_box(v_p, vec2(q * 0.55, q * 0.25), q * 0.1);\n"
    "  else { vec2 bar = vec2(q * 0.7, w * 0.5);\n"
    "    ic = min(sd_box(v_p, bar, w * 0.3), min(sd_box(v_p - vec2(0.0, q * 0.45), bar, w * 0.3),\n"
    "                                         sd_box(v_p + vec2(0.0, q * 0.45), bar, w * 0.3))); }\n"
    "  float icon = clamp(0.5 - ic, 0.0, 1.0);\n"
    "  vec3 base = u_pressed != 0 ? vec3(0.45) : vec3(0.08);\n"
    "  float a_fill = (u_pressed != 0 ? 0.75 : 0.45) * fill;\n"
    "  vec3 col = mix(base, vec3(1.0), ring * 0.8);\n"
    "  col = mix(col, u_color, icon);\n"
    "  float a = max(max(a_fill, ring * 0.8 * fill), icon * fill);\n"
    "  frag = vec4(col, a * u_alpha);\n"
    "}\n";

static GLuint_ gl_compile(GLenum_ type, const char *body) {
    const char *head = gl.es ? "#version 300 es\nprecision highp float;\nprecision highp int;\n"
                             : "#version 330\n";
    const char *src[2] = {head, body};
    GLuint_ sh = gl.CreateShader(type);
    gl.ShaderSource(sh, 2, src, NULL);
    gl.CompileShader(sh);
    GLint_ ok = 0;
    gl.GetShaderiv(sh, T_GL_COMPILE_STATUS, &ok);
    if (!ok) {
        char log[512] = "";
        gl.GetShaderInfoLog(sh, sizeof log, NULL, log);
        SDL_Log("itf_touch: Shader-Fehler: %s", log);
        gl.DeleteShader(sh);
        return 0;
    }
    return sh;
}

#define GL_LOAD(name) \
    (*(void **)&gl.name = SDL_GL_GetProcAddress("gl" #name)) != NULL

static int gl_setup(void) {
    if (gl.tried) return gl.ok;
    gl.tried = 1;
    if (!(GL_LOAD(GetString) && GL_LOAD(GetIntegerv) && GL_LOAD(IsEnabled) &&
          GL_LOAD(Enable) && GL_LOAD(Disable) && GL_LOAD(BlendFuncSeparate) &&
          GL_LOAD(BlendEquationSeparate) && GL_LOAD(Viewport) && GL_LOAD(ColorMask) &&
          GL_LOAD(CreateShader) && GL_LOAD(ShaderSource) && GL_LOAD(CompileShader) &&
          GL_LOAD(GetShaderiv) && GL_LOAD(GetShaderInfoLog) && GL_LOAD(DeleteShader) &&
          GL_LOAD(CreateProgram) && GL_LOAD(AttachShader) && GL_LOAD(BindAttribLocation) &&
          GL_LOAD(LinkProgram) && GL_LOAD(GetProgramiv) && GL_LOAD(UseProgram) &&
          GL_LOAD(GetUniformLocation) && GL_LOAD(Uniform1i) && GL_LOAD(Uniform1f) &&
          GL_LOAD(Uniform2f) && GL_LOAD(Uniform3f) && GL_LOAD(Uniform4f) &&
          GL_LOAD(GenVertexArrays) && GL_LOAD(BindVertexArray) && GL_LOAD(GenBuffers) &&
          GL_LOAD(BindBuffer) && GL_LOAD(BufferData) && GL_LOAD(VertexAttribPointer) &&
          GL_LOAD(EnableVertexAttribArray) && GL_LOAD(DrawArrays))) {
        SDL_Log("itf_touch: GL-Funktionen fehlen, keine Touch-Tasten");
        return 0;
    }
    const char *ver = (const char *)gl.GetString(T_GL_VERSION);
    gl.es = ver && strncmp(ver, "OpenGL ES", 9) == 0;
    GLuint_ vs = gl_compile(T_GL_VERTEX_SHADER, k_vs);
    GLuint_ fs = gl_compile(T_GL_FRAGMENT_SHADER, k_fs);
    if (!vs || !fs) return 0;
    gl.prog = gl.CreateProgram();
    gl.AttachShader(gl.prog, vs);
    gl.AttachShader(gl.prog, fs);
    gl.BindAttribLocation(gl.prog, 0, "a_pos");
    gl.LinkProgram(gl.prog);
    gl.DeleteShader(vs);
    gl.DeleteShader(fs);
    GLint_ ok = 0;
    gl.GetProgramiv(gl.prog, T_GL_LINK_STATUS, &ok);
    if (!ok) { SDL_Log("itf_touch: Shader-Programm nicht gelinkt"); return 0; }
    gl.u_view = gl.GetUniformLocation(gl.prog, "u_view");
    gl.u_rect = gl.GetUniformLocation(gl.prog, "u_rect");
    gl.u_shape = gl.GetUniformLocation(gl.prog, "u_shape");
    gl.u_icon = gl.GetUniformLocation(gl.prog, "u_icon");
    gl.u_alpha = gl.GetUniformLocation(gl.prog, "u_alpha");
    gl.u_pressed = gl.GetUniformLocation(gl.prog, "u_pressed");
    gl.u_color = gl.GetUniformLocation(gl.prog, "u_color");

    GLint_ old_vao = 0, old_buf = 0;
    gl.GetIntegerv(T_GL_VERTEX_ARRAY_BINDING, &old_vao);
    gl.GetIntegerv(T_GL_ARRAY_BUFFER_BINDING, &old_buf);
    static const float quad[8] = {-1, -1, 1, -1, -1, 1, 1, 1};
    gl.GenVertexArrays(1, &gl.vao);
    gl.GenBuffers(1, &gl.vbo);
    gl.BindVertexArray(gl.vao);
    gl.BindBuffer(T_GL_ARRAY_BUFFER, gl.vbo);
    gl.BufferData(T_GL_ARRAY_BUFFER, sizeof quad, quad, T_GL_STATIC_DRAW);
    gl.VertexAttribPointer(0, 2, T_GL_FLOAT, 0, 0, NULL);
    gl.EnableVertexAttribArray(0);
    gl.BindVertexArray((GLuint_)old_vao);
    gl.BindBuffer(T_GL_ARRAY_BUFFER, (GLuint_)old_buf);
    gl.ok = 1;
    return 1;
}

static void icon_color(int icon, float *r, float *g, float *b) {
    switch (icon) {
    case ICON_SQUARE:   *r = 0.98f; *g = 0.55f; *b = 0.85f; break;
    case ICON_CIRCLE:   *r = 1.00f; *g = 0.40f; *b = 0.40f; break;
    case ICON_CROSS:    *r = 0.50f; *g = 0.65f; *b = 1.00f; break;
    case ICON_TRIANGLE: *r = 0.30f; *g = 0.90f; *b = 0.65f; break;
    default:            *r = 0.95f; *g = 0.95f; *b = 0.95f; break;
    }
}

static void gl_cap(GLenum_ cap, GLboolean_ on) {
    if (on) gl.Enable(cap); else gl.Disable(cap);
}

static void touch_hud_draw(int width, int height, void *ctx) {
    (void)ctx;
    if (width <= 0 || height <= 0) return;
    atomic_store(&s_view_w, width);
    atomic_store(&s_view_h, height);
    send_menu_key();
    if (s_visibility == VIS_OFF) return;
    if (menu_open()) return; /* das Ersatzmenü liegt unter dem HUD */
    if (s_visibility == VIS_AUTO && !atomic_load(&s_shown)) return;
    if (!gl_setup()) return;

    /* Zustand sichern (der Renderer erwartet ihn unverändert zurück). */
    GLint_ prog, vao, buf, vp[4], src_rgb, dst_rgb, src_a, dst_a, eq_rgb, eq_a, mask[4];
    gl.GetIntegerv(T_GL_CURRENT_PROGRAM, &prog);
    gl.GetIntegerv(T_GL_VERTEX_ARRAY_BINDING, &vao);
    gl.GetIntegerv(T_GL_ARRAY_BUFFER_BINDING, &buf);
    gl.GetIntegerv(T_GL_VIEWPORT, vp);
    gl.GetIntegerv(T_GL_BLEND_SRC_RGB, &src_rgb);
    gl.GetIntegerv(T_GL_BLEND_DST_RGB, &dst_rgb);
    gl.GetIntegerv(T_GL_BLEND_SRC_ALPHA, &src_a);
    gl.GetIntegerv(T_GL_BLEND_DST_ALPHA, &dst_a);
    gl.GetIntegerv(T_GL_BLEND_EQUATION_RGB, &eq_rgb);
    gl.GetIntegerv(T_GL_BLEND_EQUATION_ALPHA, &eq_a);
    gl.GetIntegerv(T_GL_COLOR_WRITEMASK, mask);
    const GLboolean_ blend = gl.IsEnabled(T_GL_BLEND);
    const GLboolean_ depth = gl.IsEnabled(T_GL_DEPTH_TEST);
    const GLboolean_ cull = gl.IsEnabled(T_GL_CULL_FACE);
    const GLboolean_ scissor = gl.IsEnabled(T_GL_SCISSOR_TEST);
    const GLboolean_ stencil = gl.IsEnabled(T_GL_STENCIL_TEST);

    gl.Viewport(0, 0, width, height);
    gl.Enable(T_GL_BLEND);
    gl.BlendFuncSeparate(T_GL_SRC_ALPHA, T_GL_ONE_MINUS_SRC_ALPHA, T_GL_ONE, T_GL_ONE_MINUS_SRC_ALPHA);
    gl.BlendEquationSeparate(T_GL_FUNC_ADD, T_GL_FUNC_ADD);
    gl.Disable(T_GL_DEPTH_TEST);
    gl.Disable(T_GL_CULL_FACE);
    gl.Disable(T_GL_SCISSOR_TEST);
    gl.Disable(T_GL_STENCIL_TEST);
    gl.ColorMask(1, 1, 1, 1);
    gl.UseProgram(gl.prog);
    gl.BindVertexArray(gl.vao);
    gl.Uniform2f(gl.u_view, (float)width, (float)height);
    gl.Uniform1f(gl.u_alpha, s_opacity);

    const unsigned held = atomic_load(&s_held);
    for (int i = 0; i < BUTTON_COUNT; i++) {
        const TouchButton *b = &s_btn[i];
        if (!b->visible) continue;
        const float r = b->size * (float)height;
        const float hx = b->shape == SHAPE_PILL ? r * 2.0f : r;
        const int pressed = b->pad_bit != PAD_NONE && (held & (1u << b->pad_bit));
        float cr, cg, cb;
        icon_color(b->icon, &cr, &cg, &cb);
        gl.Uniform4f(gl.u_rect, b->x * (float)width, b->y * (float)height, hx, r);
        gl.Uniform1i(gl.u_shape, b->shape);
        gl.Uniform1i(gl.u_icon, b->icon);
        gl.Uniform1i(gl.u_pressed, pressed);
        gl.Uniform3f(gl.u_color, cr, cg, cb);
        gl.DrawArrays(T_GL_TRIANGLE_STRIP, 0, 4);
    }

    gl.BindVertexArray((GLuint_)vao);
    gl.BindBuffer(T_GL_ARRAY_BUFFER, (GLuint_)buf);
    gl.UseProgram((GLuint_)prog);
    gl.Viewport(vp[0], vp[1], vp[2], vp[3]);
    gl.BlendFuncSeparate((GLenum_)src_rgb, (GLenum_)dst_rgb, (GLenum_)src_a, (GLenum_)dst_a);
    gl.BlendEquationSeparate((GLenum_)eq_rgb, (GLenum_)eq_a);
    gl.ColorMask((GLboolean_)mask[0], (GLboolean_)mask[1], (GLboolean_)mask[2], (GLboolean_)mask[3]);
    gl_cap(T_GL_BLEND, blend);
    gl_cap(T_GL_DEPTH_TEST, depth);
    gl_cap(T_GL_CULL_FACE, cull);
    gl_cap(T_GL_SCISSOR_TEST, scissor);
    gl_cap(T_GL_STENCIL_TEST, stencil);
}

/* ---- Aktivierung -------------------------------------------------------- */

static int touch_wanted(void) {
#if defined(__ANDROID__)
    return 1;
#else
    const char *e = SDL_getenv("ITF_TOUCH");
    return e && e[0] == '1';
#endif
}

static void touch_activate(void) {
    if (!touch_wanted() || psx_capture_requested()) return;
    layout_load();
    static int watch_added = 0;
    if (!watch_added) watch_added = SDL_AddEventWatch(touch_event_watch, NULL);
    atomic_store(&s_shown, s_visibility == VIS_ALWAYS);
    atomic_store(&s_latched, 0);
    if (s_visibility != VIS_OFF) psx_mod_set_controller_source(0, touch_controller_source);
    /* Die Menütaste braucht das HUD auch bei „aus“ nicht; dann nichts zeichnen. */
    if (s_visibility != VIS_OFF) psx_host_set_hud_draw_cb(touch_hud_draw, NULL);
    SDL_Log("itf_touch: aktiv (Sichtbarkeit %s, Deckkraft %.2f)",
            s_visibility == VIS_ALWAYS ? "immer" : s_visibility == VIS_OFF ? "aus" : "automatisch",
            (double)s_opacity);
}

PSX_MOD_CONSTRUCTOR(itf_register_touch_plugin) {
    (void)psx_mod_register_activation_plugin("itf.touch", touch_activate);
}
