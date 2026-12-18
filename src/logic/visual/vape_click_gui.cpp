// Vape v4's ClickGUI as a style of the GUI module: layout, drawing and input.
//
// Follows OpenVape 4.21 (CC0): gui/frames (ClientSettingsSearchFrame, CategoryFrame), gui/components (ModuleComponent,
// ToggleComponent, SliderComponent, DropdownComponent) and ThemeColors. Unlike the Raven style this is drawn here,
// with NanoVG, on the GUI's own HUD frame: Vape's Proxima Nova and its icons are embedded (vape_assets.inc).
//
// One layout unit is `scale` pixels, like a Minecraft GUI pixel at that GUI scale. Clicks are matched against the
// areas of the previous frame. Module settings come from the modules' own settings functions: while `collecting`,
// the W_* widgets report here instead of drawing (raven_click_gui_collect forwards them).
#include "slinky/engine.h"
#include "slinky/gui_state.h"
#include "slinky/myau_style.h"
#include "slinky/raven_click_gui.h"
#include "slinky/vape_click_gui.h"
#include "slinky/slider_typing.h"
#include "slinky/module_priority.h"
#include "nanovg.h"
#include "vape_assets.inc"

// ---- engine ----
namespace {
struct Toggle { void *reserved[2]; const char *label; unsigned char value, saved, padding[6]; };
struct Slider { void *reserved[2]; const char *label, *format; float step, scale, min, max, value, saved; };
struct Choice { void *reserved[3]; const char *label; unsigned count, padding; const char **names; unsigned value, saved; unsigned char optional, tail[7]; };
struct Range { void *reserved[3]; const char *label, *format, *range_format; float step, scale, min, max, low, high; };
struct Rgb { float r, g, b; };
struct Colour { const char *label; Rgb value, saved; };
typedef void (*CharFilter)(char *buf, char character);
struct ListOps {
    void *ctx;
    unsigned long long (*count)(void *ctx);
    const char *(*name)(void *ctx, unsigned long long i);
    Rgb *(*colour)(void *ctx, unsigned long long i);
    void (*add)(void *ctx, const char *name, Rgb *colour);
    void (*remove)(void *ctx, unsigned long long i);
    void (*clear)(void *ctx);
};
struct List {
    const char *label, *popup_title; CharFilter filter; int kind, padding; ListOps ops;
    void (*get_candidates)(const char ***names, unsigned long long *count); unsigned char changed;
};
static_assert(__builtin_offsetof(List, get_candidates) == 0x58, "list setting");
struct Module {
    const char *name, *description; int category; unsigned char enabled, source, padding_16[2]; unsigned flags;
    int key; unsigned char hold; char padding_21[0x1d7]; void (*settings)(void *gui, void *window);
};
static_assert(__builtin_offsetof(Module, settings) == 0x1f8, "module descriptor");
enum { NO_BIND = 1, NO_TOGGLE = 2, NO_HOLD = 8 };
struct Manager { Module **mods; unsigned long long count; struct { Module **list; unsigned long long n; } cat[5]; };
struct Profile { const char *name, *end; char description[0x28]; int key, padding; };
struct ProfileEvent { int type, padding; union { const char *name; int code; }; union { int kind; const char *message; }; char rest[0x30]; };
struct ConfirmedAction { GuiState *gui; void *module_manager, *profile_list; char *name; int kind; };
enum { PROFILE_LOAD, PROFILE_SAVE, PROFILE_FOLDER, PROFILE_DELETE };
struct Window { NVGcontext *ig; double t; void *pad; float w, h, scale; };
}

extern "C" char java_natives_world_module_manager[], gui_module_descriptor[], gui_state_block[];
extern "C" void *init_profile_list;
extern "C" void *pGlGenerateMipmap;
extern "C" void slinky_logf(const char *fmt, ...);
FN(void, set_profile_dirty, (unsigned char v));
FN(unsigned char, get_profile_dirty, ());
FN(const char *, get_saved_string, ());
FN(bool, queue_module_toggle, (void *manager, void *module, unsigned char enabled));
FN(void, set_module_bind, (void *module, int key));
FN(void, bind_profile_to_key, (void *profile, int key));
FN(Profile *, profile_array, (void *profiles, unsigned long long *count));
FN(int, load_profiles, (void *profiles));
FN(int, save_profile, (const char *name, bool overwrite, void *manager));
FN(void, run_confirmed_profile_action, (void *action));
FN(void, dispatch_event, (void *manager, void *event));
FN(void, request_unload, (GuiState *gui));
FN(void, close_popup_now, (void *gui));
FN(void, reset_drag_state, (void *gui));
FN(const char *, mouse_button_name, (int key));
FN(void, file_name_text_filter, (char *buf, char character));
FN(void, numeric_text_filter, (char *buf, char character));
FN(void, hex_colour_text_filter, (char *buf, char character));
FN(void *, libc_malloc, (unsigned long long n));
FN(double, time_now, ());
#define MODULES ((Manager *)java_natives_world_module_manager)
#define GUI_MODULE ((Module *)gui_module_descriptor)
enum { KEY_BACKSPACE = 0x53, KEY_ENTER = 0x55, KEY_ESCAPE = 0x57, KEY_COUNT = 0x68 };

// ---- settings: on the GUI module's page while the style is Vape ----
static Slider vape_scale = {{}, "Scale", "%.1fx", .1f, 1, 1, 4, 2, 2};
static Colour accent = {"Accent", {5 / 255.f, 134 / 255.f, 105 / 255.f}, {5 / 255.f, 134 / 255.f, 105 / 255.f}};
static Toggle allow_movement = {{}, "Allow movement", 1, 1, {}};
static Toggle descriptions = {{}, "Descriptions", 1, 1, {}};
static Toggle reset_positions = {{}, "Reset positions", 0, 0, {}};       // a button: switches itself off again

extern "C" void vape_click_gui_settings(void *gui, void *window) {
    W_slider(window, gui, &vape_scale);
    W_color(window, gui, &accent);
    W_bool(window, gui, &allow_movement);
    W_bool(window, gui, &descriptions);
    W_bool(window, gui, &reset_positions);
}

// ---- textures, in the order of vape_textures ----
enum { T_LOGO, T_V4, T_COMBAT, T_RENDER, T_UTILITY, T_WORLD, T_INVENTORY, T_MINIGAMES, T_OTHER, T_PROFILES, T_SETTINGS, T_SEARCH,
       T_EXPAND, T_DOTS, T_UP, T_DOWN, T_CLOSE, T_REARRANGE, T_TOGGLEDOT, T_NOTCH, T_BACK, T_TRASH, T_ADD, T_EDIT, T_COUNT };
static_assert(sizeof vape_textures / sizeof *vape_textures == T_COUNT, "texture table");
static NVGcontext *vg, *loaded_for;
static int textures[T_COUNT], font, font_bold;
static float tex_w[T_COUNT], tex_h[T_COUNT];
static bool load_failed;

static void load(NVGcontext *v) {
    vg = v;
    if (loaded_for == v) return;
    loaded_for = v;
    int flags = pGlGenerateMipmap ? NVG_IMAGE_GENERATE_MIPMAPS : 0;      // the icons are drawn at a third of their size
    for (int i = 0; i < T_COUNT; i++) {
        textures[i] = nvgCreateImageMem(v, flags, (unsigned char *)vape_textures[i].data, (int)vape_textures[i].size);
        int w = 1, h = 1;
        if (textures[i] > 0) nvgImageSize(v, textures[i], &w, &h);
        tex_w[i] = (float)w;
        tex_h[i] = (float)h;
    }
    font = nvgFindFont(v, "vape-proxima");
    if (font < 0) font = nvgCreateFontMem(v, "vape-proxima", (unsigned char *)vape_font_proxima, sizeof vape_font_proxima, 0);
    font_bold = nvgFindFont(v, "vape-proxima-bold");
    if (font_bold < 0) font_bold = nvgCreateFontMem(v, "vape-proxima-bold", (unsigned char *)vape_font_proxima_bold, sizeof vape_font_proxima_bold, 0);
    if (font_bold < 0) font_bold = font;
    load_failed = font < 0;
    if (load_failed) slinky_logf("vape: font failed to load, the GUI keeps the Default style");
}

// ---- theme (ThemeColors) ----
static NVGcolor grey(int v, int a = 255) { return nvgRGBA((unsigned char)v, (unsigned char)(v - 1 < 0 ? 0 : v - 1), (unsigned char)v, (unsigned char)a); }
#define C_FRAME grey(26)           // i: frames and rows
#define C_LIGHT grey(31)           // m: hovered, open and dividers
#define C_DEEP nvgRGBA(20, 20, 20, 255)            // r: the settings under a module
#define C_TEXT nvgRGBA(163, 163, 163, 255)         // Z
#define C_BRIGHT nvgRGBA(209, 209, 209, 255)       // A
#define C_ARROW nvgRGBA(122, 122, 122, 255)        // W
#define C_OFF grey(54)                             // K: a toggle that is off
#define C_LINE grey(54, 128)                       // l: outlines, underlines, tracks
#define C_HIDDEN grey(89)                          // h
#define C_BOX grey(37)                             // S: boxes
#define C_RED nvgRGBA(230, 76, 76, 255)
static NVGcolor accent_colour() { return nvgRGBf(accent.value.r, accent.value.g, accent.value.b); }
static NVGcolor accent_light() {
    auto up = [](float c) { c += 30 / 255.f; return c > 1 ? 1 : c; };
    return nvgRGBf(up(accent.value.r), up(accent.value.g), up(accent.value.b));
}
static NVGcolor on_accent() {                    // text on the accent: grey that stands out from it
    float l = .299f * accent.value.r + .587f * accent.value.g + .114f * accent.value.b;
    return l > .62f ? grey(30) : grey(232);
}
static NVGcolor mix(NVGcolor a, NVGcolor b, float t) { return nvgLerpRGBA(a, b, t < 0 ? 0 : t > 1 ? 1 : t); }
static NVGcolor fade(NVGcolor c, float alpha) { c.a *= alpha; return c; }
// Vape renders Proxima at int(16 * scale) - 1 pixels and draws it at 0.6.
static float font_size(float scale) { return .6f * (float)((int)(16 * scale) - 1); }

