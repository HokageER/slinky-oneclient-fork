// Auto Block, "Raven B4" style: OpenB4's AutoBlockModule, run at B4's own moments.
//
// The timing is in auto_block_raven_core.inc. Where it runs, matching B4's hooks:
//   - onPostMotion: event 0x12, right after WorldClient.updateEntities (the player's update has sent its movement
//     packet), from Auto Block's late-tick slot.
//   - onKnockback: event 2, the incoming S12 for our entity with 0 < motionY < 4500 (PacketUtils.isKnockback).
//   - onSendPacket: the outgoing-packet slot, with B4's exact tests: C08 face 255 and C02 action ATTACK, read through
//     the packet classes' fields found by type (the only int field of C08, the only enum field of C02).
//   - the fake block animation is this file's own, set at post-motion like B4's fakeBlocking.
// What still differs: only players count as enemies (no mobs), filtered with Slinky's Friends / Anti Bot / Teams
// flags; B4's ray to the target's box is the distance to its nearest point; lag also runs in singleplayer; there is
// no "Disable block out of range" and no KillAura to defer to.
#include "slinky/engine.h"
#include "slinky/jids.h"

#include "auto_block_raven_core.inc"

namespace {
struct Toggle { void *reserved[2]; const char *label; unsigned char value, saved, padding[6]; };
struct Slider { void *reserved[2]; const char *label, *format; float step, scale, min, max, value, saved; };
struct Choice { void *reserved[3]; const char *label; unsigned count, padding; const char **names; unsigned value, saved; unsigned char optional, tail[7]; };
struct V3a { double x, y, z; };
struct AB { V3a min, max; };
struct Rot2 { float yaw, pitch; };
struct Mouse { unsigned char padding_00, lmb, rmb; };
}

// ---- settings (OpenB4's names, ranges and defaults) ----
static const char *style_names[] = {"Slinky", "Raven B4"};
static Choice style = {{}, "Style", 2, 0, style_names, 0, 0, 0, {}};
static Slider max_hurt_time = {{}, "Max hurt time", "%.0fms", 50, 1, 0, 500, 100, 100};
static Slider max_hold = {{}, "Max hold duration", "%.0fms", 50, 1, 50, 1000, 150, 150};
static Slider random_hold = {{}, "Random hold duration", "+%.0fms", 50, 1, 0, 1000, 0, 0};
static Slider cooldown = {{}, "Cooldown", "%.0fms", 50, 1, 0, 1000, 250, 250};
static Slider range = {{}, "Range (6.1 = infinite)", "%.1f", .1f, 1, 1, 6.1f, 3, 3};
static Toggle disable_chasing = {{}, "Disable while chasing", 0, 0, {}};
static Toggle force_animation = {{}, "Force block animation", 0, 0, {}};
static Toggle ignore_teammates = {{}, "Ignore teammates", 1, 1, {}};
static Toggle only_left = {{}, "Only while left clicking", 0, 0, {}};
static Toggle only_right = {{}, "Only while right clicking", 0, 0, {}};
static Toggle only_targeting = {{}, "Only while targeting", 0, 0, {}};
static Slider lag_chance = {{}, "Lag chance", "%.0f%%", 2, 1, 0, 100, 0, 0};
static Slider lag_duration = {{}, "Lag duration", "%.0fms", 10, 1, 10, 800, 200, 200};
static Toggle flush_attack = {{}, "Flush on attack", 1, 1, {}};
static Toggle flush_item = {{}, "Flush on interact item", 1, 1, {}};

// Old profiles may still store style 2 (the removed Astralis style). Fall back to Slinky.
static void clamp_style() {
    if (style.value >= style.count) style.value = 0;
}
extern "C" bool raven_auto_block_selected() { clamp_style(); return style.value == 1; }

