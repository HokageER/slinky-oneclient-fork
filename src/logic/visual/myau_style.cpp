// Myau style for Mod Overlay and Notifications.
// SPDX-License-Identifier: GPL-3.0-only
// Settings, defaults and message wording from 60124808866/OpenMyau: HUD.java, ModuleManager.java,
// Config.java and FriendCommand.java. The list itself is drawn by targethud/MyauHud.java.
//
// Myau has no pop-up boxes. Its notifications are chat lines ("[Myau] KillAura: ON") and a click sound.
// The name in the brackets is Slinky here.
//
// Mod Overlay's Style choice also has Raven, which is in raven_overlay.cpp.
#include "slinky/engine.h"
#include "slinky/jids.h"
#include "slinky/myau_style.h"
#include "raven_overlay.h"

// Layouts read by the engine's widgets and by the profile store.
struct Toggle { void *reserved[2]; const char *label; unsigned char value, saved, padding[6]; };
struct Slider { void *reserved[2]; const char *label, *format; float step, scale, min, max, value, saved; };
struct Choice { void *reserved[3]; const char *label; unsigned count, padding; const char **names; unsigned value, saved; unsigned char optional, tail[7]; };
struct Colour { const char *label; float r, g, b, saved_r, saved_g, saved_b; };

struct Module {
    const char *name, *description; int category; unsigned char enabled, source, padding_16[2]; unsigned flags;
    char padding_1c[0x1ec]; void (*suffix)(char *out);
};
static_assert(__builtin_offsetof(Module, suffix) == 0x208, "module descriptor");
struct ModuleList { Module **mods; unsigned long long count; };
enum { FLAG_NOT_LISTED = 4 };

extern "C" char mod_overlay_module_descriptor[], gui_module_descriptor[], java_natives_world_module_manager[];
extern "C" char mod_overlay_show_combat_setting[], mod_overlay_show_move_setting[], mod_overlay_show_block_setting[],
    mod_overlay_show_visual_setting[], mod_overlay_show_utility_setting[];   // "Visible categories", shared by all styles
extern "C" bool mod_overlay_category_shown(int category);
extern "C" void slinky_logf(const char *fmt, ...);
FN(void *, get_local_player, (Jvm *jvm, void *minecraft));
FN(void, jni_throw_format, (Jvm *jvm, const char *fmt, ...));      // despite its name: adds a chat line
FN(double, time_now, ());

// ---- settings ----
static const char *style_names[] = {"Default", "Myau", "Raven"};      // Mod Overlay (Notifications has its own list)
static const char *colour_names[] = {"Rainbow", "Chroma", "Astolfo", "Custom 1", "Custom 1-2", "Custom 1-2-3"};
static const char *x_names[] = {"Left", "Right"}, *y_names[] = {"Top", "Bottom"};

static Choice overlay_style = {{}, "Style", 3, 0, style_names, 0, 0, 0, {}};
static Choice colour_mode = {{}, "Color", 6, 0, colour_names, 3, 3, 0, {}};
static Slider colour_speed = {{}, "Color speed", "%.1f", .1f, 1, .5f, 1.5f, 1, 1};
static Slider saturation = {{}, "Color saturation", "%.0f%%", 1, 1, 0, 100, 50, 50};
static Slider brightness = {{}, "Color brightness", "%.0f%%", 1, 1, 0, 100, 100, 100};
static Colour custom_1 = {"Custom color 1", 1, 1, 1, 1, 1, 1};
static Colour custom_2 = {"Custom color 2", 1, 1, 1, 1, 1, 1};
static Colour custom_3 = {"Custom color 3", 1, 1, 1, 1, 1, 1};
static Choice position_x = {{}, "Position X", 2, 0, x_names, 0, 0, 0, {}};
static Choice position_y = {{}, "Position Y", 2, 0, y_names, 0, 0, 0, {}};
static Slider offset_x = {{}, "Offset X", "%.0f", 1, 1, 0, 255, 2, 2};
static Slider offset_y = {{}, "Offset Y", "%.0f", 1, 1, 0, 255, 2, 2};
static Slider size = {{}, "Scale", "%.2fx", .05f, 1, .5f, 1.5f, 1, 1};
static Slider background = {{}, "Background", "%.0f%%", 1, 1, 0, 100, 25, 25};
static Toggle bar = {{}, "Bar", 1, 1, {}}, shadow = {{}, "Shadow", 1, 1, {}}, suffixes = {{}, "Suffixes", 1, 1, {}};
static Toggle lower_case = {{}, "Lower case", 0, 0, {}}, blink_timer = {{}, "Blink timer", 1, 1, {}};

