// Raven style of Player ESP: the Style choice, Raven's settings, and the calls into targethud/RavenPlayerEsp.java.
//
// Settings and defaults follow Raven B4's PlayerESP (OpenB4). "Disable in lobby" is left out: it depends on Raven's
// Hypixel lobby detection. Bots are the ones Slinky already knows of, in place of Raven's Hypixel BotCheck.
#include "slinky/engine.h"
#include "slinky/jids.h"
#include "slinky/myau_style.h"
#include "raven_player_esp.h"

struct Toggle { void *reserved[2]; const char *label; unsigned char value, saved, padding[6]; };
struct Slider { void *reserved[2]; const char *label, *format; float step, scale, min, max, value, saved; };
struct Choice { void *reserved[3]; const char *label; unsigned count, padding; const char **names; unsigned value, saved; unsigned char optional, tail[7]; };

extern "C" void slinky_logf(const char *fmt, ...);
FN(void *, java_get_world_player_entities, (void *jvm, void *world));
FN(int, java_call_list_size, (void *jvm, void *list));
FN(void *, java_call_list_get, (void *jvm, void *list, int i));
FN(unsigned, entity_flags_get, (void *jvm, void *entity));
FN(unsigned char, is_silent_rotation_active, ());
FN(void, set_silent_rotation_active, (void *jvm, void *player, bool on));

static const char *style_names[] = {"Default", "Raven"};
static const char *type_names[] = {"None", "Outline", "Outline (Light Glow)", "Outline (Heavy Glow)", "Box", "Shaded", "2D", "Ring"};
static Choice style = {{}, "Style", 2, 0, style_names, 0, 0, 0, {}};
static Choice type = {{}, "Type", 8, 0, type_names, 1, 1, 0, {}};
static Slider red = {{}, "Red", "%.0f", 1, 1, 0, 255, 0, 0};
static Slider green = {{}, "Green", "%.0f", 1, 1, 0, 255, 255, 255};
static Slider blue = {{}, "Blue", "%.0f", 1, 1, 0, 255, 255, 255};
static Slider saturation = {{}, "Saturation", "%.0f%%", 1, 1, 0, 100, 100, 100};   // grey at 0
static Slider brightness = {{}, "Brightness", "%.0f%%", 1, 1, 0, 100, 100, 100};
static Slider outline_width = {{}, "Outline width", "%.0f", 1, 1, 1, 10, 2, 2};   // Raven's line is 2 pixels
// How far the glows reach, in pixels; the defaults are Raven's. Constant glow: the same glow at any range (Raven's fades
// out on far players, who are only a few pixels wide).
static Slider light_blur = {{}, "Light glow blur", "%.0f px", 1, 1, 2, 64, 12, 12};
static Slider heavy_blur = {{}, "Heavy glow blur", "%.0f px", 1, 1, 2, 64, 56, 56};
static Toggle constant_glow = {{}, "Constant glow", 0, 0, {}};
static Toggle rainbow = {{}, "Rainbow", 0, 0, {}}, health_bar = {{}, "Health bar", 1, 1, {}};
static Toggle red_on_damage = {{}, "Red on damage", 0, 0, {}}, render_self = {{}, "Render self", 0, 0, {}};
static Toggle team_color = {{}, "Team color", 0, 0, {}}, show_invis = {{}, "Show invis", 1, 1, {}};
// Slinky's Multi: switches in place of the Type choice, to draw several types at once. Same order as type_names.
static Toggle multi = {{}, "Multi", 0, 0, {}};
static Toggle kinds[7] = {{{}, "Outline", 1, 1, {}}, {{}, "Outline (Light Glow)", 0, 0, {}}, {{}, "Outline (Heavy Glow)", 0, 0, {}},
                          {{}, "Box", 0, 0, {}}, {{}, "Shaded", 0, 0, {}}, {{}, "2D", 0, 0, {}}, {{}, "Ring", 0, 0, {}}};
static const char *kind_keys[7] = {"raven_multi_outline", "raven_multi_light_glow", "raven_multi_heavy_glow", "raven_multi_box",
                                   "raven_multi_shaded", "raven_multi_2d", "raven_multi_ring"};
// The types to draw, one bit each (bit 1 Outline ... bit 7 Ring), as RavenPlayerEsp.configure takes them.
static int chosen_types() {
    if (!multi.value) return type.value >= 1 && type.value < 8 ? 1 << type.value : 0;
    int bits = 0;
    for (int i = 0; i < 7; i++) if (kinds[i].value) bits |= 2 << i;
    return bits;
}