// Draws the style choice. True: Raven B4 is selected and its settings were drawn too.
extern "C" bool raven_auto_block_gui(void *gui, void *window) {
    clamp_style();
    W_enumw(window, gui, &style);
    if (style.value != 1) return false;
    W_slider(window, gui, &max_hurt_time);
    W_slider(window, gui, &max_hold);
    W_slider(window, gui, &random_hold);
    W_slider(window, gui, &cooldown);
    W_slider(window, gui, &range);
    W_bool(window, gui, &disable_chasing);
    W_bool(window, gui, &force_animation);
    W_bool(window, gui, &ignore_teammates);
    W_bool(window, gui, &only_left);
    W_bool(window, gui, &only_right);
    W_bool(window, gui, &only_targeting);
    W_slider(window, gui, &lag_chance);
    W_slider(window, gui, &lag_duration);
    W_bool(window, gui, &flush_attack);
    W_bool(window, gui, &flush_item);
    return true;
}
// New keys only: the original Slinky ignores them, and older files load with B4's defaults.
extern "C" void raven_auto_block_register(void *module) {
    R_enum(module, "style", &style);
    R_num(module, "raven_max_hurt_time", &max_hurt_time);
    R_num(module, "raven_max_hold_duration", &max_hold);
    R_num(module, "raven_random_hold_duration", &random_hold);
    R_num(module, "raven_cooldown", &cooldown);
    R_num(module, "raven_range", &range);
    R_bool(module, "raven_disable_while_chasing", &disable_chasing);
    R_bool(module, "raven_force_block_animation", &force_animation);
    R_bool(module, "raven_ignore_teammates", &ignore_teammates);
    R_bool(module, "raven_only_while_left_clicking", &only_left);
    R_bool(module, "raven_only_while_right_clicking", &only_right);
    R_bool(module, "raven_only_while_targeting", &only_targeting);
    R_num(module, "raven_lag_chance", &lag_chance);
    R_num(module, "raven_lag_duration", &lag_duration);
    R_bool(module, "raven_flush_on_attack", &flush_attack);
    R_bool(module, "raven_flush_on_interact_item", &flush_item);
}

// ---- game ----
FN(int, java_get_entity_living_base_hurt_time, (void *jvm, void *entity_living_base));
FN(void *, item_held_hotbar_slot, (void *jvm, void *entity));
FN(unsigned char, item_sword, (void *jvm, void *item));
FN(void *, get_game_settings, (void *jvm, void *object));
FN(void *, java_get_game_settings_use_item_key, (void *jvm, void *game_settings));
FN(void, java_set_key_binding_pressed, (void *jvm, void *key_binding, unsigned char on));
FN(void, java_increment_key_binding_press_time, (void *jvm, void *key_binding));
FN(bool, java_minecraft_has_screen, (void *jvm, void *minecraft));
FN(void *, java_get_minecraft_object_mouse_over, (void *jvm, void *minecraft));
FN(int, java_get_moving_object_position_type_ordinal, (void *jvm, void *moving_object_position));
FN(void *, java_get_moving_object_position_entity_hit, (void *jvm, void *moving_object_position));
FN(void *, java_jni_is_instance_of_entity_other_player_mp, (void *jvm, void *candidate));
FN(void *, java_get_world_player_entities, (void *jvm, void *world));
FN(int, java_call_list_size, (void *jvm, void *list));
FN(void *, java_call_list_get, (void *jvm, void *list, int i));
FN(unsigned char, entity_flags_has, (void *jvm, void *entity, int mask));
FN(float, java_call_entity_living_base_get_health, (void *jvm, void *entity_living_base));
FN(V3a, java_get_entity_pos_x, (void *jvm, void *entity));
FN(unsigned char, java_variant, (void *jvm));
FN(V3a, vec3_add_eye_height, (V3a v));
FN(void *, java_get_entity_bounding_box, (void *jvm, void *entity));
FN(AB, java_get_axis_aligned_bb_min_x, (void *jvm, void *bounding_box));
FN(AB, aabb_expand, (AB b, double d));
FN(V3a, aabb_clamp_point, (AB b, V3a p));
FN(double, vec3_distance_sq, (V3a a, V3a b));
FN(Rot2, rot_look_at, (V3a from, V3a to));
FN(float, wrap_angle, (float x));
FN(Rot2, get_entity_rotation, (void *jvm, void *entity));
FN(int, java_get_entity_entity_id, (void *jvm, void *entity));
FN(void *, java_jni_is_instance_of_c08_packet_player_block_placement, (void *jvm, void *candidate));
FN(void *, java_get_c08_packet_player_block_placement_stack, (void *jvm, void *packet));
FN(void *, java_jni_is_instance_of_c02_packet_use_entity, (void *jvm, void *candidate));
FN(void *, java_jni_is_instance_of_s12_packet_entity_velocity, (void *jvm, void *candidate));
FN(int, java_get_s12_packet_entity_velocity_entity_id, (void *jvm, void *packet));
FN(int, java_get_s12_packet_entity_velocity_motion_y, (void *jvm, void *packet));
FN(void *, java_call_item_stack_get_item, (void *jvm, void *item_stack));
FN(unsigned char, java_call_entity_player_is_using_item, (void *jvm, void *entity_player));
FN(void, java_set_entity_player_item_in_use_count, (void *jvm, void *entity_player, int n));
FN(double, time_now, ());
extern "C" void slinky_logf(const char *fmt, ...);
enum { FLAG_TEAMMATE = 1, FLAG_BOT = 2, FLAG_FRIEND = 4, HIT_BLOCK = 1, HIT_ENTITY = 2, ACTION_ATTACK = 1 };