// ---- drawing ----
static void fill_rect(float x, float y, float w, float h, NVGcolor c) {
    if (w <= 0 || h <= 0) return;
    nvgBeginPath(vg);
    nvgRect(vg, x, y, w, h);
    nvgFillColor(vg, c);
    nvgFill(vg);
}
static void fill_round(float x, float y, float w, float h, float r, NVGcolor c) {
    if (w <= 0 || h <= 0) return;
    nvgBeginPath(vg);
    nvgRoundedRect(vg, x, y, w, h, r);
    nvgFillColor(vg, c);
    nvgFill(vg);
}
static void stroke_round(float x, float y, float w, float h, float r, float width, NVGcolor c) {
    nvgBeginPath(vg);
    nvgRoundedRect(vg, x, y, w, h, r);
    nvgStrokeWidth(vg, width);
    nvgStrokeColor(vg, c);
    nvgStroke(vg);
}
static void circle(float cx, float cy, float r, NVGcolor c) {
    nvgBeginPath(vg);
    nvgCircle(vg, cx, cy, r);
    nvgFillColor(vg, c);
    nvgFill(vg);
}
static void shadow(float x, float y, float w, float h, float r, float blur, float alpha) {
    NVGpaint p = nvgBoxGradient(vg, x, y + 1, w, h, r, blur, nvgRGBA(0, 0, 0, (unsigned char)(152 * alpha)), nvgRGBA(0, 0, 0, 0));
    nvgBeginPath(vg);
    nvgRect(vg, x - blur, y - blur, w + blur * 2, h + blur * 2);
    nvgRoundedRect(vg, x, y, w, h, r);
    nvgPathWinding(vg, NVG_HOLE);
    nvgFillPaint(vg, p);
    nvgFill(vg);
}
// An icon, tinted. Vape's icons are white on transparent.
static void icon(int t, float x, float y, float w, float h, NVGcolor c) {
    if (textures[t] <= 0 || w <= 0 || h <= 0) return;
    NVGpaint p = nvgImagePattern(vg, x, y, w, h, 0, textures[t], 1);
    p.innerColor = p.outerColor = c;
    nvgBeginPath(vg);
    nvgRect(vg, x, y, w, h);
    nvgFillPaint(vg, p);
    nvgFill(vg);
}
static void icon_scaled(int t, float x, float y, float divide, NVGcolor c) { icon(t, x, y, tex_w[t] / divide, tex_h[t] / divide, c); }
static float text_width(const char *s, float size, const char *end = nullptr, int face = -1) {
    nvgFontFaceId(vg, face < 0 ? font : face);
    nvgFontSize(vg, size);
    return nvgTextBounds(vg, 0, 0, s, end, nullptr);
}
// The text is centred on cy.
static float text(float x, float cy, const char *s, float size, NVGcolor c, int align = NVG_ALIGN_LEFT, const char *end = nullptr, int face = -1) {
    if (!s) return x;
    nvgFontFaceId(vg, face < 0 ? font : face);
    nvgFontSize(vg, size);
    nvgTextAlign(vg, align | NVG_ALIGN_MIDDLE);
    nvgFillColor(vg, c);
    return nvgText(vg, x, cy + size * .06f, s, end);
}

// ---- time and animations ----
static double now, dt;
namespace {
struct Fold {                                    // something that opens and closes with an animation
    bool open; double since;
    void flip() { open = !open; since = now; }
    float progress(double duration = .2) const {
        double t = since > 0 ? (now - since) / duration : 1;
        if (t >= 1) return open ? 1 : 0;
        double rest = 1 - (t < 0 ? 0 : t), eased = 1 - rest * rest * rest;
        return (float)(open ? eased : 1 - eased);
    }
    bool shown(double duration = .2) const { return open || (since > 0 && now - since < duration); }
};
}
namespace {
struct Entry { const void *key; Fold fold; };
}
static Entry *entry(const void *key) {
    static Entry entries[512], spare;
    for (Entry &e : entries) {
        if (!e.key) e.key = key;
        if (e.key == key) return &e;
    }
    spare = {};
    return &spare;
}
// A value that eases towards its goal, kept per key and slot.
static float ease(const void *key, int slot, float goal, float rate = 14) {
    static struct { const void *key; int slot; float v; } table[1024];
    unsigned long long h = ((unsigned long long)key * 0x9e3779b97f4a7c15ull + (unsigned)slot) >> 20;
    for (unsigned i = 0; i < 1024; i++) {
        auto &e = table[(h + i) & 1023];
        if (!e.key) { e.key = key; e.slot = slot; e.v = goal; return goal; }
        if (e.key != key || e.slot != slot) continue;
        double k = dt * rate;
        e.v += (goal - e.v) * (float)(k > 1 ? 1 : k);
        if (__builtin_fabsf(goal - e.v) < .002f) e.v = goal;
        return e.v;
    }
    return goal;
}

// ---- frames ----
enum { F_MAIN, F_COMBAT, F_RENDER, F_UTILITY, F_WORLD, F_INVENTORY, F_MINIGAMES, F_OTHER, F_PROFILES, F_PRIORITY, F_SETTINGS, FRAMES };
static const float WIDTH = 110, HEADER = 18, NAV = 20, MODULE_ROW = 20;
namespace {
struct Frame { const char *title, *key; int icon; Slider x, y; Toggle open, collapsed; float scroll, scroll_goal, content, left, top; };
}
#define PLACE {{}, 0, 0, 0, 1, -1, 16000, -1, -1}
#define FLAG(v) {{}, 0, v, v, {}}
static Frame frames[FRAMES] = {
    {"GUI", "main", T_LOGO, PLACE, PLACE, FLAG(1), FLAG(0)},        {"Combat", "combat", T_COMBAT, PLACE, PLACE, FLAG(0), FLAG(0)},
    {"Render", "render", T_RENDER, PLACE, PLACE, FLAG(0), FLAG(0)}, {"Utility", "utility", T_UTILITY, PLACE, PLACE, FLAG(0), FLAG(0)},
    {"World", "world", T_WORLD, PLACE, PLACE, FLAG(0), FLAG(0)},    {"Inventory", "inventory", T_INVENTORY, PLACE, PLACE, FLAG(0), FLAG(0)},
    {"Minigames", "minigames", T_MINIGAMES, PLACE, PLACE, FLAG(0), FLAG(0)}, {"Other", "other", T_OTHER, PLACE, PLACE, FLAG(0), FLAG(0)},
    {"Profiles", "profiles", T_PROFILES, PLACE, PLACE, FLAG(0), FLAG(0)}, {"Priority", "priority", T_REARRANGE, PLACE, PLACE, FLAG(0), FLAG(0)},
    {"Settings", "settings", T_SETTINGS, PLACE, PLACE, FLAG(0), FLAG(0)}};
static int order[FRAMES] = {0, 1, 2, 3, 4, 5, 6, 7, 8, 9, 10};      // back to front
static void to_front(int f) {
    for (int i = 0; i + 1 < FRAMES; i++)
        if (order[i] == f) { order[i] = order[i + 1]; order[i + 1] = f; }
}

extern "C" void vape_click_gui_visit(void *visitor) {
    R_num(visitor, "vape_scale", &vape_scale);
    R_key(visitor, "vape_accent", &accent);
    R_bool(visitor, "vape_allow_movement", &allow_movement);
    R_bool(visitor, "vape_descriptions", &descriptions);
    for (Frame &f : frames) {
        char name[48];
        log_fmt(name, sizeof name, "vape_%s_x", f.key);
        R_num(visitor, name, &f.x);
        log_fmt(name, sizeof name, "vape_%s_y", f.key);
        R_num(visitor, name, &f.y);
        log_fmt(name, sizeof name, "vape_%s_open", f.key);
        if (&f != &frames[F_MAIN]) R_bool(visitor, name, &f.open);
        log_fmt(name, sizeof name, "vape_%s_collapsed", f.key);
        R_bool(visitor, name, &f.collapsed);
    }
}

// Where each module goes: Vape's own category for the module of that name (OpenVape's module classes), else by
// the client's category.
static const struct { const char *name; int frame; } placement[] = {
    {"Aim Assist", F_COMBAT}, {"Auto Clicker", F_COMBAT}, {"Auto Block", F_COMBAT}, {"Auto Weapon", F_COMBAT}, {"Criticals", F_COMBAT},
    {"Hit Select", F_COMBAT}, {"Knockback Displace", F_COMBAT}, {"Piercing", F_COMBAT}, {"Reach", F_COMBAT}, {"Sprint Reset", F_COMBAT},
    {"Weapons", F_COMBAT}, {"Sprint", F_COMBAT}, {"No Hit Delay", F_COMBAT}, {"Auto Rod", F_COMBAT},
    {"Free Look", F_RENDER}, {"Target HUD", F_RENDER}, {"Anti Debuff", F_RENDER},
    {"Anti Bot", F_UTILITY}, {"Backtrack", F_UTILITY}, {"Blink", F_UTILITY}, {"Clutch", F_UTILITY}, {"Velocity", F_UTILITY},
    {"Knockback Delay", F_UTILITY}, {"Fake Lag", F_UTILITY}, {"Lag Range", F_UTILITY}, {"Teams", F_UTILITY}, {"Friends", F_UTILITY},
    {"Debug", F_UTILITY}, {"Ping Fix", F_UTILITY}, {"Bridge Assist", F_UTILITY}, {"No Use Delay", F_UTILITY}, {"Item Use Fix", F_UTILITY},
    {"No Jump Delay", F_UTILITY},
    {"Auto Tool", F_WORLD}, {"Block In", F_WORLD}, {"Fast Mine", F_WORLD}, {"Fast Place", F_WORLD}, {"Ghost Hand", F_WORLD}, {"Safe Walk", F_WORLD},
    {"Auto Pot", F_INVENTORY}, {"Auto Soup", F_INVENTORY}, {"Inv Manager", F_INVENTORY}, {"Refill", F_INVENTORY},
    {"Bed Plates", F_MINIGAMES},
    {"Hitboxes", F_OTHER}, {"Inv Walk", F_OTHER}, {"Keep Sprint", F_OTHER}, {"Strafe", F_OTHER}, {"Timer", F_OTHER}, {"Timer Range", F_OTHER},
    {"No Item Release", F_OTHER}, {"No Slow", F_OTHER}, {"Instant Stop", F_OTHER}, {"Null Move", F_OTHER}, {"Fast Accel", F_OTHER}};
static char lower(char c) { return c >= 'A' && c <= 'Z' ? c + 32 : c; }
static bool same_name(const char *a, const char *b) {
    while (*a && lower(*a) == lower(*b)) a++, b++;
    return !*a && !*b;
}
static bool contains(const char *s, const char *part) {
    if (!*part) return true;
    for (; s && *s; s++) {
        int k = 0;
        while (part[k] && lower(part[k]) == lower(s[k])) k++;
        if (!part[k]) return true;
    }
    return false;
}
static int frame_of(Module *m) {
    for (auto &p : placement)
        if (m->name && same_name(m->name, p.name)) return p.frame;
    static const int by_category[5] = {F_COMBAT, F_OTHER, F_RENDER, F_WORLD, F_UTILITY};
    return m->category >= 0 && m->category < 5 ? by_category[m->category] : F_OTHER;
}
static int name_order(const char *a, const char *b) {
    for (;; a++, b++) {
        char x = lower(*a), y = lower(*b);
        if (x != y || !x) return x - y;
    }
}
static Module *sorted[256];
static unsigned sorted_n;
static void sort_modules() {
    sorted_n = 0;
    for (unsigned long long i = 0; i < MODULES->count && sorted_n < 256; i++) {
        Module *m = MODULES->mods[i];
        if (!m || m == GUI_MODULE || !m->name) continue;
        unsigned at = sorted_n++;
        while (at && name_order(sorted[at - 1]->name, m->name) > 0) { sorted[at] = sorted[at - 1]; at--; }
        sorted[at] = m;
    }
}