static const char *notification_style_names[] = {"Default", "Myau", "Sigma"};
static Choice notification_style = {{}, "Style", 3, 0, notification_style_names, 0, 0, 0, {}};
extern "C" void sigma_notifications_gui(void *gui, void *window);     // sigma_notifications.cpp
extern "C" void sigma_notifications_register(void *visitor);
// Myau ships with alerts off, because they are an option of its HUD. Here they are the point of the module.
static Toggle toggle_alerts = {{}, "Toggle alerts", 1, 1, {}}, toggle_sounds = {{}, "Toggle sounds", 1, 1, {}};

extern "C" bool myau_overlay_gui(void *gui, void *window) {
    W_enumw(window, gui, &overlay_style);
    if (overlay_style.value == 0) return false;
    W_label(gui, window, "Visible categories");
    W_bool(window, gui, mod_overlay_show_combat_setting);
    W_bool(window, gui, mod_overlay_show_move_setting);
    W_bool(window, gui, mod_overlay_show_block_setting);
    W_bool(window, gui, mod_overlay_show_visual_setting);
    W_bool(window, gui, mod_overlay_show_utility_setting);
    if (overlay_style.value == 2) {
        raven_overlay_gui(gui, window);
        return true;
    }
    W_label(gui, window, "Color");
    W_enumw(window, gui, &colour_mode);
    W_slider(window, gui, &colour_speed);
    W_slider(window, gui, &saturation);
    W_slider(window, gui, &brightness);
    if (colour_mode.value >= 3) W_color(window, gui, &custom_1);
    if (colour_mode.value >= 4) W_color(window, gui, &custom_2);
    if (colour_mode.value >= 5) W_color(window, gui, &custom_3);
    W_label(gui, window, "Position");
    W_enumw(window, gui, &position_x);
    W_enumw(window, gui, &position_y);
    W_slider(window, gui, &offset_x);
    W_slider(window, gui, &offset_y);
    W_slider(window, gui, &size);
    W_label(gui, window, "Appearance");
    W_slider(window, gui, &background);
    W_bool(window, gui, &bar);
    W_bool(window, gui, &shadow);
    W_bool(window, gui, &suffixes);
    W_bool(window, gui, &lower_case);
    W_bool(window, gui, &blink_timer);
    return true;
}
extern "C" void myau_overlay_register(void *visitor) {
    R_enum(visitor, "style", &overlay_style);
    R_enum(visitor, "myau_color", &colour_mode);
    R_num(visitor, "myau_color_speed", &colour_speed);
    R_num(visitor, "myau_color_saturation", &saturation);
    R_num(visitor, "myau_color_brightness", &brightness);
    R_key(visitor, "myau_custom_color_1", &custom_1);
    R_key(visitor, "myau_custom_color_2", &custom_2);
    R_key(visitor, "myau_custom_color_3", &custom_3);
    R_enum(visitor, "myau_position_x", &position_x);
    R_enum(visitor, "myau_position_y", &position_y);
    R_num(visitor, "myau_offset_x", &offset_x);
    R_num(visitor, "myau_offset_y", &offset_y);
    R_num(visitor, "myau_scale", &size);
    R_num(visitor, "myau_background", &background);
    R_bool(visitor, "myau_bar", &bar);
    R_bool(visitor, "myau_shadow", &shadow);
    R_bool(visitor, "myau_suffixes", &suffixes);
    R_bool(visitor, "myau_lower_case", &lower_case);
    R_bool(visitor, "myau_blink_timer", &blink_timer);
    raven_overlay_register(visitor);
}
extern "C" bool myau_notifications_gui(void *gui, void *window) {
    W_enumw(window, gui, &notification_style);
    if (notification_style.value == 2) {
        sigma_notifications_gui(gui, window);
        return false;                      // the Default page's filters (Hide if, categories) apply to Sigma too
    }
    if (notification_style.value != 1) return false;
    W_bool(window, gui, &toggle_alerts);
    W_bool(window, gui, &toggle_sounds);
    return true;
}
extern "C" void myau_notifications_register(void *visitor) {
    R_enum(visitor, "style", &notification_style);
    R_bool(visitor, "myau_toggle_alerts", &toggle_alerts);
    R_bool(visitor, "myau_toggle_sounds", &toggle_sounds);
    sigma_notifications_register(visitor);
}