extern "C" bool raven_player_esp_gui(void *gui, void *window) {
    W_enumw(window, gui, &style);
    if (style.value != 1) return false;
    W_bool(window, gui, &multi);
    if (multi.value) for (auto &kind : kinds) W_bool(window, gui, &kind);
    else W_enumw(window, gui, &type);
    if (chosen_types() & (2 | 4 | 8)) W_slider(window, gui, &outline_width);   // Outline, Light Glow, Heavy Glow
    if (chosen_types() & 4) W_slider(window, gui, &light_blur);
    if (chosen_types() & 8) W_slider(window, gui, &heavy_blur);
    if (chosen_types() & (4 | 8)) W_bool(window, gui, &constant_glow);
    W_slider(window, gui, &red);
    W_slider(window, gui, &green);
    W_slider(window, gui, &blue);
    W_slider(window, gui, &saturation);
    W_slider(window, gui, &brightness);
    W_bool(window, gui, &rainbow);
    W_bool(window, gui, &health_bar);
    W_bool(window, gui, &red_on_damage);
    W_bool(window, gui, &render_self);
    W_bool(window, gui, &team_color);
    W_bool(window, gui, &show_invis);
    return true;
}
extern "C" void raven_player_esp_register(void *visitor) {
    R_enum(visitor, "style", &style);
    R_enum(visitor, "raven_type", &type);
    R_num(visitor, "raven_red", &red);
    R_num(visitor, "raven_green", &green);
    R_num(visitor, "raven_blue", &blue);
    R_num(visitor, "raven_outline_width", &outline_width);
    R_num(visitor, "raven_saturation", &saturation);
    R_num(visitor, "raven_brightness", &brightness);
    R_num(visitor, "raven_light_glow_blur", &light_blur);
    R_num(visitor, "raven_heavy_glow_blur", &heavy_blur);
    R_bool(visitor, "raven_constant_glow", &constant_glow);
    R_bool(visitor, "raven_rainbow", &rainbow);
    R_bool(visitor, "raven_health_bar", &health_bar);
    R_bool(visitor, "raven_red_on_damage", &red_on_damage);
    R_bool(visitor, "raven_render_self", &render_self);
    R_bool(visitor, "raven_team_color", &team_color);
    R_bool(visitor, "raven_show_invis", &show_invis);
    R_bool(visitor, "raven_multi", &multi);
    for (int i = 0; i < 7; i++) R_bool(visitor, kind_keys[i], &kinds[i]);
}
extern "C" const char *raven_player_esp_suffix() {
    if (!multi.value) return type_names[type.value < 8 ? type.value : 1];
    int bits = chosen_types();
    if (!bits) return "None";
    if (bits & (bits - 1)) return "Multi";
    for (int i = 1; i < 8; i++) if (bits == 1 << i) return type_names[i];
    return "Multi";
}

// ---- Java side ----
enum { RAINBOW = 1, HEALTH_BAR = 2, RED_ON_DAMAGE = 4, SELF = 8, TEAM_COLOR = 16, SHOW_INVIS = 32, CONSTANT_GLOW = 64 };   // RavenPlayerEsp.java
enum { MAX_FAILURES = 60, MAX_PLAYERS = 256 };
static jclass esp, object_class;
static jmethodID esp_configure, esp_players, esp_render, esp_clear;
static unsigned failures;           // ticks and frames that failed in a row
static bool esp_configured, esp_logged;
static int sent[8];

extern "C" void raven_player_esp_attach(JNIEnv *env, jclass cls) {
    struct { jmethodID *id; const char *name, *signature; } methods[] = {
        {&esp_configure, "configure", "(IIIIIIII)V"}, {&esp_players, "players", "(Ljava/lang/Object;[Ljava/lang/Object;)V"},
        {&esp_render, "render", "(Ljava/lang/Object;FDDD)Ljava/lang/String;"}, {&esp_clear, "clear", "()V"}};
    for (auto &method : methods) {
        *method.id = (*env)->GetStaticMethodID(env, cls, method.name, method.signature);
        if (*method.id) continue;
        hud_log_exception(env, "raven esp");
        slinky_logf("raven esp: renderer unavailable, Player ESP keeps the Default style");
        return;
    }
    jclass object = (*env)->FindClass(env, "java/lang/Object");
    if (!object) {
        hud_log_exception(env, "raven esp");
        return;
    }
    object_class = (jclass)(*env)->NewGlobalRef(env, object);
    (*env)->DeleteLocalRef(env, object);
    failures = 0;
    esp_configured = esp_logged = false;
    esp = (jclass)(*env)->NewGlobalRef(env, cls);
    slinky_logf("raven esp: renderer ready");
}
extern "C" void raven_player_esp_detach(JNIEnv *env) {
    if (esp) (*env)->DeleteGlobalRef(env, esp);
    if (object_class) (*env)->DeleteGlobalRef(env, object_class);
    esp = object_class = nullptr;
}
extern "C" bool raven_player_esp_active() {
    static unsigned chosen;
    if (style.value != chosen) {        // choosing the style again tries the renderer again
        chosen = style.value;
        failures = 0;
    }
    return style.value == 1 && esp && failures < MAX_FAILURES;
}

