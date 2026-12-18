// Raven B4 styles of Target HUD: settings, and the calls into targethud/RavenTargetHud.java, which draws them.
//
// Settings and defaults follow Raven's TargetHUD module (OpenB4). Its "Edit position" screen is replaced by dragging
// the HUD while the chat is open, plus two offset sliders.
#include "slinky/engine.h"
#include "slinky/jids.h"
#include "slinky/myau_style.h"
#include "raven_target_hud.h"

struct Toggle { void *reserved[2]; const char *label; unsigned char value, saved, padding[6]; };
struct Slider { void *reserved[2]; const char *label, *format; float step, scale, min, max, value, saved; };
struct Choice { void *reserved[3]; const char *label; unsigned count, padding; const char **names; unsigned value, saved; unsigned char optional, tail[7]; };
struct Vec3 { double x, y, z; };
struct Box { Vec3 min, max; };
struct RenderWorld { char padding_00[8]; Vec3 cam; Ctx *ctx; float partial; };

extern "C" void slinky_logf(const char *fmt, ...);
FN(void, set_profile_dirty, (unsigned char v));
FN(Vec3, java_get_entity_pos_x, (void *jvm, void *entity));
FN(Vec3, java_get_entity_prev_pos_x, (void *jvm, void *entity));
FN(void *, java_get_entity_bounding_box, (void *jvm, void *entity));
FN(Box, java_get_axis_aligned_bb_min_x, (void *jvm, void *bounding_box));
FN(Vec3, vec3_lerp, (Vec3 a, Vec3 b, double t));
FN(Vec3, vec3_sub, (Vec3 a, Vec3 b));

static const char *theme_names[] = {"Default", "Rainbow", "Aurora", "Cherry", "Cotton candy", "Flare", "Flower", "Forest",
                                    "Frost", "Gold", "Grayscale", "Inferno", "Royal", "Sandstorm", "Sky", "Vine"};
static Choice theme = {{}, "Theme", 16, 0, theme_names, 0, 0, 0, {}};
static Slider offset_x = {{}, "Offset X", "%.0f", 1, 1, -1000, 1000, 70, 70};
static Slider offset_y = {{}, "Offset Y", "%.0f", 1, 1, -600, 600, 40, 40};
static Toggle edit_position = {{}, "Edit position (open chat and drag)", 0, 0, {}};
static Toggle render_esp = {{}, "Render ESP", 0, 0, {}}, show_difference = {{}, "Show difference", 0, 0, {}};
static Toggle show_health = {{}, "Show health", 1, 1, {}}, show_win_loss = {{}, "Show win/loss", 1, 1, {}};
static Toggle traditional_colour = {{}, "Traditional health color", 0, 0, {}};

extern "C" void raven_target_hud_gui(void *gui, void *window) {
    W_enumw(window, gui, &theme);
    W_bool(window, gui, &edit_position);
    W_slider(window, gui, &offset_x);
    W_slider(window, gui, &offset_y);
    W_bool(window, gui, &render_esp);
    W_bool(window, gui, &show_difference);
    W_bool(window, gui, &show_health);
    W_bool(window, gui, &show_win_loss);
    W_bool(window, gui, &traditional_colour);
}
extern "C" void raven_target_hud_register(void *visitor) {
    R_enum(visitor, "raven_theme", &theme);
    R_bool(visitor, "raven_edit_position", &edit_position);
    R_num(visitor, "raven_offset_x", &offset_x);
    R_num(visitor, "raven_offset_y", &offset_y);
    R_bool(visitor, "raven_render_esp", &render_esp);
    R_bool(visitor, "raven_show_difference", &show_difference);
    R_bool(visitor, "raven_show_health", &show_health);
    R_bool(visitor, "raven_show_win_loss", &show_win_loss);
    R_bool(visitor, "raven_traditional_health_color", &traditional_colour);
}

// ---- Java side ----
enum { ON = 1, LEGACY = 2, DIFFERENCE = 4, HEALTH = 8, WIN_LOSS = 16, TRADITIONAL = 32, EDIT = 64 };   // RavenTargetHud.java
enum { MAX_FAILURES = 60, NOT_DRAGGED = -0x7fffffff - 1 };
static jclass hud;
static jmethodID hud_configure, hud_attack, hud_render, hud_dragged, hud_target, hud_box;
static unsigned failures;          // consecutive frames that failed
static int sent[4];                // flags, theme, x, y as last sent
static bool configured, logged;

extern "C" void raven_target_hud_attach(JNIEnv *env, jclass type) {
    struct { jmethodID *id; const char *name, *signature; } methods[] = {
        {&hud_configure, "configure", "(IIII)V"}, {&hud_attack, "attackPacket", "(Ljava/lang/Object;)V"},
        {&hud_render, "render", "(Ljava/lang/Object;)Ljava/lang/String;"}, {&hud_dragged, "dragged", "()I"},
        {&hud_target, "target", "()Ljava/lang/Object;"}, {&hud_box, "box", "(FFFFFF)V"}};
    for (auto &method : methods) {
        *method.id = (*env)->GetStaticMethodID(env, type, method.name, method.signature);
        if (*method.id) continue;
        hud_log_exception(env, "raven");
        slinky_logf("raven: target HUD renderer unavailable, Target HUD keeps the Myau style");
        return;
    }
    failures = 0;
    configured = logged = false;
    sent[0] = 0;
    hud = (jclass)(*env)->NewGlobalRef(env, type);
    slinky_logf("raven: target HUD renderer ready");
}
extern "C" void raven_target_hud_detach(JNIEnv *env) {
    if (hud) (*env)->DeleteGlobalRef(env, hud);
    hud = nullptr;
    sent[0] = 0;
}