// ---- rows and areas ----
enum Act { A_NONE, A_BODY, A_HEADER, A_COLLAPSE, A_GEAR, A_SEARCH_ICON, A_SEARCH, A_NAV, A_MODULE, A_BIND, A_HOLD, A_LABEL, A_TOGGLE,
           A_SLIDER, A_RANGE, A_CHOICE, A_OPTION, A_COLOUR, A_CHANNEL, A_HEX, A_ENTRY, A_REMOVE, A_ADD, A_CANDIDATE, A_MORE,
           A_PROFILE, A_PROFILE_SAVE, A_PROFILE_DELETE, A_PROFILE_BIND, A_PROFILE_NEW, A_PROFILE_FOLDER,
           A_PRIO_ROW, A_PRIO_REMOVE, A_PRIO_ADD, A_PRIO_RESET, A_UNLOAD, A_BANNER };
namespace {
struct Row { int act; void *target; int index, part; const char *text; int length; };
}
namespace {
struct Area { Row row; int frame; float x1, y1, x2, y2; };
}
static Row rows[2048];
static unsigned row_count;
static Area areas[2048];
static unsigned area_count;
static Row *add_row(int act, void *target, const char *label = nullptr, int index = -1, int part = 0) {
    static Row spare;
    Row *row = row_count < sizeof rows / sizeof *rows ? &rows[row_count++] : &spare;
    *row = {act, target, index, part, label, -1};
    return row;
}
static bool same(const Row &a, const Row &b) { return a.act == b.act && a.target == b.target && a.index == b.index && a.part == b.part; }
static float clip_top, clip_bottom;                         // where the frame being drawn shows its rows
static int drawing;                                        // the frame being drawn
static void area(const Row &row, float x1, float y1, float x2, float y2) {
    if (y1 < clip_top) y1 = clip_top;
    if (y2 > clip_bottom) y2 = clip_bottom;
    if (y2 > y1 && area_count < sizeof areas / sizeof *areas) areas[area_count++] = {row, drawing, x1, y1, x2, y2};
}

// ---- interaction state ----
static float mouse_x, mouse_y;
static int mouse_px, mouse_py;
static bool button;
static int front = -1;                                     // the frame under the mouse, last frame
static struct { Row row; int frame; float dx, dy, x1, x2, scale; } held;          // x1, x2: the track being dragged
static struct { Row row; } bound;                          // waiting for a key
static struct { Row row; char text[0x80]; CharFilter filter; bool replace; } edit;
static struct { int act; const void *key; double until; } armed;
static struct { void *setting; int index; float h, s, v; Rgb seen; } expanded;   // the colour being edited, as HSB
static void *open_choice;                                  // the dropdown that is open
static volatile bool wants_keys;
static bool searching;
static char search_text[0x80];
static double profiles_read;
enum { PRIO_OFF, PRIO_PICK };
static int prio;
static struct { int from; float grab; } prio_drag = {-1, 0};
static float prio_list_top;
static const float PRIO_ROW_H = 18;
static struct { const void *key; double since; const char *text; } tip;

static bool hot(float x1, float y1, float x2, float y2) {
    return drawing == front && !held.row.act && mouse_x >= x1 && mouse_x <= x2 && mouse_y >= y1 && mouse_y <= y2 &&
           mouse_y >= clip_top && mouse_y <= clip_bottom;
}
static void changed(void *setting, int index) {
    if (index >= 0) ((List *)setting)->changed = 1;
    set_profile_dirty(1);
}
static void stop_typing() {
    edit.row = {};
    edit.text[0] = 0;
}
static void start_typing(const Row &row, CharFilter filter) {
    __builtin_memset(edit.text, 0, sizeof edit.text);
    edit.row = row;
    edit.filter = filter;
    edit.replace = false;
}
static void number(char *out, int size, const char *format, float value, float factor) {
    log_fmt(out, size, format ? format : "%.2f", (double)(factor != 0 ? value * factor : value));
}
static void start_typing_number(const Row &row, const char *format, float value, float scale) {
    char s[96];
    start_typing(row, numeric_text_filter);
    number(s, sizeof s, format, value, scale);
    slider_typing_number(edit.text, sizeof edit.text, s);
    edit.replace = true;
}
static bool asking(int act, const void *key) { return armed.act == act && armed.key == key && now < armed.until; }
static bool confirmed(int act, const void *key) {
    bool yes = asking(act, key);
    armed = {act, key, yes ? 0 : now + 3};
    return yes;
}
static const char *caret() { return (long long)(now * 2) & 1 ? "_" : ""; }
static bool typing(const Row &row) { return edit.row.act && same(edit.row, row); }
static void search_filter(char *buf, char c) {
    if (c < 32 || c > 126) return;
    unsigned long long n = __builtin_strlen(buf);
    if (n < 40) { buf[n] = c; buf[n + 1] = 0; }
}
static const char *key_name(int key) {
    const char *s = key ? mouse_button_name(key) : nullptr;
    return s && *s ? s : "None";
}

// ---- colours as hue, saturation, brightness ----
static void to_hsb(Rgb c, float *h, float *s, float *v) {
    float mx = c.r > c.g ? (c.r > c.b ? c.r : c.b) : (c.g > c.b ? c.g : c.b);
    float mn = c.r < c.g ? (c.r < c.b ? c.r : c.b) : (c.g < c.b ? c.g : c.b), d = mx - mn;
    *v = mx;
    *s = mx > 0 ? d / mx : 0;
    if (d <= 0) return;                                    // grey: keep the hue
    float hh = mx == c.r ? (c.g - c.b) / d : mx == c.g ? 2 + (c.b - c.r) / d : 4 + (c.r - c.g) / d;
    hh /= 6;
    *h = hh < 0 ? hh + 1 : hh;
}
static Rgb from_hsb(float h, float s, float v) {
    float x = (h - __builtin_floorf(h)) * 6;
    int sector = (int)x;
    float f = x - (float)sector, p = v * (1 - s), q = v * (1 - s * f), t = v * (1 - s * (1 - f));
    switch (sector) {
    case 1: return {q, v, p};
    case 2: return {p, v, t};
    case 3: return {p, q, v};
    case 4: return {t, p, v};
    case 5: return {v, p, q};
    default: return {v, t, p};
    }
}
static Rgb *colour_at(void *setting, int index) {
    if (index < 0) return &((Colour *)setting)->value;
    List *list = (List *)setting;
    return (unsigned long long)index < list->ops.count(list->ops.ctx) ? list->ops.colour(list->ops.ctx, index) : nullptr;
}
static bool same_rgb(Rgb a, Rgb b) { return a.r == b.r && a.g == b.g && a.b == b.b; }
static void sync_hsb() {                                   // the colour can change elsewhere, e.g. a profile load
    Rgb *c = expanded.setting ? colour_at(expanded.setting, expanded.index) : nullptr;
    if (!c || same_rgb(*c, expanded.seen)) return;
    to_hsb(*c, &expanded.h, &expanded.s, &expanded.v);
    expanded.seen = *c;
}

// ---- collecting the settings of a module ----
static bool collecting;
static void add_colour_rows(void *setting, int index) {
    if (expanded.setting != setting || expanded.index != index) return;
    add_row(A_CHANNEL, setting, "Hue", index, 0);
    add_row(A_CHANNEL, setting, "Saturation", index, 1);
    add_row(A_CHANNEL, setting, "Brightness", index, 2);
    add_row(A_HEX, setting, "Hex", index);
}
static void add_list(List *list) {
    add_row(A_LABEL, nullptr, list->label);
    unsigned long long n = list->ops.count(list->ops.ctx);
    for (unsigned long long i = 0; i < n; i++) {
        add_row(A_ENTRY, list, list->ops.name(list->ops.ctx, i), (int)i);
        if (list->kind == 1) add_colour_rows(list, (int)i);
    }
    add_row(A_ADD, list);
    if (edit.row.act != A_ADD || edit.row.target != list || !list->get_candidates) return;
    const char **names = nullptr;
    unsigned long long count = 0;
    int hits = 0;
    list->get_candidates(&names, &count);
    for (unsigned long long i = 0; names && i < count; i++)
        if (contains(names[i], edit.text) && ++hits <= 8) add_row(A_CANDIDATE, list, names[i], (int)i);
    if (hits > 8) add_row(A_MORE, nullptr, nullptr, hits - 8);
}
extern "C" bool vape_click_gui_collect(int widget, const void *setting) {
    if (!collecting) return false;
    void *target = (void *)setting;
    switch (widget) {
    case RAVEN_LABEL: add_row(A_LABEL, nullptr, (const char *)setting); break;
    case RAVEN_TOGGLE: add_row(A_TOGGLE, target, ((Toggle *)target)->label); break;
    case RAVEN_SLIDER: add_row(A_SLIDER, target, ((Slider *)target)->label); break;
    case RAVEN_RANGE: add_row(A_RANGE, target, ((Range *)target)->label); break;
    case RAVEN_CHOICE: {
        Choice *c = (Choice *)target;
        if (!c->count) break;
        add_row(A_CHOICE, target, c->label);
        if (open_choice == target)
            for (unsigned i = 0; i < c->count; i++) add_row(A_OPTION, target, c->names[i], (int)i);
        break;
    }
    case RAVEN_COLOUR:
        add_row(A_COLOUR, target, ((Colour *)target)->label);
        add_colour_rows(target, -1);
        break;
    case RAVEN_LIST: add_list((List *)target); break;
    }
    return true;
}
static void collect_module(Module *m) {
    row_count = 0;
    if (m->settings) {
        collecting = true;
        m->settings(gui_state_block, nullptr);
        collecting = false;
    }
    if (m->key && !(m->flags & (NO_BIND | NO_HOLD))) add_row(A_HOLD, m, "Hold");
}
static float row_height(const Row &r) {
    switch (r.act) {
    case A_LABEL: return 14;
    case A_SLIDER: case A_RANGE: return 25;
    case A_CHOICE: return 20;
    case A_OPTION: return 14;
    case A_CHANNEL: return 19;
    case A_CANDIDATE: case A_MORE: return 13;
    default: return 15;
    }
}