// ---- Java side (targethud/MyauHud.java) ----
static jclass hud;
static jmethodID hud_configure, hud_modules, hud_render, hud_click;
static unsigned failures;              // consecutive frames that failed
static bool configured, listed;
static float previous[14];
static char sent_list[4096];
static double listed_at;

// Logs and clears the pending Java exception.
extern "C" void hud_log_exception(JNIEnv *env, const char *who) {
    jthrowable error = (*env)->ExceptionOccurred(env);
    (*env)->ExceptionClear(env);
    if (!error) return;
    jclass type = (*env)->GetObjectClass(env, error);
    jmethodID to_string = (*env)->GetMethodID(env, type, "toString", "()Ljava/lang/String;");
    jstring text = to_string ? (jstring)(*env)->CallObjectMethod(env, error, to_string) : nullptr;
    if ((*env)->ExceptionCheck(env)) {
        (*env)->ExceptionClear(env);
        text = nullptr;
    }
    const char *chars = text ? (*env)->GetStringUTFChars(env, text, nullptr) : nullptr;
    if (chars) {
        slinky_logf("%s: %s", who, chars);
        (*env)->ReleaseStringUTFChars(env, text, chars);
    }
    if (text) (*env)->DeleteLocalRef(env, text);
    (*env)->DeleteLocalRef(env, type);
    (*env)->DeleteLocalRef(env, error);
}

extern "C" void myau_hud_attach(JNIEnv *env, jclass type) {
    hud_configure = (*env)->GetStaticMethodID(env, type, "configure", "(IIIIIIIIIFFFFF)V");
    if (hud_configure) hud_modules = (*env)->GetStaticMethodID(env, type, "modules", "(Ljava/lang/String;)V");
    if (hud_configure && hud_modules) hud_render = (*env)->GetStaticMethodID(env, type, "render", "(Ljava/lang/Object;I)Ljava/lang/String;");
    if (hud_configure && hud_modules && hud_render) hud_click = (*env)->GetStaticMethodID(env, type, "click", "(Ljava/lang/Object;)Ljava/lang/String;");
    if (!hud_configure || !hud_modules || !hud_render || !hud_click) {
        hud_log_exception(env, "myau");
        slinky_logf("myau: list renderer unavailable, Mod Overlay keeps the Default style");
        return;
    }
    failures = 0;
    configured = false;
    listed = false;
    hud = (jclass)(*env)->NewGlobalRef(env, type);
    slinky_logf("myau: list renderer ready");
}
extern "C" void myau_hud_detach(JNIEnv *env) {
    if (hud) (*env)->DeleteGlobalRef(env, hud);
    hud = nullptr;
}

enum { MAX_FAILURES = 60 };
static bool myau_list_active() { return overlay_style.value == 1 && hud && failures < MAX_FAILURES; }
static bool raven_list_active() { return overlay_style.value == 2 && raven_overlay_ready(); }
extern "C" bool overlay_replaced() { return myau_list_active() || raven_list_active(); }
extern "C" bool myau_notifications_active() { return notification_style.value == 1; }
extern "C" bool sigma_notifications_style() { return notification_style.value == 2; }

extern "C" bool hud_call_succeeded(JNIEnv *env, jstring error, const char *who, bool *logged) {
    if ((*env)->ExceptionCheck(env)) {
        (*env)->ExceptionClear(env);
        return false;
    }
    if (!error) return true;
    const char *text = *logged ? nullptr : (*env)->GetStringUTFChars(env, error, nullptr);
    if (text) {
        slinky_logf("%s: %s", who, text);
        (*env)->ReleaseStringUTFChars(env, error, text);
        *logged = true;
    }
    (*env)->DeleteLocalRef(env, error);
    return false;
}
static bool succeeded(JNIEnv *env, jstring error) {
    static bool logged;
    return hud_call_succeeded(env, error, "myau", &logged);
}