static void failed(bool ok) {
    failures = ok ? 0 : failures + 1;
    if (failures == MAX_FAILURES) slinky_logf("raven esp: renderer keeps failing, Player ESP falls back to the Default style");
}

extern "C" void raven_player_esp_tick(void *ctx_pointer) {
    Ctx *ctx = (Ctx *)ctx_pointer;
    JNIEnv *env = ((Jvm *)ctx->jvm)->env;
    if (!raven_player_esp_active() || (*env)->ExceptionCheck(env)) return;
    int rgb = (int)red.value << 16 | (int)green.value << 8 | (int)blue.value;
    int flags = (rainbow.value ? RAINBOW : 0) | (health_bar.value ? HEALTH_BAR : 0) | (red_on_damage.value ? RED_ON_DAMAGE : 0)
              | (render_self.value ? SELF : 0) | (team_color.value ? TEAM_COLOR : 0) | (show_invis.value ? SHOW_INVIS : 0) | (constant_glow.value ? CONSTANT_GLOW : 0);
    int values[8] = {chosen_types(), rgb, flags, (int)(outline_width.value + 0.5f), (int)(light_blur.value + 0.5f), (int)(heavy_blur.value + 0.5f),
                      (int)(saturation.value + 0.5f), (int)(brightness.value + 0.5f)};
    bool changed = !esp_configured;
    for (int i = 0; i < 8; i++) changed |= values[i] != sent[i];
    if (changed) {
        (*env)->CallStaticVoidMethod(env, esp, esp_configure, values[0], values[1], values[2], values[3], values[4], values[5], values[6], values[7]);
        if ((*env)->ExceptionCheck(env)) {
            hud_log_exception(env, "raven esp");
            failed(false);
            return;
        }
        for (int i = 0; i < 8; i++) sent[i] = values[i];
        esp_configured = true;
    }
    if (!ctx->world || !ctx->player) {
        (*env)->CallStaticVoidMethod(env, esp, esp_clear);
        failed(!(*env)->ExceptionCheck(env));
        if ((*env)->ExceptionCheck(env)) (*env)->ExceptionClear(env);
        return;
    }
    if ((*env)->PushLocalFrame(env, MAX_PLAYERS + 16) < 0) {
        (*env)->ExceptionClear(env);
        return;
    }
    // Everyone else but Slinky's bots. Dead and invisible players are left to the renderer: they change every frame.
    jobject chosen[MAX_PLAYERS];
    int n = 0;
    void *list = java_get_world_player_entities(ctx->jvm, ctx->world);
    int size = list ? java_call_list_size(ctx->jvm, list) : 0;
    for (int i = 0; i < size && n < MAX_PLAYERS && !(*env)->ExceptionCheck(env); i++) {
        jobject element = (jobject)java_call_list_get(ctx->jvm, list, i);
        if (!element || (*env)->IsSameObject(env, (jobject)ctx->player, element)) continue;
        if (entity_flags_get(ctx->jvm, element) & 2) continue;      // a bot
        chosen[n++] = element;
    }
    jobjectArray array = (*env)->ExceptionCheck(env) ? nullptr : (*env)->NewObjectArray(env, n, object_class, nullptr);
    for (int i = 0; array && i < n; i++) (*env)->SetObjectArrayElement(env, array, i, chosen[i]);
    if (array && !(*env)->ExceptionCheck(env)) (*env)->CallStaticVoidMethod(env, esp, esp_players, (jobject)ctx->world, array);
    bool ok = array && !(*env)->ExceptionCheck(env);
    if (!ok) hud_log_exception(env, "raven esp");
    (*env)->PopLocalFrame(env, nullptr);
    failed(ok);
}

extern "C" void raven_player_esp_render(void *ctx_pointer, const double *cam, float partial) {
    Ctx *ctx = (Ctx *)ctx_pointer;
    JNIEnv *env = ((Jvm *)ctx->jvm)->env;
    if (!raven_player_esp_active() || !esp_configured || (*env)->ExceptionCheck(env)) return;
    // The world pass puts the silent rotation on the player, which is the camera's during Free Look. The outline draws
    // the player again, so it would turn your head with the camera; the game draws you with your own rotation.
    bool silent = ctx->player && is_silent_rotation_active();
    if (silent) set_silent_rotation_active(ctx->jvm, ctx->player, false);
    jstring error = (jstring)(*env)->CallStaticObjectMethod(env, esp, esp_render, (jobject)ctx->minecraft, partial, cam[0], cam[1], cam[2]);
    if (silent) {   // JNI calls may not run with an exception pending: hold it while the rotation goes back
        jthrowable pending = (*env)->ExceptionOccurred(env);
        if (pending) (*env)->ExceptionClear(env);
        set_silent_rotation_active(ctx->jvm, ctx->player, true);
        if (pending) {
            (*env)->Throw(env, pending);
            (*env)->DeleteLocalRef(env, pending);
        }
    }
    failed(hud_call_succeeded(env, error, "raven esp", &esp_logged));
}
