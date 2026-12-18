// Bed Plates - Raven B4's panel above every bed with the blocks that cover it, plus its bed box and beam.
//
// Raven has these in its BedESP module (the panel is the "Covering blocks" setting). Settings and defaults follow it,
// except that the panel is on from the start. targethud/RavenBedPlates.java finds the beds and draws.
//
// Callbacks (descriptor slots +0x48 / +0x98 / +0xa8):
//   on_tick          every tick: send the settings, look for beds
//   on_toggle        switched off: forget the beds
//   on_render_world  every frame: draw
#include "slinky/engine.h"
#include "slinky/jids.h"
#include "slinky/myau_style.h"

extern "C" void slinky_logf(const char *fmt, ...);

struct Toggle { void *reserved[2]; const char *label; unsigned char value, saved, padding[6]; };
struct Slider { void *reserved[2]; const char *label, *format; float step, scale, min, max, value, saved; };
struct Choice { void *reserved[3]; const char *label; unsigned count, padding; const char **names; unsigned value, saved; unsigned char optional, tail[7]; };
struct Vec3 { double x, y, z; };
struct RenderWorld { char padding_00[8]; Vec3 cam; Ctx *ctx; float partial; };
struct Toggled { char padding_00[8]; Ctx *ctx; void *module; unsigned char on; };
struct Slot { void (*handler)(void *); void *reserved; };
struct Descriptor {
    const char *name, *description;
    unsigned category;
    unsigned char enabled, padding[3];
    unsigned flags, key;
    char reserved[0x28];
    Slot events[27];
    void (*gui)(void *, void *);
    void (*settings)(void *);
    void (*suffix)(char *);
};
static_assert(sizeof(Descriptor) == 0x210, "module descriptor");

// ---- settings ----
static const char *theme_names[] = {"Default", "Rainbow", "Aurora", "Cherry", "Cotton candy", "Flare", "Flower", "Forest",
                                    "Frost", "Gold", "Grayscale", "Inferno", "Royal", "Sandstorm", "Sky", "Vine"};
static Choice theme = {{}, "Theme", 16, 0, theme_names, 0, 0, 0, {}};
static Slider scale = {{}, "Covering blocks", "%.2fx", .05f, 1, .5f, 2, 1, 1};
static Slider range = {{}, "Range", "%.0f", 4, 1, 4, 200, 80, 80};
static Slider rate = {{}, "Rate", "%.1f seconds", .2f, 1, .2f, 5, .4f, .4f};
static Toggle tools_only = {{}, "Show tools only", 0, 0, {}};
static Toggle box = {{}, "Render bed", 1, 1, {}}, full_block = {{}, "Render full block", 0, 0, {}};
static Toggle beam = {{}, "Draw beam", 0, 0, {}};
static Toggle first_only = {{}, "Only render first bed", 0, 0, {}};

static void gui(void *gui, void *window) {
    W_slider(window, gui, &scale);
    W_bool(window, gui, &tools_only);
    W_bool(window, gui, &box);
    W_enumw(window, gui, &theme);
    W_bool(window, gui, &full_block);
    W_bool(window, gui, &beam);
    W_slider(window, gui, &range);
    W_slider(window, gui, &rate);
    W_bool(window, gui, &first_only);
}
static void settings(void *visitor) {
    R_num(visitor, "covering_blocks", &scale);
    R_bool(visitor, "show_tools_only", &tools_only);
    R_bool(visitor, "render_bed", &box);
    R_enum(visitor, "theme", &theme);
    R_bool(visitor, "render_full_block", &full_block);
    R_bool(visitor, "draw_beam", &beam);
    R_num(visitor, "range", &range);
    R_num(visitor, "rate", &rate);
    R_bool(visitor, "only_render_first_bed", &first_only);
}

// ---- Java side ----
enum { BOX = 1, FULL_BLOCK = 2, BEAM = 4, FIRST_ONLY = 8, TOOLS = 16 };   // RavenBedPlates.java
enum { MAX_FAILURES = 60 };
static jclass plates;
static jmethodID plates_tick, plates_render, plates_clear;
static unsigned tick_failures, render_failures;   // in a row; switching the module on tries again
static bool tick_logged, render_logged;

extern "C" void bed_plates_attach(JNIEnv *env, jclass type) {
    plates_tick = (*env)->GetStaticMethodID(env, type, "tick", "(Ljava/lang/Object;IIIFF)Ljava/lang/String;");
    if (plates_tick) plates_render = (*env)->GetStaticMethodID(env, type, "render", "(Ljava/lang/Object;DDD)Ljava/lang/String;");
    if (plates_tick && plates_render) plates_clear = (*env)->GetStaticMethodID(env, type, "clear", "()V");
    if ((*env)->ExceptionCheck(env)) {
        hud_log_exception(env, "bed plates");
        return;
    }
    tick_failures = render_failures = 0;
    tick_logged = render_logged = false;
    plates = (jclass)(*env)->NewGlobalRef(env, type);
    slinky_logf("bed plates: renderer ready");
}
extern "C" void bed_plates_detach(JNIEnv *env) {
    if (plates) (*env)->DeleteGlobalRef(env, plates);
    plates = nullptr;
}

static void on_tick(void *event) {
    Ctx *ctx = ((Hook *)event)->ctx;
    JNIEnv *env = ((Jvm *)ctx->jvm)->env;
    if (!plates || tick_failures >= MAX_FAILURES || (*env)->ExceptionCheck(env)) return;
    int flags = (box.value ? BOX : 0) | (full_block.value ? FULL_BLOCK : 0) | (beam.value ? BEAM : 0)
              | (first_only.value ? FIRST_ONLY : 0) | (tools_only.value ? TOOLS : 0);
    jstring error = (jstring)(*env)->CallStaticObjectMethod(env, plates, plates_tick, (jobject)ctx->minecraft, flags, (int)theme.value,
                                                            (int)range.value, rate.value, scale.value);
    tick_failures = hud_call_succeeded(env, error, "bed plates", &tick_logged) ? 0 : tick_failures + 1;
}
static void on_render_world(void *event) {
    RenderWorld *e = (RenderWorld *)event;
    JNIEnv *env = ((Jvm *)e->ctx->jvm)->env;
    if (!plates || tick_failures >= MAX_FAILURES || render_failures >= MAX_FAILURES || (*env)->ExceptionCheck(env)) return;
    jstring error = (jstring)(*env)->CallStaticObjectMethod(env, plates, plates_render, (jobject)e->ctx->minecraft, e->cam.x, e->cam.y, e->cam.z);
    render_failures = hud_call_succeeded(env, error, "bed plates", &render_logged) ? 0 : render_failures + 1;
}
static Descriptor descriptor = {"Bed Plates", "Shows the blocks covering each bed", 2, 0, {}, 0, 0, {}, {}, gui, settings, nullptr};
static void on_toggle(void *event) {
    Toggled *e = (Toggled *)event;
    if (e->module != &descriptor || !plates) return;
    tick_failures = render_failures = 0;
    JNIEnv *env = ((Jvm *)e->ctx->jvm)->env;
    if ((*env)->ExceptionCheck(env)) return;
    (*env)->CallStaticVoidMethod(env, plates, plates_clear);
    if ((*env)->ExceptionCheck(env)) (*env)->ExceptionClear(env);
}
extern "C" void *bed_plates_descriptor() {
    descriptor.events[0].handler = on_tick;
    descriptor.events[5].handler = on_toggle;
    descriptor.events[6].handler = on_render_world;
    return &descriptor;
}