// Main thread.
static RavenBlockCore core;
static bool key_ours;                              // we pressed the use key and have not let go
static bool fake_shown;                            // our fake block animation is on the player
static int fake_count = 72000;
static double last_left_click;                     // ClickUtils.lastLeftClick
// Shared with the network thread.
static unsigned char lagging, flush_pending, start_pending, knockback_pending, looking_at_block;
static long long lag_until_ms;
static int own_entity_id = -1;

static long long now_ms() { return (long long)(time_now() * 1000.0); }
static unsigned rng_state = 0x9e3779b9u;
static int random_below(int n) {                   // MathUtils.RANDOM.nextInt(n)
    rng_state ^= rng_state << 13;
    rng_state ^= rng_state >> 17;
    rng_state ^= rng_state << 5;
    return n > 0 ? (int)(rng_state % (unsigned)n) : 0;
}
static void *use_key(Ctx *ctx) { return java_get_game_settings_use_item_key(ctx->jvm, get_game_settings(ctx->jvm, ctx->minecraft)); }
static void press(Ctx *ctx) {                      // KeyUtils.press: held, plus one click
    void *key = use_key(ctx);
    java_set_key_binding_pressed(ctx->jvm, key, 1);
    java_increment_key_binding_press_time(ctx->jvm, key);
    key_ours = true;
}
static void release(Ctx *ctx) {                    // KeyUtils.release
    java_set_key_binding_pressed(ctx->jvm, use_key(ctx), 0);
    key_ours = false;
}
static void stop_lag() {                           // stopLag
    __atomic_store_n(&flush_pending, 0, __ATOMIC_SEQ_CST);
    __atomic_store_n(&lagging, 0, __ATOMIC_SEQ_CST);
}
static RavenBlockSettings settings() {
    return {max_hurt_time.value, max_hold.value, random_hold.value, cooldown.value, lag_chance.value,
            force_animation.value != 0, only_right.value != 0};
}