// ---- settings rows (ToggleComponent, SliderComponent, DropdownComponent) ----
static void pill(float x, float cy, float on, bool hovered) {
    NVGcolor off = hovered ? C_ARROW : C_OFF;
    fill_round(x, cy - 3.5f, 12.5f, 7, 3.5f, mix(off, accent_colour(), on));
    circle(x + 3.5f + on * 5.5f, cy, 2, C_FRAME);
}
static void track(float x1, float x2, float y, float from, float to, bool hovered, bool two) {
    from = from < 0 ? 0 : from > 1 ? 1 : from;
    to = to < 0 ? 0 : to > 1 ? 1 : to;
    float w = x2 - x1;
    fill_round(x1, y - 1, w, 2, 1, C_LINE);
    fill_round(x1 + w * from, y - 1, w * (to - from), 2, 1, accent_colour());
    float r = hovered ? 4 : 3.5f;
    if (two) circle(x1 + w * from, y, r, accent_colour());
    circle(x1 + w * to, y, r, accent_colour());
}
static void hue_track(float x1, float x2, float y) {
    float w = (x2 - x1) / 6;
    for (int i = 0; i < 6; i++) {
        Rgb a = from_hsb(i / 6.f, 1, 1), b = from_hsb((i + 1) / 6.f, 1, 1);
        NVGpaint p = nvgLinearGradient(vg, x1 + w * i, y, x1 + w * (i + 1), y, nvgRGBf(a.r, a.g, a.b), nvgRGBf(b.r, b.g, b.b));
        nvgBeginPath(vg);
        nvgRect(vg, x1 + w * i - (i ? .2f : 0), y - 1.5f, w + (i ? .2f : 0), 3);
        nvgFillPaint(vg, p);
        nvgFill(vg);
    }
}
static void gradient_track(float x1, float x2, float y, NVGcolor a, NVGcolor b) {
    NVGpaint p = nvgLinearGradient(vg, x1, y, x2, y, a, b);
    nvgBeginPath(vg);
    nvgRoundedRect(vg, x1, y - 1.5f, x2 - x1, 3, 1.5f);
    nvgFillPaint(vg, p);
    nvgFill(vg);
}
static void draw_setting(const Row &row, float x, float y, float w) {
    char s[256], value[96], other[96];
    float h = row_height(row), cy = y + h / 2;
    bool over = hot(x, y, x + w, y + h);
    NVGcolor label = over ? C_BRIGHT : C_TEXT;
    float small = font_size(.75f), normal = font_size(.8f);
    switch (row.act) {
    case A_LABEL: {
        const char *t = row.text ? row.text : "";
        text(x + 5, cy + 1, t, font_size(.68f), C_HIDDEN);
        return;
    }
    case A_TOGGLE: case A_HOLD: {
        bool on = row.act == A_HOLD ? ((Module *)row.target)->hold : ((Toggle *)row.target)->value;
        text(x + 5, cy, row.text, normal, label);
        pill(x + w - 16, cy, ease(row.target, 1, on ? 1.f : 0.f), over);
        break;
    }
    case A_SLIDER: {
        Slider *sl = (Slider *)row.target;
        bool t = typing(row);
        number(value, sizeof value, sl->format, sl->value, sl->scale);
        if (t) log_fmt(value, sizeof value, "%s%s", edit.text, caret());
        text(x + 5, y + 7, row.text, small, label);
        text(x + w - 5, y + 7, value, small, t ? accent_colour() : C_TEXT, NVG_ALIGN_RIGHT);
        float span = sl->max - sl->min, at = span != 0 ? (sl->value - sl->min) / span : 0;
        track(x + 6, x + w - 6, y + 17.5f, 0, ease(row.target, 2, at, 20), over, false);
        break;
    }
    case A_RANGE: {
        Range *r = (Range *)row.target;
        bool t = edit.row.act == A_RANGE && edit.row.target == r, low = t && !edit.row.part, high = t && edit.row.part;
        number(value, sizeof value, r->format, r->low, r->scale);
        number(other, sizeof other, r->format, r->high, r->scale);
        log_fmt(s, sizeof s, "%s%s - %s%s", low ? edit.text : value, low ? caret() : "", high ? edit.text : other, high ? caret() : "");
        text(x + 5, y + 7, row.text, small, label);
        text(x + w - 5, y + 7, s, small, t ? accent_colour() : C_TEXT, NVG_ALIGN_RIGHT);
        float span = r->max - r->min;
        track(x + 6, x + w - 6, y + 17.5f, ease(row.target, 2, span != 0 ? (r->low - r->min) / span : 0, 20),
              ease(row.target, 3, span != 0 ? (r->high - r->min) / span : 1, 20), over, true);
        break;
    }
    case A_CHOICE: {
        Choice *c = (Choice *)row.target;
        bool open = open_choice == c;
        unsigned at = c->value < c->count ? c->value : 0;
        log_fmt(s, sizeof s, "%s - %s", row.text, c->names[at]);
        fill_round(x + 5, y + 3, w - 10, 14, 3, open ? C_BOX : C_FRAME);
        stroke_round(x + 5.25f, y + 3.25f, w - 10.5f, 13.5f, 3, .5f, mix(C_LINE, accent_colour(), ease(c, 4, open || over ? 1.f : 0.f)));
        nvgSave(vg);
        nvgIntersectScissor(vg, x + 5, y + 3, w - 22, 14);
        text(x + 10, y + 10, s, normal, open || over ? C_BRIGHT : C_TEXT);
        nvgRestore(vg);
        icon(open ? T_UP : T_DOWN, x + w - 15, y + 8.75f, 5, 2.5f, C_ARROW);
        break;
    }
    case A_OPTION: {
        Choice *c = (Choice *)row.target;
        bool chosen = c->value == (unsigned)row.index;
        fill_rect(x + 5, y, w - 10, h, C_BOX);
        if (over) fill_rect(x + 5, y, w - 10, h, C_LIGHT);
        text(x + 12, cy, row.text, normal, chosen ? accent_colour() : over ? C_BRIGHT : C_TEXT);
        break;
    }
    case A_COLOUR: {
        Rgb &c = ((Colour *)row.target)->value;
        text(x + 5, cy, row.text, normal, label);
        fill_round(x + w - 17, cy - 3.5f, 12, 7, 2, nvgRGBf(c.r, c.g, c.b));
        stroke_round(x + w - 17, cy - 3.5f, 12, 7, 2, .5f, C_LINE);
        break;
    }
    case A_CHANNEL: {
        Rgb *c = colour_at(row.target, row.index);
        if (!c) return;
        sync_hsb();
        float v = row.part == 0 ? expanded.h : row.part == 1 ? expanded.s : expanded.v;
        log_fmt(value, sizeof value, "%d%s", row.part == 0 ? (int)(v * 360 + .5f) : (int)(v * 100 + .5f), row.part == 0 ? "" : "%");
        text(x + 10, y + 6, row.text, small, label);
        text(x + w - 6, y + 6, value, small, C_TEXT, NVG_ALIGN_RIGHT);
        float x1 = x + 10, x2 = x + w - 7, ty = y + 13.5f;
        if (row.part == 0) hue_track(x1, x2, ty);
        else if (row.part == 1) {
            Rgb full = from_hsb(expanded.h, 1, expanded.v), none = from_hsb(expanded.h, 0, expanded.v);
            gradient_track(x1, x2, ty, nvgRGBf(none.r, none.g, none.b), nvgRGBf(full.r, full.g, full.b));
        } else {
            Rgb full = from_hsb(expanded.h, expanded.s, 1);
            gradient_track(x1, x2, ty, nvgRGBf(0, 0, 0), nvgRGBf(full.r, full.g, full.b));
        }
        float hx = x1 + (x2 - x1) * v;
        circle(hx, ty, over ? 3.2f : 2.8f, grey(232));
        circle(hx, ty, over ? 2.2f : 1.8f, nvgRGBf(c->r, c->g, c->b));
        break;
    }
    case A_HEX: {
        Rgb *c = colour_at(row.target, row.index);
        if (!c) return;
        bool t = typing(row);
        if (t) log_fmt(s, sizeof s, "#%s%s", edit.text, caret());
        else log_fmt(s, sizeof s, "#%02X%02X%02X", (int)(c->r * 255 + .5f), (int)(c->g * 255 + .5f), (int)(c->b * 255 + .5f));
        text(x + 10, cy, "Hex", small, label);
        fill_round(x + w - 52, y + 2.5f, 45, 10, 2, C_BOX);
        text(x + w - 29.5f, cy, s, small, t ? accent_colour() : C_TEXT, NVG_ALIGN_CENTER);
        break;
    }
    case A_ENTRY: {
        List *list = (List *)row.target;
        Rgb *c = list->kind == 1 ? colour_at(list, row.index) : nullptr;
        nvgSave(vg);
        nvgIntersectScissor(vg, x, y, w - (c ? 30 : 16), h);
        text(x + 10, cy, row.text, normal, label);
        nvgRestore(vg);
        if (c) fill_round(x + w - 29, cy - 3, 10, 6, 2, nvgRGBf(c->r, c->g, c->b));
        bool on_cross = hot(x + w - 15, y, x + w, y + h);
        icon(T_CLOSE, x + w - 12, cy - 2.75f, 5.5f, 5.5f, on_cross ? C_RED : C_ARROW);
        Row remove = row;
        remove.act = A_REMOVE;
        area(row, x, y, x + w, y + h);
        area(remove, x + w - 15, y, x + w, y + h);
        return;
    }
    case A_ADD: {
        bool t = typing(row);
        icon(T_ADD, x + 9, cy - 2.75f, 5.5f, 5.5f, t ? accent_colour() : over ? C_BRIGHT : C_ARROW);
        if (t) {
            log_fmt(s, sizeof s, "%s%s", edit.text, caret());
            text(x + 19, cy, s, normal, C_BRIGHT);
        } else text(x + 19, cy, "Add", normal, label);
        break;
    }
    case A_CANDIDATE: text(x + 19, cy, row.text, small, label); break;
    case A_MORE:
        log_fmt(s, sizeof s, "+%d more...", row.index);
        text(x + 19, cy, s, small, C_HIDDEN);
        return;
    }
    area(row, x, y, x + w, y + h);
}
static float draw_settings(float x, float y, float w) {             // the rows collected last
    float at = y;
    for (unsigned i = 0; i < row_count; i++) {
        draw_setting(rows[i], x, at, w);
        at += row_height(rows[i]);
    }
    return at - y;
}

