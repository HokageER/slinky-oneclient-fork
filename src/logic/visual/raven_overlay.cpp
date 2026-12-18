// Raven style of Mod Overlay: settings, and the calls into targethud/RavenHud.java, which draws the list.
//
// Settings and defaults follow Raven B4's HUD module (OpenB4). Its "Edit position" screen is replaced by dragging the
// list while the chat is open, plus two offset sliders. The Style choice itself is in myau_style.cpp.
#include "slinky/engine.h"
#include "slinky/jids.h"
#include "slinky/myau_style.h"
#include "raven_overlay.h"

struct Toggle { void *reserved[2]; const char *label; unsigned char value, saved, padding[6]; };
struct Slider { void *reserved[2]; const char *label, *format; float step, scale, min, max, value, saved; };
struct Choice { void *reserved[3]; const char *label; unsigned count, padding; const char **names; unsigned value, saved; unsigned char optional, tail[7]; };

extern "C" void slinky_logf(const char *fmt, ...);
FN(void, set_profile_dirty, (unsigned char v));

static const char *outline_names[] = {"None", "Full", "Left", "Bottom left", "Right", "Bottom right"};
static const char *theme_names[] = {"Default", "Rainbow", "Aurora", "Cherry", "Cotton candy", "Flare", "Flower", "Forest",
                                    "Frost", "Gold", "Grayscale", "Inferno", "Royal", "Sandstorm", "Sky", "Vine"};
static Choice outline = {{}, "Outline", 6, 0, outline_names, 2, 2, 0, {}};
static Choice theme = {{}, "Theme", 16, 0, theme_names, 0, 0, 0, {}};
static Slider size = {{}, "Scale", "%.2fx", .02f, 1, .5f, 2, 1, 1};
static Slider offset_x = {{}, "Offset X", "%.0f", 1, 1, 0, 2000, 5, 5};
static Slider offset_y = {{}, "Offset Y", "%.0f", 1, 1, 0, 1200, 70, 70};
static Toggle edit_position = {{}, "Edit position (open chat and drag)", 0, 0, {}};
static Toggle align_right = {{}, "Align right", 0, 0, {}}, alphabetical = {{}, "Alphabetical sort", 0, 0, {}};
static Toggle animate = {{}, "Animate", 1, 1, {}}, draw_background = {{}, "Draw background", 1, 1, {}};
static Toggle lowercase = {{}, "Lowercase", 0, 0, {}}, show_info = {{}, "Show module info", 1, 1, {}};

extern "C" void raven_overlay_gui(void *gui, void *window) {
    W_label(gui, window, "Customization");
    W_enumw(window, gui, &outline);
    W_slider(window, gui, &size);
    W_enumw(window, gui, &theme);
    W_bool(window, gui, &edit_position);
    W_slider(window, gui, &offset_x);
    W_slider(window, gui, &offset_y);
    W_bool(window, gui, &align_right);
    W_bool(window, gui, &alphabetical);
    W_bool(window, gui, &animate);
    W_bool(window, gui, &draw_background);
    W_bool(window, gui, &lowercase);
    W_bool(window, gui, &show_info);
}
extern "C" void raven_overlay_register(void *visitor) {
    R_enum(visitor, "raven_outline", &outline);
    R_num(visitor, "raven_scale", &size);
    R_enum(visitor, "raven_theme", &theme);
    R_bool(visitor, "raven_edit_position", &edit_position);
    R_num(visitor, "raven_offset_x", &offset_x);
    R_num(visitor, "raven_offset_y", &offset_y);
    R_bool(visitor, "raven_align_right", &align_right);
    R_bool(visitor, "raven_alphabetical_sort", &alphabetical);
    R_bool(visitor, "raven_animate", &animate);
    R_bool(visitor, "raven_draw_background", &draw_background);
    R_bool(visitor, "raven_lowercase", &lowercase);
    R_bool(visitor, "raven_show_module_info", &show_info);
}

// ---- Java side ----
enum { ALIGN_RIGHT = 1, ALPHABETICAL = 2, ANIMATE = 4, BACKGROUND = 8, LOWERCASE = 16, INFO = 32, EDIT = 64 };   // RavenHud.java
enum { MAX_FAILURES = 60, NOT_DRAGGED = -0x7fffffff - 1 };
static jclass hud;
static jmethodID hud_configure, hud_modules, hud_render, hud_dragged, hud_clear;
static unsigned failures;          // consecutive frames that failed
static bool configured, listed, drawing, logged;
static float sent[6];
static char sent_list[4096];
static double listed_at;