static int rgb(const Colour &c) {
    return (int)(c.r * 255.0f + 0.5f) << 16 | (int)(c.g * 255.0f + 0.5f) << 8 | (int)(c.b * 255.0f + 0.5f);
}
static void send_settings(JNIEnv *env) {
    int flags = (bar.value ? 1 : 0) | (shadow.value ? 2 : 0) | (suffixes.value ? 4 : 0) | (lower_case.value ? 8 : 0) | (blink_timer.value ? 16 : 0);
    // Every value here is exact as a float: the integers stay below 2^24.
    float now[14] = {(float)flags, (float)colour_mode.value, (float)rgb(custom_1), (float)rgb(custom_2), (float)rgb(custom_3),
                     (float)position_x.value, (float)position_y.value, offset_x.value, offset_y.value,
                     colour_speed.value, saturation.value, brightness.value, size.value, background.value};
    bool changed = !configured;
    for (int i = 0; i < 14; i++) changed |= now[i] != previous[i];
    if (!changed) return;
    (*env)->CallStaticVoidMethod(env, hud, hud_configure, flags, (int)colour_mode.value, rgb(custom_1), rgb(custom_2), rgb(custom_3),
                                 (int)position_x.value, (int)position_y.value, (int)offset_x.value, (int)offset_y.value,
                                 colour_speed.value, saturation.value, brightness.value, size.value, background.value);
    if ((*env)->ExceptionCheck(env)) {
        (*env)->ExceptionClear(env);
        return;
    }
    for (int i = 0; i < 14; i++) previous[i] = now[i];
    configured = true;
}

// Copies text without `skip`, always leaving room for the terminator.
static unsigned append(char *out, unsigned at, unsigned cap, const char *text, char skip) {
    for (; *text && at + 1 < cap; text++)
        if (*text != skip && *text != '\n') out[at++] = *text;
    return at;
}
extern "C" unsigned overlay_module_list(char *list, unsigned capacity, char skip) {
    unsigned n = 0;
    ModuleList *all = (ModuleList *)java_natives_world_module_manager;
    for (unsigned long long i = 0; i < all->count && n + 128 < capacity; i++) {
        Module *module = all->mods[i];
        if (module->enabled != 1 || (module->flags & FLAG_NOT_LISTED) || !mod_overlay_category_shown(module->category)) continue;
        char suffix[0x20] = {};
        if (module->suffix) module->suffix(suffix);
        suffix[sizeof suffix - 1] = 0;
        n = append(list, n, capacity, module->name, skip);
        list[n++] = '\n';
        n = append(list, n, capacity, suffix, 0);
        list[n++] = '\n';
    }
    list[n] = 0;
    return n;
}
static void send_modules(JNIEnv *env, double now) {
    if (listed && now - listed_at < 0.05) return;      // once per game tick
    listed_at = now;
    static char list[sizeof sent_list];
    unsigned n = overlay_module_list(list, sizeof list, ' '), same = 0;      // Myau writes names without spaces ("AutoClicker")
    while (list[same] && list[same] == sent_list[same]) same++;
    if (listed && list[same] == sent_list[same]) return;
    jstring text = (*env)->NewStringUTF(env, list);
    if (text) {
        (*env)->CallStaticVoidMethod(env, hud, hud_modules, text);
        (*env)->DeleteLocalRef(env, text);
        __builtin_memcpy(sent_list, list, n + 1);
        listed = true;
    }
    if ((*env)->ExceptionCheck(env)) (*env)->ExceptionClear(env);
}

// ---- blink timer: movement packets Blink is holding ----
static int blink_held;
extern "C" void myau_blink_reset() { __atomic_store_n(&blink_held, 0, __ATOMIC_SEQ_CST); }
extern "C" void myau_blink_packet(void *handle, void *packet) {
    Jvm *jvm = (Jvm *)handle;
    if (jvm->ids->C03PacketPlayer && (*jvm->env)->IsInstanceOf(jvm->env, (jobject)packet, jvm->ids->C03PacketPlayer))
        __atomic_fetch_add(&blink_held, 1, __ATOMIC_SEQ_CST);
}
extern "C" char blink_module_descriptor[];

// ---- chat messages ----
// Events can arrive outside the client thread and without a player, so messages wait here for the next frame.
#define SECTION "\xc2\xa7"
static const char PREFIX[] = SECTION "7[" SECTION "cS" SECTION "6l" SECTION "ein" SECTION "aky" SECTION "7]" SECTION "r ";
struct Message { char text[160]; bool error; };
static Message messages[8];
static unsigned message_count;
static unsigned char message_lock;
static bool sound_pending;