// ---- packet fields, found by type: no field names, so every mapping works ----
static jfieldID c08_face, c02_action;
static jmethodID enum_ordinal;
static bool reflected;
// The one non-static field of `type` that is an int (want_enum false) or an enum (true). Null if none or several.
static jfieldID only_field(JNIEnv *env, jclass type, bool want_enum) {
    if (!type) return nullptr;
    jclass klass = (*env)->FindClass(env, "java/lang/Class"), field = (*env)->FindClass(env, "java/lang/reflect/Field");
    jclass integer = (*env)->FindClass(env, "java/lang/Integer");
    if (!klass || !field || !integer) { (*env)->ExceptionClear(env); return nullptr; }
    jmethodID declared = (*env)->GetMethodID(env, klass, "getDeclaredFields", "()[Ljava/lang/reflect/Field;");
    jmethodID is_enum = (*env)->GetMethodID(env, klass, "isEnum", "()Z");
    jmethodID get_type = (*env)->GetMethodID(env, field, "getType", "()Ljava/lang/Class;");
    jmethodID modifiers = (*env)->GetMethodID(env, field, "getModifiers", "()I");
    jfieldID int_type_id = (*env)->GetStaticFieldID(env, integer, "TYPE", "Ljava/lang/Class;");
    if (!declared || !is_enum || !get_type || !modifiers || !int_type_id) { (*env)->ExceptionClear(env); return nullptr; }
    jobject int_type = (*env)->GetStaticObjectField(env, integer, int_type_id);
    jobjectArray fields = (jobjectArray)(*env)->CallObjectMethod(env, type, declared);
    jfieldID found = nullptr;
    int matches = 0;
    jsize n = fields && !(*env)->ExceptionCheck(env) ? (*env)->GetArrayLength(env, fields) : 0;
    for (jsize i = 0; i < n; i++) {
        jobject f = (*env)->GetObjectArrayElement(env, fields, i);
        if (!f) continue;
        bool is_static = (*env)->CallIntMethod(env, f, modifiers) & 8;
        jobject t = (*env)->CallObjectMethod(env, f, get_type);
        bool match = !is_static && t && (want_enum ? (*env)->CallBooleanMethod(env, t, is_enum) : (*env)->IsSameObject(env, t, int_type));
        if (match && ++matches == 1) found = (*env)->FromReflectedField(env, f);
        if (t) (*env)->DeleteLocalRef(env, t);
        (*env)->DeleteLocalRef(env, f);
    }
    if ((*env)->ExceptionCheck(env)) { (*env)->ExceptionClear(env); found = nullptr; }
    if (fields) (*env)->DeleteLocalRef(env, fields);
    if (int_type) (*env)->DeleteLocalRef(env, int_type);
    return matches == 1 ? found : nullptr;
}
static void reflect(Ctx *ctx) {
    if (reflected) return;
    reflected = true;
    Jvm *jvm = (Jvm *)ctx->jvm;
    JNIEnv *env = jvm->env;
    c08_face = only_field(env, jvm->ids->C08PacketPlayerBlockPlacement, false);
    c02_action = only_field(env, jvm->ids->C02PacketUseEntity, true);
    jclass e = (*env)->FindClass(env, "java/lang/Enum");
    enum_ordinal = e ? (*env)->GetMethodID(env, e, "ordinal", "()I") : nullptr;
    if ((*env)->ExceptionCheck(env)) (*env)->ExceptionClear(env);
    if (!enum_ordinal) c02_action = nullptr;
    slinky_logf("auto block (raven b4): C08 face %s, C02 action %s", c08_face ? "found" : "missing, using the crosshair",
                c02_action ? "found" : "missing, every C02 counts as an attack");
}
static bool use_item_packet(Jvm *jvm, void *c08) {         // getPlacedBlockDirection() == 255
    if (c08_face) return (*jvm->env)->GetIntField(jvm->env, (jobject)c08, c08_face) == 255;
    return !__atomic_load_n(&looking_at_block, __ATOMIC_SEQ_CST);
}
static bool attack_packet(Jvm *jvm, void *c02) {            // getAction() == ATTACK
    if (!c02_action) return true;
    JNIEnv *env = jvm->env;
    jobject action = (*env)->GetObjectField(env, (jobject)c02, c02_action);
    if (!action) return false;
    int ordinal = (*env)->CallIntMethod(env, action, enum_ordinal);
    (*env)->DeleteLocalRef(env, action);
    if ((*env)->ExceptionCheck(env)) { (*env)->ExceptionClear(env); return true; }
    return ordinal == ACTION_ATTACK;
}
static bool sword_stack(Jvm *jvm, void *stack) {            // ItemUtils.isSword(stack)
    void *item = stack ? java_call_item_stack_get_item(jvm, stack) : nullptr;
    return item && item_sword(jvm, item);
}