extern "C" void raven_overlay_attach(JNIEnv *env, jclass type) {
    struct { jmethodID *id; const char *name, *signature; } methods[] = {
        {&hud_configure, "configure", "(IIIIIF)V"}, {&hud_modules, "modules", "(Ljava/lang/String;)V"},
        {&hud_render, "render", "(Ljava/lang/Object;)Ljava/lang/String;"}, {&hud_dragged, "dragged", "()I"}, {&hud_clear, "clear", "()V"}};
    for (auto &method : methods) {
        *method.id = (*env)->GetStaticMethodID(env, type, method.name, method.signature);
        if (*method.id) continue;
        hud_log_exception(env, "raven");
        slinky_logf("raven: list renderer unavailable, Mod Overlay keeps the Default style");
        return;
    }
    failures = 0;
    configured = listed = drawing = logged = false;
    hud = (jclass)(*env)->NewGlobalRef(env, type);
    slinky_logf("raven: list renderer ready");
}
extern "C" void raven_overlay_detach(JNIEnv *env) {
    if (hud) (*env)->DeleteGlobalRef(env, hud);
    hud = nullptr;
}
extern "C" bool raven_overlay_ready() { return hud && failures < MAX_FAILURES; }

extern "C" void raven_overlay_stop(JNIEnv *env) {
    if (!hud || !drawing) return;
    drawing = listed = false;
    (*env)->CallStaticVoidMethod(env, hud, hud_clear);
    if ((*env)->ExceptionCheck(env)) (*env)->ExceptionClear(env);
}
extern "C" void raven_overlay_frame(JNIEnv *env, jobject minecraft, double now) {
    drawing = true;
    int flags = (align_right.value ? ALIGN_RIGHT : 0) | (alphabetical.value ? ALPHABETICAL : 0) | (animate.value ? ANIMATE : 0)
              | (draw_background.value ? BACKGROUND : 0) | (lowercase.value ? LOWERCASE : 0) | (show_info.value ? INFO : 0) | (edit_position.value ? EDIT : 0);
    float values[6] = {(float)flags, (float)outline.value, (float)theme.value, offset_x.value, offset_y.value, size.value};
    bool changed = !configured;
    for (int i = 0; i < 6; i++) changed |= values[i] != sent[i];
    if (changed) {
        (*env)->CallStaticVoidMethod(env, hud, hud_configure, flags, (int)outline.value, (int)theme.value, (int)offset_x.value, (int)offset_y.value, size.value);
        if (!(*env)->ExceptionCheck(env)) {
            for (int i = 0; i < 6; i++) sent[i] = values[i];
            configured = true;
        }
    }
    if (!(*env)->ExceptionCheck(env) && (!listed || now - listed_at >= 0.05)) {      // once per game tick
        listed_at = now;
        static char list[sizeof sent_list];
        unsigned n = overlay_module_list(list, sizeof list, 0), same = 0;
        while (list[same] && list[same] == sent_list[same]) same++;
        jstring text = listed && list[same] == sent_list[same] ? nullptr : (*env)->NewStringUTF(env, list);
        if (text) {
            (*env)->CallStaticVoidMethod(env, hud, hud_modules, text);
            (*env)->DeleteLocalRef(env, text);
            __builtin_memcpy(sent_list, list, n + 1);
            listed = true;
        }
    }
    if ((*env)->ExceptionCheck(env)) (*env)->ExceptionClear(env);

    bool drawn = hud_call_succeeded(env, (jstring)(*env)->CallStaticObjectMethod(env, hud, hud_render, minecraft), "raven", &logged);
    failures = drawn ? 0 : failures + 1;
    if (failures == MAX_FAILURES) slinky_logf("raven: list renderer keeps failing, Mod Overlay falls back to the Default style");
    if (!drawn || !edit_position.value) return;
    int position = (*env)->CallStaticIntMethod(env, hud, hud_dragged);
    if ((*env)->ExceptionCheck(env)) {
        (*env)->ExceptionClear(env);
        return;
    }
    if (position == NOT_DRAGGED) return;
    int x = position >> 16, y = position & 0xffff;
    if (x == (int)offset_x.value && y == (int)offset_y.value) return;
    offset_x.value = (float)x;
    offset_y.value = (float)y;
    set_profile_dirty(1);
}