// ---- module rows (ModuleComponent) ----
static float draw_module(Module *m, float x, float y, float w) {
    Fold &fold = entry(m)->fold;
    bool over = hot(x, y, x + w, y + MODULE_ROW), picking = prio == PRIO_PICK;
    bool member = picking && priority_is_member(m), allowed = !picking || priority_supported(m);
    float on = ease(m, 0, m->enabled ? 1.f : 0.f, 16), lit = ease(m, 5, over || fold.open ? 1.f : 0.f, 18);
    NVGcolor back = mix(mix(C_FRAME, C_LIGHT, lit), over ? accent_light() : accent_colour(), on);
    NVGcolor name = mix(mix(C_TEXT, C_BRIGHT, lit), on_accent(), on);
    if (!allowed) name = C_HIDDEN;
    fill_rect(x, y, w, MODULE_ROW, back);
    if (on > .01f) fill_rect(x, y + MODULE_ROW - .5f, w, .5f, fade(C_LINE, on));
    if (member) fill_rect(x, y + 2, 1.5f, MODULE_ROW - 4, nvgRGBA(20, 255, 0, 255));
    text(x + 6, y + MODULE_ROW / 2, m->name, font_size(.9f), name);
    icon(T_DOTS, x + w - 9.5f, y + 6.5f, 1.4f, 7, mix(C_ARROW, name, on));
    area({A_MODULE, m}, x, y, x + w, y + MODULE_ROW);
    bool binding = bound.row.act == A_BIND && bound.row.target == m;
    if (!(m->flags & NO_BIND) && (m->key || fold.open || binding)) {
        const char *label = binding ? "..." : m->key ? key_name(m->key) : "Bind";
        float bw = text_width(label, font_size(.7f)) + 7, bx = x + w - 15 - bw;
        bool on_box = hot(bx, y + 4.5f, bx + bw, y + 15.5f);
        fill_round(bx, y + 4.5f, bw, 11, 2, fade(on > .5f ? grey(0, 60) : C_BOX, 1));
        if (binding || on_box) stroke_round(bx, y + 4.5f, bw, 11, 2, .5f, binding ? accent_colour() : C_LINE);
        text(bx + bw / 2, y + 10, label, font_size(.7f), on > .5f ? on_accent() : binding ? C_BRIGHT : C_TEXT, NVG_ALIGN_CENTER);
        area({A_BIND, m}, bx, y + 4.5f, bx + bw, y + 15.5f);
    }
    if (over && m->description && *m->description) { tip.key = m; tip.text = m->description; }
    if (!fold.shown()) return MODULE_ROW;
    collect_module(m);
    float total = 0;
    for (unsigned i = 0; i < row_count; i++) total += row_height(rows[i]);
    float shown = total * fold.progress();
    if (shown <= 0) return MODULE_ROW;
    float top = clip_top, bottom = clip_bottom;
    float y1 = y + MODULE_ROW;
    fill_rect(x, y1, w, shown, C_DEEP);
    nvgSave(vg);
    nvgIntersectScissor(vg, x, y1, w, shown);
    if (y1 > clip_top) clip_top = y1;
    if (y1 + shown < clip_bottom) clip_bottom = y1 + shown;
    draw_settings(x, y1, w);
    clip_top = top;
    clip_bottom = bottom;
    nvgRestore(vg);
    return MODULE_ROW + shown;
}

// ---- frames (CategoryFrame, ClientSettingsSearchFrame) ----
static void nav_button(int target, float x, float y, float w) {
    bool over = hot(x, y, x + w, y + NAV), open = frames[target].open.value;
    float lit = ease(&frames[target], 6, over || open ? 1.f : 0.f, 18);
    fill_rect(x, y, w, NAV, mix(C_FRAME, C_LIGHT, lit));
    NVGcolor c = open ? (over ? accent_light() : accent_colour()) : over ? C_BRIGHT : C_TEXT;
    int t = frames[target].icon;
    float iw = tex_w[t] / 3.1f, ih = tex_h[t] / 3.1f;
    if (t == T_PROFILES || t == T_REARRANGE) iw = ih = 7.5f;
    float shift = target == F_INVENTORY ? -1.f : target == F_OTHER ? 1.f : 0.f;
    icon(t, x + 8 + (7.5f - iw) / 2, y + NAV / 2 - ih / 2 + shift * .5f, iw, ih, c);
    text(x + 19.72f, y + NAV / 2, frames[target].title, font_size(.9f), c);
    float slide = ease(&frames[target], 7, open ? 3.f : 0.f, 14);
    icon(T_EXPAND, x + w - 10 + slide - 3, y + NAV / 2 - 2.5f, 2.5f, 5, C_ARROW);
    area({A_NAV, nullptr, target}, x, y, x + w, y + NAV);
}
static void divider(float x, float y, float w) { fill_rect(x, y, w, 1, C_LIGHT); }
static float draw_main(float x, float y, float w) {
    float at = y;
    divider(x, at, w);
    at += 1;
    if (searching) {
        Row row = {A_SEARCH, nullptr, -1, 0, nullptr, -1};
        bool t = typing(row);
        fill_round(x + 5, at + 3, w - 10, 14, 3, C_BOX);
        if (t) stroke_round(x + 5.25f, at + 3.25f, w - 10.5f, 13.5f, 3, .5f, accent_colour());
        icon(T_SEARCH, x + 9, at + 7, 6, 6, C_ARROW);
        char s[0xa0];
        if (search_text[0] || t) {
            log_fmt(s, sizeof s, "%s%s", search_text, t ? caret() : "");
            text(x + 19, at + 10, s, font_size(.8f), C_BRIGHT);
        } else text(x + 19, at + 10, "Search modules", font_size(.8f), C_HIDDEN);
        area(row, x, at, x + w, at + 20);
        at += 20;
        if (search_text[0]) {
            int hits = 0;
            for (unsigned i = 0; i < sorted_n; i++)
                if (contains(sorted[i]->name, search_text)) { at += draw_module(sorted[i], x, at, w); hits++; }
            if (contains(GUI_MODULE->name ? GUI_MODULE->name : "", search_text)) { at += draw_module(GUI_MODULE, x, at, w); hits++; }
            if (!hits) {
                text(x + w / 2, at + 10, "No modules found", font_size(.8f), C_HIDDEN, NVG_ALIGN_CENTER);
                at += 20;
            }
            return at - y;
        }
    }
    for (int f = F_COMBAT; f <= F_OTHER; f++) {
        nav_button(f, x, at, w);
        at += NAV;
    }
    at += 3;
    text(x + 6, at + 6, "  MISC", font_size(.625f), C_HIDDEN, NVG_ALIGN_LEFT, nullptr, font_bold);
    at += 11;
    divider(x, at, w);
    at += 1;
    nav_button(F_PROFILES, x, at, w);
    at += NAV;
    nav_button(F_PRIORITY, x, at, w);
    at += NAV;
    return at - y;
}
static float draw_category(int f, float x, float y, float w) {
    float at = y;
    for (unsigned i = 0; i < sorted_n; i++)
        if (frame_of(sorted[i]) == f) at += draw_module(sorted[i], x, at, w);
    if (at == y) {
        text(x + w / 2, at + 10, "Nothing here", font_size(.8f), C_HIDDEN, NVG_ALIGN_CENTER);
        at += 20;
    }
    return at - y;
}
static Profile *profile_of(const Row &row) {
    unsigned long long n = 0;
    Profile *list = profile_array(init_profile_list, &n);
    return row.index >= 0 && (unsigned long long)row.index < n && row.target == &list[row.index] ? &list[row.index] : nullptr;
}
static const void *profile_key(const char *name) {
    unsigned long long h = 0xcbf29ce484222325ull;
    while (name && *name) h = (h ^ (unsigned char)*name++) * 0x100000001b3ull;
    return (const void *)(h | 1);
}
static bool is_current_profile(const char *name) {
    const char *current = get_saved_string();
    return current && name ? profile_key(current) == profile_key(name) : !current && !name;
}
static void action_row(const Row &row, float x, float y, float w, const char *label, NVGcolor colour, int t) {
    bool over = hot(x, y, x + w, y + 15);
    if (t >= 0) icon(t, x + 9, y + 4.75f, 5.5f, 5.5f, over ? C_BRIGHT : colour);
    text(x + (t >= 0 ? 19 : 10), y + 7.5f, label, font_size(.8f), over ? C_BRIGHT : colour);
    area(row, x, y, x + w, y + 15);
}
static float draw_profiles(float x, float y, float w) {
    float at = y;
    unsigned long long n = 0;
    Profile *list = profile_array(init_profile_list, &n);
    bool dirty = get_profile_dirty();
    for (long long i = -1; i < (long long)n; i++) {
        Profile *p = i < 0 ? nullptr : &list[i];
        const char *name = p ? p->name : "Default";
        bool current = is_current_profile(p ? p->name : nullptr), over = hot(x, at, x + w, at + MODULE_ROW);
        const void *key = profile_key(p ? p->name : nullptr);
        Fold &fold = entry(key)->fold;
        fill_rect(x, at, w, MODULE_ROW, over || fold.open ? C_LIGHT : C_FRAME);
        char s[0x60];
        log_fmt(s, sizeof s, "%s%s", name, current && dirty ? "*" : "");
        nvgSave(vg);
        nvgIntersectScissor(vg, x, at, w - 30, MODULE_ROW);
        text(x + 6, at + MODULE_ROW / 2, asking(A_PROFILE, key) ? "Discard changes?" : s, font_size(.9f),
             current ? accent_colour() : over ? C_BRIGHT : C_TEXT);
        nvgRestore(vg);
        if (p && p->key) text(x + w - 14, at + MODULE_ROW / 2, key_name(p->key), font_size(.7f), C_ARROW, NVG_ALIGN_RIGHT);
        if (p) icon(T_DOTS, x + w - 9.5f, at + 6.5f, 1.4f, 7, C_ARROW);
        area({A_PROFILE, p, (int)i, 0, p ? p->name : nullptr, -1}, x, at, x + w, at + MODULE_ROW);
        at += MODULE_ROW;
        if (!p || !fold.shown()) continue;
        float shown = 45 * fold.progress();
        float top = clip_top, bottom = clip_bottom;
        fill_rect(x, at, w, shown, C_DEEP);
        nvgSave(vg);
        nvgIntersectScissor(vg, x, at, w, shown);
        if (at > clip_top) clip_top = at;
        if (at + shown < clip_bottom) clip_bottom = at + shown;
        bool binding = bound.row.act == A_PROFILE_BIND && bound.row.target == p;
        action_row({A_PROFILE_SAVE, p, (int)i}, x, at, w, asking(A_PROFILE_SAVE, key) ? "Click again to overwrite" : "Save", C_TEXT, T_EDIT);
        action_row({A_PROFILE_DELETE, p, (int)i}, x, at + 15, w, asking(A_PROFILE_DELETE, key) ? "Click again to delete" : "Delete", C_TEXT, T_TRASH);
        log_fmt(s, sizeof s, "Bind: %s", binding ? "..." : key_name(p->key));
        action_row({A_PROFILE_BIND, p, (int)i}, x, at + 30, w, s, binding ? accent_colour() : C_TEXT, -1);
        clip_top = top;
        clip_bottom = bottom;
        nvgRestore(vg);
        at += shown;
    }
    divider(x, at, w);
    at += 1;
    Row create = {A_PROFILE_NEW, nullptr, -1, 0, nullptr, -1};
    if (typing(create)) {
        char s[0xa0];
        log_fmt(s, sizeof s, "%s%s", edit.text, caret());
        icon(T_ADD, x + 9, at + 7.25f, 5.5f, 5.5f, accent_colour());
        text(x + 19, at + 10, s, font_size(.8f), C_BRIGHT);
        area(create, x, at, x + w, at + 20);
    } else {
        bool over = hot(x, at, x + w, at + 20);
        icon(T_ADD, x + 9, at + 7.25f, 5.5f, 5.5f, over ? C_BRIGHT : C_ARROW);
        text(x + 19, at + 10, "New profile", font_size(.8f), over ? C_BRIGHT : C_TEXT);
        area(create, x, at, x + w, at + 20);
    }
    at += 20;
    bool over = hot(x, at, x + w, at + 20);
    icon(T_PROFILES, x + 9, at + 7.25f, 5.5f, 5.5f, over ? C_BRIGHT : C_ARROW);
    text(x + 19, at + 10, "Open folder", font_size(.8f), over ? C_BRIGHT : C_TEXT);
    area({A_PROFILE_FOLDER}, x, at, x + w, at + 20);
    return at + 20 - y;
}
static float draw_priority(float x, float y, float w) {
    float at = y;
    text(x + 6, at + 7, "Higher rows win when modules clash", font_size(.62f), C_HIDDEN);
    at += 13;
    int n = priority_count();
    prio_list_top = at;
    for (int i = 0; i < n; i++) {
        Module *m = (Module *)priority_at(i);
        if (!m) continue;
        bool dragging = prio_drag.from == i, over = hot(x, at, x + w, at + PRIO_ROW_H) || dragging;
        fill_rect(x, at, w, PRIO_ROW_H, dragging ? C_BOX : over ? C_LIGHT : C_FRAME);
        icon(T_REARRANGE, x + 5, at + 5.5f, 7, 7, dragging ? accent_colour() : C_ARROW);
        char s[0x60];
        log_fmt(s, sizeof s, "%d. %s", i + 1, m->name);
        text(x + 16, at + PRIO_ROW_H / 2, s, font_size(.85f), over ? C_BRIGHT : C_TEXT);
        bool on_cross = hot(x + w - 15, at, x + w, at + PRIO_ROW_H);
        icon(T_CLOSE, x + w - 12, at + 6.25f, 5.5f, 5.5f, on_cross ? C_RED : C_ARROW);
        area({A_PRIO_ROW, m, i}, x, at, x + w, at + PRIO_ROW_H);
        area({A_PRIO_REMOVE, m, i}, x + w - 15, at, x + w, at + PRIO_ROW_H);
        at += PRIO_ROW_H;
    }
    if (!n) {
        text(x + w / 2, at + 9, "No modules yet", font_size(.8f), C_HIDDEN, NVG_ALIGN_CENTER);
        at += 18;
    }
    divider(x, at, w);
    at += 1;
    bool over = hot(x, at, x + w, at + 20);
    icon(T_ADD, x + 9, at + 7.25f, 5.5f, 5.5f, prio == PRIO_PICK ? accent_colour() : over ? C_BRIGHT : C_ARROW);
    text(x + 19, at + 10, prio == PRIO_PICK ? "Done picking" : "Add modules", font_size(.8f), prio == PRIO_PICK ? accent_colour() : over ? C_BRIGHT : C_TEXT);
    area({A_PRIO_ADD}, x, at, x + w, at + 20);
    at += 20;
    over = hot(x, at, x + w, at + 20);
    icon(T_TRASH, x + 9.25f, at + 6.75f, 5, 6, over ? C_BRIGHT : C_ARROW);
    text(x + 19, at + 10, asking(A_PRIO_RESET, &prio) ? "Click again to reset" : "Reset", font_size(.8f), over ? C_BRIGHT : C_TEXT);
    area({A_PRIO_RESET}, x, at, x + w, at + 20);
    return at + 20 - y;
}
static float draw_client_settings(float x, float y, float w) {
    float at = y;
    collect_module(GUI_MODULE);
    at += draw_settings(x, at, w);
    char s[0x60];
    bool binding = bound.row.act == A_BIND && bound.row.target == GUI_MODULE;
    log_fmt(s, sizeof s, "Bind: %s", binding ? "..." : key_name(GUI_MODULE->key));
    action_row({A_BIND, GUI_MODULE}, x, at, w, s, binding ? accent_colour() : C_TEXT, -1);
    at += 15;
    divider(x, at, w);
    at += 1;
    bool over = hot(x, at, x + w, at + 20);
    text(x + 6, at + 10, asking(A_UNLOAD, nullptr) ? "Click again to unload" : "Unload Slinky", font_size(.85f), over ? C_RED : nvgRGBA(200, 90, 90, 255));
    area({A_UNLOAD}, x, at, x + w, at + 20);
    return at + 20 - y;
}

