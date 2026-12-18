// Refuses an injection that the JVM could not undo.
//
// Every injection retransforms the hooked classes twice (hooks in, then the original back on unload). On some
// classes HotSpot's constant-pool merge keeps entries it cannot match, so the pool grows with every cycle, by a
// factor of about 3 each time (seen on Fabric 1.8.9: Entity's class file 74786 -> ... -> 133873 -> 251971 bytes
// over ten injections into one game). Past 65535 merged entries RetransformClasses fails with
// JVMTI_ERROR_INTERNAL (113) — in the middle of the install, with some classes hooked and the others not, and
// the unload cannot restore the class either, so the client stays half loaded until the game crashes.
//
// The ClassFileLoadHook records the constant-pool count of each hooked class it sees, in an environment variable
// of the game process (it outlives the DLL between injections). Before the next install touches anything, the
// growth of the last cycle predicts the next merge; if it would come near the limit the injection stops cleanly
// and asks for a restart of the game instead.
#include "slinky/engine.h"
#include "slinky/win32.h"

extern "C" void slinky_logf(const char *fmt, ...);
typedef DWORD(WINAPI *GetEnvF)(const char *, char *, DWORD);
typedef BOOL(WINAPI *SetEnvF)(const char *, const char *);
typedef int(WINAPI *MessageBoxF)(HWND, const char *, const char *, UINT);

enum { CLASSES = 9 };
static const long LIMIT = 60000;      // HotSpot's limit is 65535 entries; keep some room

static void *kernel(const char *name) { return GetProcAddress(GetModuleHandleA("kernel32"), name); }
static void var_name(char *out, int index) {
    const char *p = "SLINKY_CP_HISTORY_";
    int n = 0;
    while (p[n]) { out[n] = p[n]; n++; }
    out[n++] = (char)('0' + index);
    out[n] = 0;
}
static long parse(const char *&s) {
    long v = 0;
    while (*s == ' ') s++;
    while (*s >= '0' && *s <= '9') v = v * 10 + (*s++ - '0');
    return v;
}
// prev, last: the counts the two installs before saw (0: none)
static void read_history(int index, long *prev, long *last) {
    *prev = *last = 0;
    GetEnvF get = (GetEnvF)kernel("GetEnvironmentVariableA");
    if (!get) return;
    char name[32], value[64];
    var_name(name, index);
    DWORD n = get(name, value, sizeof value);
    if (!n || n >= sizeof value) return;
    const char *s = value;
    *prev = parse(s);
    *last = parse(s);
}
static int put(char *out, long v) {
    char digits[16];
    int n = 0, w = 0;
    do digits[n++] = (char)('0' + v % 10), v /= 10; while (v);
    while (n) out[w++] = digits[--n];
    return w;
}

// Called by the ClassFileLoadHook with the bytes the JVM hands in (the class as it is now).
extern "C" void retransform_guard_record(int index, const unsigned char *data, int len) {
    if (index < 0 || index >= CLASSES || !data || len < 10) return;
    long count = (long)data[8] << 8 | data[9];
    long prev, last;
    read_history(index, &prev, &last);
    if (count == last) return;
    SetEnvF set = (SetEnvF)kernel("SetEnvironmentVariableA");
    if (!set) return;
    char name[32], value[40];
    var_name(name, index);
    int w = put(value, last);
    value[w++] = ' ';
    w += put(value + w, count);
    value[w] = 0;
    set(name, value);
}

// Before the install: 0, or an error when an injection would overflow a class's constant pool.
extern "C" int retransform_guard_check() {
    for (int i = 0; i < CLASSES; i++) {
        long prev, last;
        read_history(i, &prev, &last);
        if (!prev || last <= prev) continue;
        // The next install sees about last + 3d, and its merge adds about 9d more.
        long growth = last - prev, predicted = last + 12 * growth;
        if (predicted < LIMIT) continue;
        slinky_logf("retransform guard: class %d constant pool %ld (+%ld last time); the next merge would reach ~%ld of 65535 entries. "
                    "Refusing to inject: restart Minecraft first.", i, last, growth, predicted);
        MessageBoxF box = (MessageBoxF)GetProcAddress(GetModuleHandleA("user32"), "MessageBoxA");
        if (box)
            box(nullptr,
                "Slinky has been injected and unloaded too many times in this Minecraft session.\n\n"
                "Java can't hook the game's classes again without crashing, so Slinky stopped before changing anything.\n"
                "Restart Minecraft, then inject again.",
                "Slinky", 0x30 /* MB_ICONWARNING */ | 0x40000 /* MB_TOPMOST */);
        return 0x7f0;
    }
    return 0;
}