static void lock() { while (__atomic_exchange_n(&message_lock, 1, __ATOMIC_ACQUIRE)) __builtin_ia32_pause(); }
static void unlock() { __atomic_store_n(&message_lock, 0, __ATOMIC_RELEASE); }
static void say(bool error, const char *format, const char *a, const char *b) {
    lock();
    if (message_count == 8) {
        for (unsigned i = 1; i < 8; i++) messages[i - 1] = messages[i];
        message_count = 7;
    }
    Message *m = &messages[message_count++];
    log_fmt(m->text, sizeof m->text, format, PREFIX, a, b);
    m->error = error;
    unlock();
}

extern "C" void myau_module_toggled(void *target, unsigned char on) {
    Module *module = (Module *)target;
    unsigned char source = module->source;
    module->source = MYAU_TOGGLE_OTHER;
    if (source == MYAU_TOGGLE_OTHER || target == gui_module_descriptor) return;
    if (toggle_sounds.value) sound_pending = true;
    if (source != MYAU_TOGGLE_KEY || !toggle_alerts.value) return;
    char name[64];
    name[append(name, 0, sizeof name, module->name, ' ')] = 0;
    say(false, "%s%s: %s" SECTION "r", name, on ? SECTION "a" SECTION "lON" : SECTION "c" SECTION "lOFF");
}
extern "C" void myau_profile_event(unsigned status, const char *name) {
    if (status > 1) return;
    say(false, status ? "%sConfig has been saved (" SECTION "a" SECTION "o%s" SECTION "r)" SECTION "r"
                      : "%sConfig has been loaded (" SECTION "a" SECTION "o%s" SECTION "r)" SECTION "r", name ? name : "Default", "");
}
extern "C" void myau_error(const char *message, int code) {
    char text[32];
    if (!message) {
        log_fmt(text, sizeof text, "Error code %d", code);
        message = text;
    }
    say(true, "%s" SECTION "c%s" SECTION "r", message, "");
}
extern "C" void myau_friend_event(bool added, const char *name) {
    if (name && *name)
        say(false, added ? "%sAdded " SECTION "o%s" SECTION "r to your friend list" SECTION "r"
                         : "%sRemoved " SECTION "o%s" SECTION "r from your friend list" SECTION "r", name, "");
    else
        say(false, added ? "%sFriend added" : "%sFriend removed", "", "");
}

static void flush_messages(Jvm *jvm, void *player) {
    if (!__atomic_load_n(&message_count, __ATOMIC_ACQUIRE)) return;
    static Message batch[8];
    unsigned n = 0, kept = 0;
    lock();
    for (unsigned i = 0; i < message_count; i++) {
        if (player) batch[n++] = messages[i];
        else if (messages[i].error) messages[kept++] = messages[i];   // like Myau, lines without a player are dropped; errors wait
    }
    message_count = kept;
    unlock();
    for (unsigned i = 0; i < n; i++) {
        jni_throw_format(jvm, "%s", batch[i].text);
        if ((*jvm->env)->ExceptionCheck(jvm->env)) (*jvm->env)->ExceptionClear(jvm->env);
    }
}

// Every frame on the client thread, before the NanoVG layer, so the ClickGUI covers the list.
extern "C" void myau_frame(Jvm *jvm, void *minecraft, double now) {
    JNIEnv *env = jvm->env;
    if ((*env)->ExceptionCheck(env)) return;
    void *player = get_local_player(jvm, minecraft);
    flush_messages(jvm, player);
    if (sound_pending) {
        sound_pending = false;
        if (hud) succeeded(env, (jstring)(*env)->CallStaticObjectMethod(env, hud, hud_click, minecraft));
    }
    bool shown = player && ((Module *)mod_overlay_module_descriptor)->enabled;
    if (shown && raven_list_active()) {
        raven_overlay_frame(env, (jobject)minecraft, now);
        return;
    }
    raven_overlay_stop(env);
    if (!shown || !myau_list_active()) return;
    send_settings(env);
    send_modules(env, now);
    int held = ((Module *)blink_module_descriptor)->enabled == 1 ? __atomic_load_n(&blink_held, __ATOMIC_SEQ_CST) : 0;
    failures = succeeded(env, (jstring)(*env)->CallStaticObjectMethod(env, hud, hud_render, minecraft, held)) ? 0 : failures + 1;
    if (failures == MAX_FAILURES) slinky_logf("myau: list renderer keeps failing, Mod Overlay falls back to the Default style");
}