static void place(int f, float sw, float sh) {
    Frame &fr = frames[f];
    if (fr.x.value < 0 || fr.y.value < 0) {                  // never moved: a column of its own
        static const int column[FRAMES] = {0, 1, 2, 3, 4, 5, 6, 7, 1, 2, 0};
        int columns = (int)((sw - 6) / (WIDTH + 6));
        if (columns < 1) columns = 1;
        int c = column[f] % columns, r = column[f] / columns;
        fr.x.value = 6 + c * (WIDTH + 6);
        fr.y.value = 6 + r * 160 + (f == F_SETTINGS ? 240 : f == F_PROFILES || f == F_PRIORITY ? 200 : 0);
    }
    float x = fr.x.value, y = fr.y.value;
    if (x > sw - WIDTH) x = sw - WIDTH;
    if (y > sh - HEADER) y = sh - HEADER;
    fr.left = x < 0 ? 0 : x;
    fr.top = y < 0 ? 0 : y;
}
static void draw_frame(int f, float sw, float sh) {
    Frame &fr = frames[f];
    float x = fr.left, y = fr.top, w = WIDTH;
    drawing = f;
    float collapse = ease(&fr, 8, fr.collapsed.value ? 0.f : 1.f, 16);
    float room = sh - y - HEADER - 6;
    if (room < 20) room = 20;
    float visible = (fr.content < room ? fr.content : room) * collapse;
    float scroll_max = fr.content - room > 0 ? fr.content - room : 0;
    if (fr.scroll_goal > scroll_max) fr.scroll_goal = scroll_max;
    if (fr.scroll_goal < 0) fr.scroll_goal = 0;
    double k = dt * 18;
    fr.scroll += (fr.scroll_goal - fr.scroll) * (float)(k > 1 ? 1 : k);
    float total = HEADER + visible + (visible > 0 ? 2 : 0);

    shadow(x, y, w, total, 2.5f, 8, 1);
    fill_round(x, y, w, total, 2.5f, C_FRAME);
    clip_top = y;
    clip_bottom = y + total;
    area({A_BODY}, x, y, x + w, y + total);
    area({A_HEADER}, x, y, x + w, y + HEADER);

    // header
    bool header_hot = hot(x, y, x + w, y + HEADER);
    if (f == F_MAIN) {
        // Vape's logo image spells the client's name: the watermark says Slinky instead, as text in its place.
        float logo = text(x + 6, y + 9.1f, "Slinky", 10.5f, nvgRGBA(255, 255, 255, 255), NVG_ALIGN_LEFT, nullptr, font_bold);
        icon_scaled(T_V4, logo + 2.5f, y + 5, 6.5f, accent_colour());
        bool gear = hot(x + w - 17.5f, y + 3, x + w - 5.5f, y + 15), lens = hot(x + w - 30.5f, y + 3, x + w - 18.5f, y + 15);
        icon(T_SETTINGS, x + w - 15.5f, y + 5, 8, 8, frames[F_SETTINGS].open.value ? accent_colour() : gear ? C_BRIGHT : C_ARROW);
        icon(T_SEARCH, x + w - 28.5f, y + 5, 8, 8, searching ? accent_colour() : lens ? C_BRIGHT : C_ARROW);
        area({A_GEAR}, x + w - 17.5f, y + 2, x + w - 4, y + 16);
        area({A_SEARCH_ICON}, x + w - 31, y + 2, x + w - 17.5f, y + 16);
    } else {
        int t = fr.icon;
        float iw = tex_w[t] / 3.5f, ih = tex_h[t] / 3.5f;
        if (t == T_PROFILES || t == T_REARRANGE || t == T_SETTINGS) iw = ih = 7;
        icon(t, x + 6, y + HEADER / 2 - ih / 2 + .5f, iw, ih, C_BRIGHT);
        text(x + 6 + iw + 4, y + HEADER / 2, fr.title, font_size(.95f), C_BRIGHT);
        bool arrow = hot(x + w - 19, y, x + w, y + HEADER);
        icon(fr.collapsed.value ? T_DOWN : T_UP, x + w - 15.5f, y + 7.5f, 6, 3, arrow || header_hot ? C_BRIGHT : C_ARROW);
        area({A_COLLAPSE}, x + w - 19, y, x + w, y + HEADER);
    }
    if (collapse <= 0) {                                          // folded away: keep the last measure
        stroke_round(x + .25f, y + .25f, w - .5f, total - .5f, 2.1f, .5f, C_LINE);
        return;
    }

    // rows. Drawn even while nothing shows yet: that is how the frame learns its height.
    nvgSave(vg);
    float top = y + HEADER;
    nvgIntersectScissor(vg, x, top, w, visible);
    clip_top = top;
    clip_bottom = top + visible;
    float start = top - fr.scroll, used = 0;
    switch (f) {
    case F_MAIN: used = draw_main(x, start, w); break;
    case F_PROFILES: used = draw_profiles(x, start, w); break;
    case F_PRIORITY: used = draw_priority(x, start, w); break;
    case F_SETTINGS: used = draw_client_settings(x, start, w); break;
    default: used = draw_category(f, x, start, w); break;
    }
    nvgRestore(vg);
    fr.content = used;
    if (scroll_max > 0 && visible > 0) {                          // a thin bar shows where the list is
        float bar = visible * room / fr.content, at = top + (visible - bar) * (fr.scroll / scroll_max);
        fill_round(x + w - 2, at, 1.5f, bar, .75f, fade(C_ARROW, .6f));
    }
    stroke_round(x + .25f, y + .25f, w - .5f, total - .5f, 2.1f, .5f, C_LINE);
}
static void draw_banner(float sw) {
    if (prio != PRIO_PICK) return;
    const char *s = "Click modules to add or remove them - Done";
    float size = font_size(.85f), w = text_width(s, size) + 16, x = (sw - w) / 2, y = 6;
    drawing = -2;
    clip_top = 0;
    clip_bottom = 1e9f;
    bool over = mouse_x >= x && mouse_x <= x + w && mouse_y >= y && mouse_y <= y + 16;
    shadow(x, y, w, 16, 3, 6, 1);
    fill_round(x, y, w, 16, 3, over ? C_LIGHT : C_FRAME);
    stroke_round(x + .25f, y + .25f, w - .5f, 15.5f, 3, .5f, accent_colour());
    text(x + w / 2, y + 8, s, size, C_BRIGHT, NVG_ALIGN_CENTER);
    area({A_BANNER}, x, y, x + w, y + 16);
}
static void draw_tip(float sw, float sh) {
    if (!descriptions.value || !tip.key || !tip.text || now - tip.since < .5 || held.row.act) return;
    float size = font_size(.75f), width = 150, bounds[4];
    nvgFontFaceId(vg, font);
    nvgFontSize(vg, size);
    nvgTextAlign(vg, NVG_ALIGN_LEFT | NVG_ALIGN_TOP);
    nvgTextBoxBounds(vg, 0, 0, width, tip.text, nullptr, bounds);
    float w = bounds[2] - bounds[0] + 8, h = bounds[3] - bounds[1] + 6, x = mouse_x + 8, y = mouse_y + 10;
    if (x + w > sw - 2) x = mouse_x - w - 4;
    if (y + h > sh - 2) y = mouse_y - h - 4;
    float a = (float)((now - tip.since - .5) / .15);
    a = a > 1 ? 1 : a;
    shadow(x, y, w, h, 2, 6, a);
    fill_round(x, y, w, h, 2, fade(C_FRAME, a));
    stroke_round(x + .25f, y + .25f, w - .5f, h - .5f, 2, .5f, fade(C_LINE, a));
    nvgFillColor(vg, fade(C_BRIGHT, a));
    nvgTextBox(vg, x + 4 - bounds[0], y + 3 - bounds[1], width, tip.text, nullptr);
}

