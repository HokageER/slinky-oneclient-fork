// Raven B4's AutoBlock timing (OpenB4 AutoBlockModule.onPostMotion / onKnockback / rollLag), without the game.
// Included by auto_block_raven.cpp and by its test harness, so both run the same code.
//
// Times are milliseconds turned into ticks the way B4 does: ceil((int)ms / 50).

struct RavenBlockSettings {
    float max_hurt_ms, max_hold_ms, random_hold_ms, cooldown_ms, lag_chance;
    bool force_animation, only_right;
};
struct RavenBlockCore { int hold_ticks, cooldown_ticks, lag_accumulator; bool had_sword; };
struct RavenBlockInput {
    bool can_block;          // a sword in hand and no screen open
    bool conditions;         // the "only while ..." conditions and an enemy in range
    int hurt_time;           // the player's hurt time, 10 on the tick of being hit
    bool right, sword;       // right mouse button held, holding a sword
};
struct RavenBlockOutput { bool press, release, fake; };

static int raven_ticks(float ms) { int whole = (int)ms; return whole / 50 + (whole % 50 > 0); }

static void raven_release(RavenBlockCore &c, const RavenBlockSettings &s, RavenBlockOutput &out) {
    out.release = true;
    if (s.cooldown_ms > 0) c.cooldown_ticks = raven_ticks(s.cooldown_ms);
}

// One tick. `random(n)` gives 0 .. n - 1.
template <typename Random>
static RavenBlockOutput raven_block_step(RavenBlockCore &c, const RavenBlockSettings &s, const RavenBlockInput &in, Random random) {
    RavenBlockOutput out = {};
    bool manual = in.right && !s.only_right;
    bool keep_held = in.right && (!s.only_right || !in.sword);
    bool hurt_ok = in.hurt_time <= raven_ticks(s.max_hurt_ms);
    bool block;
    if (!s.force_animation) {
        block = in.can_block && hurt_ok && in.conditions;
    } else {
        out.fake = in.can_block && in.conditions;
        block = out.fake && hurt_ok;
    }
    if (c.cooldown_ticks > 0) --c.cooldown_ticks;
    if (c.hold_ticks > 0) {
        --c.hold_ticks;
        if (!block || c.hold_ticks == 0) {
            c.hold_ticks = 0;
            if (!keep_held) raven_release(c, s, out);
        }
    } else if (block && !manual && c.cooldown_ticks == 0) {
        int extra = 0;
        if (s.random_hold_ms > 0) {
            int n = raven_ticks(s.random_hold_ms);
            int a = random(n + 1), b = random(n + 1);
            extra = a < b ? a : b;
        }
        c.hold_ticks = raven_ticks(s.max_hold_ms) + extra;
        out.press = true;
    }
    if (s.only_right && in.right && !in.sword && c.had_sword) out.press = true;
    c.had_sword = in.sword;
    return out;
}

// Our knockback arrived: let go at once.
static RavenBlockOutput raven_block_knockback(RavenBlockCore &c, const RavenBlockSettings &s) {
    RavenBlockOutput out = {};
    if (c.hold_ticks > 0) {
        c.hold_ticks = 0;
        raven_release(c, s, out);
    }
    return out;
}

// A sword block went out: lag this time? Not random: 25% lags exactly every fourth block.
static bool raven_roll_lag(RavenBlockCore &c, float chance) {
    if (chance <= 0) return false;
    if ((c.lag_accumulator += (int)chance) >= 100) {
        c.lag_accumulator -= 100;
        return true;
    }
    return false;
}