static void send(JNIEnv *env, int flags) {
    int now[4] = {flags, (int)theme.value, (int)offset_x.value, (int)offset_y.value};
    bool changed = !configured;
    for (int i = 0; i < 4; i++) changed |= now[i] != sent[i];
    if (!changed || (*env)->ExceptionCheck(env)) return;
    (*env)->CallStaticVoidMethod(env, hud, hud_configure, now[0], now[1], now[2], now[3]);
    if ((*env)->ExceptionCheck(env)) {
        hud_log_exception(env, "raven");
        return;
    }
    for (int i = 0; i < 4; i++) sent[i] = now[i];
    configured = true;
}
extern "C" bool raven_target_hud_sync(Jvm *jvm, unsigned style) {
    if (!hud) return false;
    bool active = style != 0 && failures < MAX_FAILURES;
    send(jvm->env, !active ? 0 : ON | (style == 2 ? LEGACY : 0) | (show_difference.value ? DIFFERENCE : 0) | (show_health.value ? HEALTH : 0)
                                  | (show_win_loss.value ? WIN_LOSS : 0) | (traditional_colour.value ? TRADITIONAL : 0) | (edit_position.value ? EDIT : 0));
    return active;
}
extern "C" void raven_target_hud_shutdown(void *event) {
    Ctx *ctx = ((Hook *)event)->ctx;
    if (hud && ctx && ctx->jvm) send(((Jvm *)ctx->jvm)->env, 0);
}

extern "C" void raven_target_hud_packet(JNIEnv *env, jobject packet) {
    if (!hud || !(sent[0] & ON)) return;
    (*env)->CallStaticVoidMethod(env, hud, hud_attack, packet);
    if ((*env)->ExceptionCheck(env)) (*env)->ExceptionClear(env);
}
extern "C" void raven_target_hud_render(Jvm *jvm, jobject minecraft) {
    JNIEnv *env = jvm->env;
    if (!hud || !(sent[0] & ON) || (*env)->ExceptionCheck(env)) return;
    bool drawn = hud_call_succeeded(env, (jstring)(*env)->CallStaticObjectMethod(env, hud, hud_render, minecraft), "raven", &logged);
    failures = drawn ? 0 : failures + 1;
    if (failures == MAX_FAILURES) slinky_logf("raven: target HUD renderer keeps failing, Target HUD falls back to the Myau style");
    if (!drawn || !(sent[0] & EDIT)) return;
    int position = (*env)->CallStaticIntMethod(env, hud, hud_dragged);
    if ((*env)->ExceptionCheck(env)) {
        (*env)->ExceptionClear(env);
        return;
    }
    if (position == NOT_DRAGGED) return;
    int x = position >> 16, y = (short)position;
    if (x == (int)offset_x.value && y == (int)offset_y.value) return;
    offset_x.value = (float)x;
    offset_y.value = (float)y;
    set_profile_dirty(1);
}

extern "C" void raven_target_hud_render_world(void *event) {
    if (!hud || !(sent[0] & ON) || !render_esp.value) return;
    RenderWorld *e = (RenderWorld *)event;
    void *jvm = e->ctx->jvm;
    JNIEnv *env = ((Jvm *)jvm)->env;
    if ((*env)->ExceptionCheck(env)) return;
    jobject entity = (*env)->CallStaticObjectMethod(env, hud, hud_target);
    if (!(*env)->ExceptionCheck(env) && entity) {
        void *bounds = java_get_entity_bounding_box(jvm, entity);
        if (bounds) {
            Vec3 pos = java_get_entity_pos_x(jvm, entity);
            Vec3 shift = vec3_sub(vec3_sub(vec3_lerp(java_get_entity_prev_pos_x(jvm, entity), pos, e->partial), e->cam), pos);
            Box b = java_get_axis_aligned_bb_min_x(jvm, bounds);
            const double grow = 0.1;
            (*env)->CallStaticVoidMethod(env, hud, hud_box,
                (float)(b.min.x + shift.x - grow), (float)(b.min.y + shift.y - grow), (float)(b.min.z + shift.z - grow),
                (float)(b.max.x + shift.x + grow), (float)(b.max.y + shift.y + grow), (float)(b.max.z + shift.z + grow));
            (*env)->DeleteLocalRef(env, (jobject)bounds);
        }
        (*env)->DeleteLocalRef(env, entity);
    }
    if ((*env)->ExceptionCheck(env)) (*env)->ExceptionClear(env);
}