// ---- actions ----
static float stepped(float v, float step, float min, float max) {
    if (step != 0) v = __builtin_roundf(v / step) * step;
    return v < min ? min : v > max ? max : v;
}
static void set_slider(Slider *s, float v) {
    v = stepped(v, s->step, s->min, s->max);
    if (v == s->value) return;
    s->value = v;
    changed(s, -1);
}
static void set_range(Range *r, bool high, float v) {
    float old_low = r->low, old_high = r->high;
    v = stepped(v, r->step, r->min, r->max);
    (high ? r->high : r->low) = v;
    if (high ? r->low > v : r->high < v) (high ? r->low : r->high) = v;
    if (r->low != old_low || r->high != old_high) changed(r, -1);
}
static void set_hsb(const Row &row, float t) {
    Rgb *c = colour_at(row.target, row.index);
    if (!c) return;
    sync_hsb();
    (row.part == 0 ? expanded.h : row.part == 1 ? expanded.s : expanded.v) = row.part == 0 && t >= 1 ? .9999f : t;
    Rgb next = from_hsb(expanded.h, expanded.s, expanded.v);
    next = {__builtin_roundf(next.r * 255) / 255, __builtin_roundf(next.g * 255) / 255, __builtin_roundf(next.b * 255) / 255};
    expanded.seen = next;
    if (same_rgb(next, *c)) return;
    *c = next;
    changed(row.target, row.index);
}
static void drag_held(float sw, float sh) {
    const Row &row = held.row;
    if (row.act == A_HEADER) {
        Frame &fr = frames[held.frame];
        float x = mouse_x - held.dx, y = mouse_y - held.dy;
        x = x > sw - WIDTH ? sw - WIDTH : x;
        y = y > sh - HEADER ? sh - HEADER : y;
        fr.x.value = x < 0 ? 0 : x;
        fr.y.value = y < 0 ? 0 : y;
        return;
    }
    float t = (mouse_x - held.x1) / (held.x2 - held.x1);
    t = t < 0 ? 0 : t > 1 ? 1 : t;
    if (row.act == A_SLIDER) {
        Slider *s = (Slider *)row.target;
        set_slider(s, s->min + t * (s->max - s->min));
    } else if (row.act == A_RANGE) {
        Range *r = (Range *)row.target;
        set_range(r, row.part, r->min + t * (r->max - r->min));
    } else if (row.act == A_CHANNEL) set_hsb(row, t);
}
static void run_profile_action(int kind, const char *name) {
    ConfirmedAction *action = (ConfirmedAction *)libc_malloc(sizeof *action);
    if (!action) return;
    *action = {(GuiState *)gui_state_block, java_natives_world_module_manager, init_profile_list, nullptr, kind};
    if (name) {
        unsigned long long n = __builtin_strlen(name) + 1;
        action->name = (char *)libc_malloc(n);
        if (!action->name) return;
        __builtin_memcpy(action->name, name, n);
    }
    run_confirmed_profile_action(action);                 // reports the result and frees the action
    profiles_read = 0;
}
static void create_profile(const char *name) {
    int error = save_profile(name, false, java_natives_world_module_manager);
    ProfileEvent event = {};
    if (error) {
        event.type = 0xc;
        event.code = error;
        event.message = error == 0x3f4 ? "Profile name is taken." : nullptr;
    } else {
        event.type = 0xb;
        event.name = name;
        event.kind = PROFILE_SAVE;
    }
    dispatch_event(java_natives_world_module_manager, &event);
    profiles_read = 0;
}
static void bind(int key) {
    if (bound.row.act == A_BIND) set_module_bind(bound.row.target, key);
    else if (Profile *profile = profile_of(bound.row)) bind_profile_to_key(profile, key);
    bound = {};
}
static void add_to_list(List *list, const char *name) {
    Rgb red = {1, 0, 0};
    list->ops.add(list->ops.ctx, name, &red);
    changed(list, 0);
}
static bool parse(const char *s, float *out) {
    bool negative = *s == '-', digits = false;
    double v = 0, place = 1;
    for (s += negative; *s >= '0' && *s <= '9'; s++, digits = true) v = v * 10 + (*s - '0');
    if (*s == '.' || *s == ',')
        for (s++; *s >= '0' && *s <= '9'; s++, digits = true) v += (*s - '0') * (place /= 10);
    *out = (float)(negative ? -v : v);
    return digits;
}
static void finish_typing() {
    const Row row = edit.row;
    const char *s = edit.text;
    float v;
    if (row.act == A_SEARCH) { stop_typing(); return; }
    if (!s[0]) {
        if (row.act == A_SLIDER || row.act == A_RANGE) stop_typing();
        return;
    }
    if (row.act == A_ADD) {
        List *list = (List *)row.target;
        if (!list->get_candidates) add_to_list(list, s);
        else
            for (unsigned i = 0; i < area_count; i++)
                if (areas[i].row.act == A_CANDIDATE && areas[i].row.target == list) { add_to_list(list, areas[i].row.text); break; }
    } else if (row.act == A_PROFILE_NEW) {
        create_profile(s);
    } else if (row.act == A_HEX) {
        Rgb *c = colour_at(row.target, row.index);
        int digit[6], n = 0;
        for (; n < 6 && s[n]; n++) digit[n] = s[n] <= '9' ? s[n] - '0' : lower(s[n]) - 'a' + 10;
        if (n < 6 || !c) return;
        *c = {(float)(digit[0] << 4 | digit[1]) / 255, (float)(digit[2] << 4 | digit[3]) / 255, (float)(digit[4] << 4 | digit[5]) / 255};
        changed(row.target, row.index);
    } else if (parse(s, &v)) {
        if (row.act == A_SLIDER) {
            Slider *sl = (Slider *)row.target;
            set_slider(sl, sl->scale != 0 ? v / sl->scale : v);
        } else if (row.act == A_RANGE) {
            Range *r = (Range *)row.target;
            set_range(r, row.part, r->scale != 0 ? v / r->scale : v);
        }
    }
    stop_typing();
}
static Area *area_at_mouse() {
    for (unsigned i = area_count; i--;) {
        Area &a = areas[i];
        if (mouse_x >= a.x1 && mouse_x <= a.x2 && mouse_y >= a.y1 && mouse_y <= a.y2) return &a;
    }
    return nullptr;
}
static void hold(const Area &a) {
    held = {a.row, a.frame, 0, 0, a.x1 + 6, a.x2 - 6, vape_scale.value};
    if (a.row.act == A_CHANNEL) { held.x1 = a.x1 + 10; held.x2 = a.x2 - 7; }
    if (a.row.act == A_HEADER) {
        held.dx = mouse_x - frames[a.frame].left;
        held.dy = mouse_y - frames[a.frame].top;
    }
}
static void toggle_frame(int f) {
    Frame &fr = frames[f];
    fr.open.value ^= 1;
    if (fr.open.value) { to_front(f); fr.scroll = fr.scroll_goal = 0; }
}
static void left_click(Area a, const Row &editing, const Row &binding) {
    Row &row = a.row;
    void *target = row.target;
    switch (row.act) {
    case A_HEADER: hold(a); break;
    case A_COLLAPSE: frames[a.frame].collapsed.value ^= 1; break;
    case A_GEAR: toggle_frame(F_SETTINGS); break;
    case A_SEARCH_ICON:
        searching = !searching;
        search_text[0] = 0;
        if (searching) start_typing({A_SEARCH, nullptr, -1, 0, nullptr, -1}, search_filter);
        break;
    case A_SEARCH: if (!same(editing, row)) { start_typing(row, search_filter); __builtin_memcpy(edit.text, search_text, sizeof search_text); } break;
    case A_NAV: toggle_frame(row.index); break;
    case A_MODULE: {
        Module *m = (Module *)target;
        if (prio == PRIO_PICK) {
            if (priority_supported(m)) { priority_toggle_member(m); priority_save(); }
            break;
        }
        if (m->flags & NO_TOGGLE) { entry(m)->fold.flip(); break; }
        unsigned char on = !m->enabled;
        myau_mark_toggle(m, on, MYAU_TOGGLE_CLICK);
        queue_module_toggle(java_natives_world_module_manager, m, on);
        break;
    }
    case A_BIND: case A_PROFILE_BIND:                      // a second click gives up
        if (same(binding, row) || (row.act == A_BIND && ((Module *)target)->flags & NO_BIND)) break;
        bound.row = row;
        break;
    case A_HOLD: ((Module *)target)->hold ^= 1; break;
    case A_TOGGLE:
        ((Toggle *)target)->value ^= 1;
        changed(target, -1);
        break;
    case A_SLIDER: {
        Slider *s = (Slider *)target;
        if (control_key_held()) start_typing_number(row, s->format, s->value, s->scale); else hold(a);
        break;
    }
    case A_RANGE: {
        Range *r = (Range *)target;
        float span = r->max - r->min, middle = span != 0 ? ((r->low + r->high) / 2 - r->min) / span : .5f;
        row.part = (mouse_x - a.x1 - 6) / (a.x2 - a.x1 - 12) > middle;
        if (control_key_held()) start_typing_number(row, r->format, row.part ? r->high : r->low, r->scale); else hold(a);
        break;
    }
    case A_CHOICE: open_choice = open_choice == target ? nullptr : target; break;
    case A_OPTION: {
        Choice *c = (Choice *)target;
        if (c->value != (unsigned)row.index) { c->value = (unsigned)row.index; changed(c, -1); }
        open_choice = nullptr;
        break;
    }
    case A_CHANNEL: {
        hold(a);
        float t = (mouse_x - held.x1) / (held.x2 - held.x1);
        set_hsb(row, t < 0 ? 0 : t > 1 ? 1 : t);
        break;
    }
    case A_COLOUR: case A_ENTRY:
        if (row.act == A_ENTRY && ((List *)target)->kind != 1) break;
        if (expanded.setting == target && expanded.index == row.index) expanded = {};
        else {
            expanded = {target, row.index, 0, 0, 0, {-1, -1, -1}};
            sync_hsb();
        }
        break;
    case A_HEX: start_typing(row, hex_colour_text_filter); break;
    case A_REMOVE: {
        List *list = (List *)target;
        if ((unsigned long long)row.index >= list->ops.count(list->ops.ctx)) break;
        list->ops.remove(list->ops.ctx, row.index);
        expanded = {};
        changed(list, 0);
        break;
    }
    case A_ADD: if (!same(editing, row)) start_typing(row, ((List *)target)->filter); break;
    case A_CANDIDATE:
        add_to_list((List *)target, row.text);
        stop_typing();
        break;
    case A_PROFILE: {
        const char *name = target ? row.text : nullptr;
        bool discards = get_profile_dirty() && !(name && is_current_profile(name));
        if (!discards || confirmed(A_PROFILE, profile_key(name))) run_profile_action(PROFILE_LOAD, name);
        break;
    }
    case A_PROFILE_SAVE: case A_PROFILE_DELETE: {
        Profile *p = profile_of(row);
        if (!p) break;
        const void *key = profile_key(p->name);
        if (!(row.act == A_PROFILE_SAVE && is_current_profile(p->name)) && !confirmed(row.act, key)) break;
        run_profile_action(row.act == A_PROFILE_SAVE ? PROFILE_SAVE : PROFILE_DELETE, p->name);
        break;
    }
    case A_PROFILE_NEW: if (!same(editing, row)) start_typing(row, file_name_text_filter); break;
    case A_PROFILE_FOLDER: run_profile_action(PROFILE_FOLDER, nullptr); break;
    case A_PRIO_ROW: prio_drag = {row.index, mouse_y - (prio_list_top + (float)row.index * PRIO_ROW_H)}; break;
    case A_PRIO_REMOVE: {
        void *m = priority_at(row.index);
        if (m) { priority_toggle_member(m); priority_save(); }
        break;
    }
    case A_PRIO_ADD: case A_BANNER: prio = prio == PRIO_PICK ? PRIO_OFF : PRIO_PICK; break;
    case A_PRIO_RESET: if (confirmed(A_PRIO_RESET, &prio)) priority_reset(); break;
    case A_UNLOAD: if (confirmed(A_UNLOAD, nullptr)) request_unload((GuiState *)gui_state_block); break;
    }
}
static void right_click(const Area &a) {
    const Row &row = a.row;
    switch (row.act) {
    case A_HEADER: case A_COLLAPSE: if (a.frame != F_MAIN) frames[a.frame].collapsed.value ^= 1; break;
    case A_MODULE: entry(row.target)->fold.flip(); break;
    case A_BIND:                                           // clears the bind. The GUI keeps its own
        if (row.target != GUI_MODULE && !(((Module *)row.target)->flags & NO_BIND)) set_module_bind(row.target, 0);
        break;
    case A_PROFILE: if (row.target) entry(profile_key(row.text))->fold.flip(); break;
    case A_CHOICE: {                                       // steps to the next choice
        Choice *c = (Choice *)row.target;
        c->value = (c->value + 1) % c->count;
        changed(c, -1);
        break;
    }
    case A_NAV: toggle_frame(row.index); break;
    }
}
static void click(int code) {
    Area *hit = area_at_mouse();
    const Row editing = edit.row, binding = bound.row;
    bound = {};
    bool keep = hit && (hit->row.act == A_CANDIDATE || (hit->row.act == A_SEARCH && editing.act == A_SEARCH));
    if (!keep && editing.act == A_SEARCH) __builtin_memcpy(search_text, edit.text, sizeof search_text);
    if (!keep) stop_typing();
    if (!hit) { open_choice = nullptr; return; }
    const Area a = *hit;
    if (a.frame >= 0) to_front(a.frame);
    if (open_choice && !(a.row.act == A_CHOICE || a.row.act == A_OPTION)) open_choice = nullptr;
    if (code == 1) left_click(a, editing, binding);
    else if (code == 2) right_click(a);
}
static void prio_dragging() {
    if (prio_drag.from < 0) return;
    int n = priority_count();
    int to = (int)__builtin_floorf((mouse_y - prio_drag.grab - prio_list_top) / PRIO_ROW_H + .5f);
    to = to < 0 ? 0 : to >= n ? n - 1 : to;
    if (to != prio_drag.from) { priority_move(prio_drag.from, to); prio_drag.from = to; }
}
static void prio_dropped() {
    if (prio_drag.from < 0) return;
    prio_drag.from = -1;
    priority_save();
}