// ---- conditions ----
static V3a eyes(Ctx *ctx) {
    V3a p = java_get_entity_pos_x(ctx->jvm, ctx->player);
    return java_variant(ctx->jvm) ? p : vec3_add_eye_height(p);
}
// PlayerUtils.awayFromPlayer: further than a block and not facing us (within 90 degrees).
static bool away_from_us(Ctx *ctx, void *other, V3a other_pos, V3a our_pos, double dist2) {
    if (dist2 <= 1.0) return false;
    float yaw = rot_look_at(other_pos, our_pos).yaw;
    return __builtin_fabsf(wrap_angle(yaw - get_entity_rotation(ctx->jvm, other).yaw)) > 90.0f;
}
static bool enemy_in_range(Ctx *ctx) {
    if (range.value >= range.max - .001f) return true;            // "infinite"
    Jvm *jvm = (Jvm *)ctx->jvm;
    void *list = java_get_world_player_entities(jvm, ctx->world);
    if (!list) return false;
    V3a eye = eyes(ctx), feet = java_get_entity_pos_x(jvm, ctx->player);
    double reach = range.value, centre = (reach + 1.2) * (reach + 1.2);
    int skip = FLAG_BOT | FLAG_FRIEND | (ignore_teammates.value ? FLAG_TEAMMATE : 0);
    int n = java_call_list_size(jvm, list);
    for (int i = 0; i < n; i++) {
        void *other = java_call_list_get(jvm, list, i);
        if (!other || (*jvm->env)->IsSameObject(jvm->env, (jobject)ctx->player, (jobject)other)) continue;
        if (entity_flags_has(jvm, other, skip)) continue;
        if (!(java_call_entity_living_base_get_health(jvm, other) > 0.0f)) continue;
        V3a pos = java_get_entity_pos_x(jvm, other);
        double d2 = vec3_distance_sq(feet, pos);
        if (d2 > centre) continue;
        if (disable_chasing.value && away_from_us(ctx, other, pos, feet, d2)) continue;
        AB box = aabb_expand(java_get_axis_aligned_bb_min_x(jvm, java_get_entity_bounding_box(jvm, other)), 0.1);
        if (vec3_distance_sq(eye, aabb_clamp_point(box, eye)) > reach * reach) continue;
        return true;
    }
    return false;
}
// PlayerUtils.targetMatches, players only: the crosshair entity or the client's combat target.
static bool targeting(Ctx *ctx) {
    void *hit = java_get_minecraft_object_mouse_over(ctx->jvm, ctx->minecraft);
    if (hit && java_get_moving_object_position_type_ordinal(ctx->jvm, hit) == HIT_ENTITY &&
        java_jni_is_instance_of_entity_other_player_mp(ctx->jvm, java_get_moving_object_position_entity_hit(ctx->jvm, hit)))
        return true;
    return ((CombatTarget *)ctx->target)->ent != nullptr;
}
static bool conditions(Ctx *ctx, double now, bool left, bool right) {
    if (only_targeting.value && !targeting(ctx)) return false;
    if (only_left.value && !(left || now - last_left_click < .22)) return false;      // PlayerUtils.isClicking
    if (only_right.value && !right) return false;
    return enemy_in_range(ctx);
}

// ---- the fake block animation (B4: isBlocking() true and an item use count while fakeBlocking) ----
static void show_fake(Ctx *ctx, bool on) {
    if (on) {
        fake_count = fake_shown && fake_count > 1 ? fake_count - 1 : 72000;
        java_set_entity_player_item_in_use_count(ctx->jvm, ctx->player, fake_count);
        fake_shown = true;
    } else if (fake_shown) {
        if (!java_call_entity_player_is_using_item(ctx->jvm, ctx->player)) java_set_entity_player_item_in_use_count(ctx->jvm, ctx->player, 0);
        fake_shown = false;
        fake_count = 72000;
    }
}

// ---- hooks, called from auto_block.cpp while the style is Raven B4 ----
extern "C" void raven_auto_block_stop(Ctx *ctx) {             // onDisable, a style change or leaving the world
    stop_lag();
    __atomic_store_n(&start_pending, 0, __ATOMIC_SEQ_CST);
    __atomic_store_n(&knockback_pending, 0, __ATOMIC_SEQ_CST);
    bool usable = ctx && ctx->jvm && ctx->minecraft;
    if (key_ours && usable) release(ctx);
    if (fake_shown && usable && ctx->player) show_fake(ctx, false);
    key_ours = fake_shown = false;
    core.hold_ticks = core.cooldown_ticks = 0;
    core.had_sword = false;
}

// Start of the tick (event 0), before the game handles keys and clicks: bookkeeping only.
extern "C" void raven_auto_block_tick(Ctx *ctx) {
    if (!ctx->in_game || !ctx->player || !ctx->world) {
        raven_auto_block_stop(ctx);
        return;
    }
    reflect(ctx);
    __atomic_store_n(&own_entity_id, java_get_entity_entity_id(ctx->jvm, ctx->player), __ATOMIC_SEQ_CST);
    void *hit = java_get_minecraft_object_mouse_over(ctx->jvm, ctx->minecraft);
    __atomic_store_n(&looking_at_block, (unsigned char)(hit && java_get_moving_object_position_type_ordinal(ctx->jvm, hit) == HIT_BLOCK), __ATOMIC_SEQ_CST);
    // onKnockback ran on the network thread in B4. The key it lets go of is read by the game in this tick's key
    // handling, which comes after this point, so letting go here is seen by the game at the same moment.
    unsigned char expected = 1;
    if (__atomic_compare_exchange_n(&knockback_pending, &expected, 0, false, __ATOMIC_SEQ_CST, __ATOMIC_SEQ_CST))
        if (raven_block_knockback(core, settings()).release) release(ctx);
}