// ---- input: queued by the window hook, handled at the start of the next frame ----
namespace {
struct InputEvent { int type; union { int code; float wheel; }; union { int y; char text[4]; }; unsigned char down; };
}
enum { MOVE = 1, KEY = 2, WHEEL = 3 };
static InputEvent queue[64];
static unsigned queued;
static unsigned char queue_lock;
static void lock() { while (__atomic_exchange_n(&queue_lock, 1, __ATOMIC_ACQUIRE)) __builtin_ia32_pause(); }
static void unlock() { __atomic_store_n(&queue_lock, 0, __ATOMIC_RELEASE); }

extern "C" bool vape_click_gui_input(const void *event) {
    const InputEvent *e = (const InputEvent *)event;
    bool mouse = e->type == KEY && e->code >= 1 && e->code <= 3, typed = e->type == KEY && !mouse && wants_keys && e->down;
    if (e->type != MOVE && e->type != WHEEL && !mouse && !typed) return false;
    lock();
    if (e->type == MOVE && queued && queue[queued - 1].type == MOVE) queue[queued - 1] = *e;
    else if (queued < 64) queue[queued++] = *e;
    unlock();
    return typed;
}
extern "C" bool vape_click_gui_lets_through(int code, bool down) {
    if (!down) return true;                               // never leave a key stuck in the game
    return allow_movement.value && !wants_keys && code > 5 && code < KEY_COUNT;
}
static void handle(const InputEvent &e, float unit) {
    if (e.type == MOVE) {
        mouse_px = e.code;
        mouse_py = e.y;
        mouse_x = (float)mouse_px / unit;
        mouse_y = (float)mouse_py / unit;
        return;
    }
    if (e.type == WHEEL) {
        float direction = e.wheel > 0 ? 1 : -1;
        if (control_key_held()) return set_slider(&vape_scale, vape_scale.value + .1f * direction);
        Area *a = area_at_mouse();
        if (!a || a->frame < 0) return;
        frames[a->frame].scroll_goal -= direction * 30;
        return;
    }
    if (bound.row.act && e.down && e.code > 2) {
        if (e.code != KEY_ESCAPE) bind(e.code);
        else if (bound.row.target == GUI_MODULE) bound = {};
        else bind(0);
    } else if (e.code >= 1 && e.code <= 3) {
        if (e.code == 1) button = e.down;
        if (e.down) click(e.code);
        else if (e.code == 1) { held = {}; prio_dropped(); }
    } else if (edit.row.act && e.down) {
        unsigned long long n = __builtin_strlen(edit.text);
        if (e.code == KEY_ENTER) finish_typing();
        else if (e.code == KEY_ESCAPE) {
            if (edit.row.act == A_SEARCH) { searching = false; search_text[0] = 0; }
            stop_typing();
        } else if (e.code == KEY_BACKSPACE) { if (n) edit.text[n - 1] = 0; edit.replace = false; }
        else if (!e.code)
            for (int i = 0; i < 4 && e.text[i]; i++) {
                if (edit.replace) {
                    char accepted[0x80] = {};
                    edit.filter(accepted, e.text[i]);
                    if (!accepted[0]) continue;
                    __builtin_memset(edit.text, 0, sizeof edit.text);
                    edit.replace = false;
                }
                if (__builtin_strlen(edit.text) < 100) edit.filter(edit.text, e.text[i]);
            }
        if (edit.row.act == A_SEARCH) __builtin_memcpy(search_text, edit.text, sizeof search_text);
    }
}

// ---- every frame ----
static double last_frame, opened_at;
static void let_go() {
    held = {};
    prio_drag.from = -1;
    bound = {};
    armed = {};
    stop_typing();
    open_choice = nullptr;
    searching = false;
    search_text[0] = 0;
    prio = PRIO_OFF;
    tip = {};
    button = wants_keys = false;
    area_count = 0;                                       // the lists behind the areas can change while the GUI is closed
    lock();
    queued = 0;
    unlock();
    close_popup_now(gui_state_block);
    reset_drag_state(gui_state_block);
    profiles_read = 0;
}

extern "C" bool vape_click_gui_active() { return vape_click_gui_selected() && !load_failed; }

extern "C" bool vape_click_gui_frame(void *window) {
    if (!vape_click_gui_active()) return false;
    Window *win = (Window *)window;
    if (!win || !win->ig || win->scale <= 0) return false;
    now = time_now();
    if (now - last_frame > .25) {                         // not drawn for a while: the GUI was opened again
        let_go();
        opened_at = now;
    }
    dt = now - last_frame;
    if (dt < 0 || dt > .1) dt = .1;
    last_frame = now;
    load(win->ig);
    if (load_failed) return false;

    // The scale stays put while its own slider is being dragged.
    float unit = held.row.act == A_SLIDER && held.row.target == &vape_scale ? held.scale : vape_scale.value;
    if (unit < .5f) unit = .5f;
    float sw = win->w * win->scale / unit, sh = win->h * win->scale / unit;
    InputEvent events[64];
    lock();
    unsigned n = queued;
    __builtin_memcpy(events, queue, n * sizeof *events);
    queued = 0;
    unlock();
    mouse_x = (float)mouse_px / unit;
    mouse_y = (float)mouse_py / unit;
    for (unsigned i = 0; i < n; i++) {
        if (held.row.act && events[i].type == KEY && !events[i].down) drag_held(sw, sh);
        handle(events[i], unit);
    }
    if (held.row.act && button) drag_held(sw, sh);
    if (button) prio_dragging();
    if (reset_positions.value) {
        reset_positions.value = 0;
        for (Frame &f : frames) {
            f.x.value = f.y.value = -1;
            f.scroll = f.scroll_goal = 0;
            f.collapsed.value = 0;
        }
    }
    wants_keys = bound.row.act || edit.row.act;
    if (!wants_keys && now > profiles_read + 2) {         // profiles can be added or removed in their folder
        profiles_read = now;
        load_profiles(init_profile_list);
    }
    Area *top = area_at_mouse();
    front = top ? top->frame : -1;
    sort_modules();
    for (int f = 0; f < FRAMES; f++) place(f, sw, sh);
    frames[F_MAIN].open.value = 1;
    const void *tip_before = tip.key;
    tip.key = nullptr;

    NVGcontext *v = win->ig;
    nvgSave(v);
    nvgResetScissor(v);
    nvgScale(v, unit / win->scale, unit / win->scale);
    float appear = (float)((now - opened_at) / .15);
    nvgGlobalAlpha(v, appear > 1 ? 1 : appear < 0 ? 0 : appear);
    area_count = 0;
    for (int f : order)
        if (frames[f].open.value) draw_frame(f, sw, sh);
    draw_banner(sw);
    if (tip.key != tip_before && tip.key) tip.since = now;
    draw_tip(sw, sh);
    nvgRestore(v);
    return true;
}