// After the player's update has sent its movement packet (event 0x12): B4's onPostMotion.
extern "C" void raven_auto_block_post_motion(Ctx *ctx) {
    if (!ctx->in_game || !ctx->player || !ctx->world) return;
    double now = time_now();
    if (__atomic_exchange_n(&flush_pending, 0, __ATOMIC_SEQ_CST) && __atomic_load_n(&lagging, __ATOMIC_SEQ_CST)) stop_lag();
    if (__atomic_exchange_n(&start_pending, 0, __ATOMIC_SEQ_CST)) {
        __atomic_store_n(&lag_until_ms, now_ms() + (long long)(int)lag_duration.value, __ATOMIC_SEQ_CST);
        __atomic_store_n(&lagging, 1, __ATOMIC_SEQ_CST);
    }
    Mouse *mouse = (Mouse *)ctx->key_state_table;
    bool left = mouse->lmb & 1, right = mouse->rmb & 1;
    bool sword = item_sword(ctx->jvm, item_held_hotbar_slot(ctx->jvm, ctx->player));
    RavenBlockInput in = {};
    in.can_block = sword && !java_minecraft_has_screen(ctx->jvm, ctx->minecraft);
    in.conditions = in.can_block && conditions(ctx, now, left, right);
    in.hurt_time = java_get_entity_living_base_hurt_time(ctx->jvm, ctx->player);
    in.right = right;
    in.sword = sword;
    RavenBlockOutput out = raven_block_step(core, settings(), in, random_below);
    if (out.release) release(ctx);
    if (out.press) press(ctx);
    show_fake(ctx, out.fake && sword);
}

// Every incoming packet (network thread): B4's onKnockback, for our own S12 (PacketUtils.isKnockback).
extern "C" void raven_auto_block_received(void *jvm, void *packet) {
    void *s12 = java_jni_is_instance_of_s12_packet_entity_velocity(jvm, packet);
    if (!s12 || java_get_s12_packet_entity_velocity_entity_id(jvm, s12) != __atomic_load_n(&own_entity_id, __ATOMIC_SEQ_CST)) return;
    int y = java_get_s12_packet_entity_velocity_motion_y(jvm, s12);
    if (y > 0 && y < 4500) __atomic_store_n(&knockback_pending, 1, __ATOMIC_SEQ_CST);
}

// Every outgoing packet (network thread): B4's onSendPacket, and its PacketQueue. True: hold it.
extern "C" bool raven_auto_block_packet(void *jvm_handle, void *packet) {
    Jvm *jvm = (Jvm *)jvm_handle;
    if (__atomic_load_n(&lagging, __ATOMIC_SEQ_CST)) {
        if (now_ms() >= __atomic_load_n(&lag_until_ms, __ATOMIC_SEQ_CST)) {        // the render-tick check
            stop_lag();
            return false;
        }
        if (void *c02 = java_jni_is_instance_of_c02_packet_use_entity(jvm, packet)) {
            if (flush_attack.value && attack_packet(jvm, c02)) __atomic_store_n(&flush_pending, 1, __ATOMIC_SEQ_CST);
        } else if (void *c08 = java_jni_is_instance_of_c08_packet_player_block_placement(jvm, packet)) {
            if (flush_item.value && !sword_stack(jvm, java_get_c08_packet_player_block_placement_stack(jvm, c08)))
                __atomic_store_n(&flush_pending, 1, __ATOMIC_SEQ_CST);
        }
        return true;                                   // waits with the others until the flush or the time is up
    }
    void *c08 = java_jni_is_instance_of_c08_packet_player_block_placement(jvm, packet);
    if (c08 && use_item_packet(jvm, c08) && sword_stack(jvm, java_get_c08_packet_player_block_placement_stack(jvm, c08)) &&
        raven_roll_lag(core, lag_chance.value))
        __atomic_store_n(&start_pending, 1, __ATOMIC_SEQ_CST);       // the lag starts at the next post-motion
    return false;
}

// A left click (clickMouse): ClickUtils.lastLeftClick, for "Only while left clicking".
extern "C" void raven_auto_block_left_click() { last_left_click = time_now(); }
