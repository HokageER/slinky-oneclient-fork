// Raven B4's ClickGUI as a style of the GUI module: layout, input and settings.
//
// Follows OpenB4's gui/{ClickGui,CategoryComponent,ModuleComponent,SliderComponent,ButtonComponent,BindComponent}.java
// and module/GuiModule.java. Every frame the rows of all panels are laid out here and sent as a display list to
// targethud/RavenClickGui.java, which draws them with Minecraft's font. Clicks are matched against the areas of
// the previous frame. One unit of the layout is `scale` pixels, half of Raven's size.
//
// Module settings come from the modules' own settings functions: while `collecting`, the W_* widgets report here
// instead of drawing.
#include "slinky/engine.h"
#include "slinky/jids.h"
#include "slinky/gui_state.h"
#include "slinky/myau_style.h"
#include "slinky/raven_click_gui.h"
#include "slinky/slider_typing.h"
#include "slinky/module_priority.h"
#include "slinky/vape_click_gui.h"

// ---- engine ----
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
struct Visit { void *json; int mode; unsigned char failed; };
struct Rot { float yaw, pitch; };

extern "C" char java_natives_world_module_manager[], gui_module_descriptor[], gui_state_block[];
extern "C" void *init_profile_list;
extern "C" unsigned char *java_natives_world_key_state_table_one_byte;     // bit 0: key is down
extern "C" void slinky_logf(const char *fmt, ...);
FN(void, set_profile_dirty, (unsigned char v));
FN(unsigned char, get_profile_dirty, ());
FN(const char *, get_saved_string, ());                                  // the loaded profile, null = Default
FN(bool, queue_module_toggle, (void *manager, void *module, unsigned char enabled));
FN(void, set_module_bind, (void *module, int key));
FN(void, bind_profile_to_key, (void *profile, int key));
FN(Profile *, profile_array, (void *profiles, unsigned long long *count));
FN(int, load_profiles, (void *profiles));
FN(int, save_profile, (const char *name, bool overwrite, void *manager));
FN(void, run_confirmed_profile_action, (void *action));
FN(void, dispatch_event, (void *manager, void *event));
FN(void, request_unload, (GuiState *gui));
FN(int, autosave_latest_settings, (void *manager, void *profiles));
FN(void, close_popup_now, (void *gui));
FN(void, reset_drag_state, (void *gui));
FN(const char *, mouse_button_name, (int key));
FN(void, file_name_text_filter, (char *buf, char character));
FN(void, numeric_text_filter, (char *buf, char character));
FN(void, hex_colour_text_filter, (char *buf, char character));
FN(void *, libc_malloc, (unsigned long long n));
FN(void *, cjson_add_bool_to_object, (void *object, const char *name));   // despite its name: cJSON_AddObjectToObject
FN(void *, cjson_get_object_item, (const void *object, const char *name));
FN(void *, get_local_player, (Jvm *jvm, void *minecraft));
FN(Rot, get_entity_rotation, (Jvm *jvm, void *entity));
FN(Rot, get_entity_prev_rotation, (Jvm *jvm, void *entity));
FN(void, set_entity_rotation, (Jvm *jvm, void *entity, Rot rotation));
FN(void, set_entity_prev_rotation, (Jvm *jvm, void *entity, Rot rotation));
#define MODULES ((Manager *)java_natives_world_module_manager)
#define GUI_MODULE ((Module *)gui_module_descriptor)

// Client key codes (windows_key_to_client_key).
enum { KEY_LEFT = 0x3f, KEY_UP, KEY_RIGHT, KEY_DOWN, KEY_BACKSPACE = 0x53, KEY_ENTER = 0x55, KEY_ESCAPE = 0x57, KEY_COUNT = 0x68 };
static bool key_down(int code) {
    return java_natives_world_key_state_table_one_byte && (java_natives_world_key_state_table_one_byte[code] & 1);
}
static bool control_down() { return control_key_held(); }

// ---- settings ----
static const char *style_names[] = {"Default", "Raven", "Vape"};
static Choice style = {{}, "Style", 3, 0, style_names, 0, 0, 0, {}};
extern "C" bool vape_click_gui_selected() { return style.value == 2; }
static Slider scale = {{}, "Scale", "%.1fx", .1f, 1, 1, 4, 2, 2};
static Slider background_blur = {{}, "Background blur", "%.0f%%", 5, 1, 0, 100, 30, 30};
static Slider scroll_speed = {{}, "Scroll speed", "%.0f", 1, 1, 10, 90, 35, 35};
static Toggle allow_movement = {{}, "Allow movement", 1, 1, {}}, allow_rotating = {{}, "Allow rotating", 1, 1, {}};
static Toggle dark_background = {{}, "Dark background", 1, 1, {}}, hide_player_model = {{}, "Hide player model", 0, 0, {}};
static Toggle hide_watermark = {{}, "Hide watermark", 0, 0, {}}, rainbow_outlines = {{}, "Rainbow outlines", 1, 1, {}};
static Toggle reset_positions = {{}, "Reset positions", 0, 0, {}};          // a button: switches itself off again

extern "C" bool raven_click_gui_settings(void *gui, void *window) {
    W_enumw(window, gui, &style);
    if (style.value == 2) {
        vape_click_gui_settings(gui, window);
        return true;
    }
    if (style.value != 1) return false;
    W_slider(window, gui, &scale);
    W_slider(window, gui, &background_blur);
    W_slider(window, gui, &scroll_speed);
    W_bool(window, gui, &allow_movement);
    W_bool(window, gui, &allow_rotating);
    W_bool(window, gui, &dark_background);
    W_bool(window, gui, &hide_player_model);
    W_bool(window, gui, &hide_watermark);
    W_bool(window, gui, &rainbow_outlines);
    W_bool(window, gui, &reset_positions);
    return true;
}

// ---- panels ----
enum { CLIENT = 5, PROFILES, PANELS };
static const float WIDTH = 92, TITLE = 16, ROW = 16, SMALL_ROW = 12, SLIDER_ROW = 17, INNER = WIDTH - 8;
static const double PANEL_TIME = .4, MODULE_TIME = .2;
struct Fold {                    // something that opens and closes with an animation
    bool open; double since;
    void flip(double now) { open = !open; since = now; }
    float progress(double now, double duration) const {
        double t = since > 0 ? (now - since) / duration : 1;
        if (t >= 1) return open ? 1 : 0;
        double rest = 1 - (t < 0 ? 0 : t), eased = 1 - rest * rest * rest * rest * rest;
        return (float)(open ? eased : 1 - eased);
    }
    bool moving(double now, double duration) const { return since > 0 && now - since < duration; }
};
struct Panel { const char *name; int item; Slider x, y; Fold fold; float scroll, scroll_target; double scrolled; float left, top, bottom; };
// x < 0: never moved, so the panel keeps its place in the starting column.
#define PLACE {{}, 0, 0, 0, 1, -1, 16000, -1, -1}
static Panel panels[PANELS] = {          // item: id of the icon
    {"combat", 276, PLACE, PLACE}, {"movement", 313, PLACE, PLACE}, {"visual", 381, PLACE, PLACE}, {"block", 358, PLACE, PLACE},
    {"utility", 347, PLACE, PLACE}, {"client", 345, PLACE, PLACE}, {"profiles", 340, PLACE, PLACE}};
static int order[PANELS] = {0, 1, 2, 3, 4, 5, 6};        // back to front

static void visit_all(Visit *visitor) {
    R_enum(visitor, "style", &style);
    R_num(visitor, "scale", &scale);
    R_num(visitor, "background_blur", &background_blur);
    R_num(visitor, "scroll_speed", &scroll_speed);
    R_bool(visitor, "allow_movement", &allow_movement);
    R_bool(visitor, "allow_rotating", &allow_rotating);
    R_bool(visitor, "dark_background", &dark_background);
    R_bool(visitor, "hide_player_model", &hide_player_model);
    R_bool(visitor, "hide_watermark", &hide_watermark);
    R_bool(visitor, "rainbow_outlines", &rainbow_outlines);
    vape_click_gui_visit(visitor);
    for (Panel &panel : panels) {
        char name[32];
        log_fmt(name, sizeof name, "%s_x", panel.name);
        R_num(visitor, name, &panel.x);
        log_fmt(name, sizeof name, "%s_y", panel.name);
        R_num(visitor, name, &panel.y);
    }
}
extern "C" void raven_click_gui_store(void *root) {
    Visit visitor = {cjson_add_bool_to_object(root, "raven_click_gui"), 1, 0};
    if (visitor.json) visit_all(&visitor);
}
extern "C" void raven_click_gui_restore(void *root) {
    Visit visitor = {cjson_get_object_item(root, "raven_click_gui"), 0, 0};
    if (visitor.json) visit_all(&visitor);
}

// ---- display list, read by targethud/RavenClickGui.java ----
enum { DARK = 1, HIDE_PLAYER = 2, HIDE_WATERMARK = 4 };
enum { OP_ROUND = 1, OP_PANEL, OP_RECT, OP_TEXT, OP_ICON, OP_CLIP, OP_UNCLIP };
enum { MAX_FAILURES = 60 };
static jclass hud;
static jmethodID hud_open, hud_render, hud_close;
static jfieldID hud_watermark_top;                        // RavenClickGui.watermarkTop: top of the info text, in pixels
static int watermark_top_px;
static unsigned failures;                                // consecutive frames that failed
static bool logged, shown;
static bool movement_keys[KEY_COUNT];

extern "C" bool raven_click_gui_active() { return style.value == 1 && hud && failures < MAX_FAILURES; }
extern "C" void raven_click_gui_attach(JNIEnv *env, jclass type) {
    struct { jmethodID *id; const char *name, *signature; } methods[] = {
        {&hud_open, "open", "(Ljava/lang/Object;Z)Ljava/lang/String;"}, {&hud_close, "close", "(Z)V"},
        {&hud_render, "render", "(Ljava/lang/Object;[ILjava/lang/String;IFIII)Ljava/lang/String;"}};
    for (auto &method : methods) {
        *method.id = (*env)->GetStaticMethodID(env, type, method.name, method.signature);
        if (*method.id) continue;
        hud_log_exception(env, "raven");
        slinky_logf("raven: ClickGUI renderer unavailable, the GUI keeps the Default style");
        return;
    }
    hud_watermark_top = (*env)->GetStaticFieldID(env, type, "watermarkTop", "I");
    if (!hud_watermark_top) (*env)->ExceptionClear(env);            // the button then keeps a fixed place
    failures = 0;
    logged = shown = false;
    hud = (jclass)(*env)->NewGlobalRef(env, type);
    slinky_logf("raven: ClickGUI renderer ready");
}
extern "C" void raven_click_gui_detach(JNIEnv *env) {
    if (hud) (*env)->DeleteGlobalRef(env, hud);
    hud = nullptr;
}

template <unsigned CAPACITY> struct Buffer {
    int data[CAPACITY]; unsigned n;
    void put(const int *values, unsigned count) {
        if (n + count > CAPACITY) return;
        for (unsigned i = 0; i < count; i++) data[n++] = values[i];
    }
};
static Buffer<16384> ops;
static Buffer<4096> shapes, texts;                       // of the panel being built: its texts go on top of its shapes
static char strings[65536];
static unsigned strings_n;
static int bits(float f) { int i; __builtin_memcpy(&i, &f, 4); return i; }

static void round_rect(float x1, float y1, float x2, float y2, float r, int colour) {
    int op[] = {OP_ROUND, bits(x1), bits(y1), bits(x2), bits(y2), bits(r), colour};
    shapes.put(op, 7);
}
static void rect(float x1, float y1, float x2, float y2, int colour) {
    int op[] = {OP_RECT, bits(x1), bits(y1), bits(x2), bits(y2), colour};
    shapes.put(op, 6);
}
// The text is narrowed to max_width. `slide` moves it from x (0) to being centred on `centre` (1).
template <unsigned N> static void text(Buffer<N> &out, const char *s, int length, float x, float y, float size, int colour, bool shadow,
                                       float max_width, float centre = 0, float slide = 0) {
    unsigned end = strings_n;
    if (out.n + 9 > N) return;
    for (int i = 0; s[i] && i != length; i++) {
        if (end + 2 > sizeof strings) return;
        strings[end++] = s[i] == '\n' ? ' ' : s[i];
    }
    if (end + 2 > sizeof strings) return;
    strings[end++] = '\n';
    strings_n = end;
    int op[] = {OP_TEXT, bits(x), bits(y), bits(size), colour, shadow, bits(max_width), bits(centre), bits(slide)};
    out.put(op, 9);
}

// ---- colours ----
enum { WHITE = -1, GREEN = (int)0xff14ff00, ENABLED = (int)0xff189aff, DISABLED = (int)0xffc0c0c0, MODIFIED = (int)0xff74caff,
       TRACK = (int)0xff444647, GREY = (int)0xffaaaaaa, RED = (int)0xffff5050 };
static int blend(int a, int b, double amount) {           // amount 1: all a
    int n = (int)((amount < 0 ? 0 : amount > 1 ? 1 : amount) * 255);
    unsigned out = 0;
    for (int shift = 0; shift < 32; shift += 8) out |= (unsigned)(((a >> shift & 255) * n + (b >> shift & 255) * (255 - n)) / 255) << shift;
    return (int)out;
}
static int byte_of(float f) { return f <= 0 ? 0 : f >= 1 ? 255 : (int)(f * 255 + .5f); }
static int argb(int alpha, float r, float g, float b) { return (int)((unsigned)alpha << 24 | byte_of(r) << 16 | byte_of(g) << 8 | byte_of(b)); }
static int hue(double h, float saturation, float brightness, int alpha) {
    h = (h - (double)(long long)h) * 6;
    int sector = (int)h;
    float f = (float)(h - sector), v = brightness, p = v * (1 - saturation), q = v * (1 - saturation * f), t = v * (1 - saturation * (1 - f));
    switch (sector) {
    case 1: return argb(alpha, q, v, p);
    case 2: return argb(alpha, p, v, t);
    case 3: return argb(alpha, p, q, v);
    case 4: return argb(alpha, t, p, v);
    case 5: return argb(alpha, v, p, q);
    default: return argb(alpha, v, t, p);
    }
}
static int sky(double now) {                              // Raven's "Sky" theme
    return blend((int)0xff8cfefa, (int)0xff0ed2f7, (__builtin_sin(now * 2) + 1) * .5);
}

// ---- rows ----
enum Action { NONE, BODY, ICON, NAME, MODULE, PROFILE, UNLOAD, MANAGER, DESCRIPTION, TOGGLE, SLIDER, RANGE, CHOICE, COLOUR, CHANNEL, HEX,
              ENTRY, REMOVE, ADD, CANDIDATE, MORE, BIND, PROFILE_BIND, HOLD, SAVE, REMOVE_PROFILE, CREATE, FOLDER,
              PRIO_CORNER, PRIO_BACK, PRIO_ADD, PRIO_RESET, PRIO_ROW, PRIO_REMOVE };      // module priority: areas of panel -1
struct Row { int action; void *target; int index, part; const char *text; int length; float extra; };   // extra: visible height of the rows below a header
struct Area { Row row; int panel; float x1, y1, x2, y2; };
static Row rows[8192];
static unsigned row_count;
static Area areas[1024];
static unsigned area_count;

static Row *add_row(int action, void *target, const char *label = nullptr, int index = -1, int part = 0, int length = -1) {
    static Row spare;
    Row *row = row_count < sizeof rows / sizeof *rows ? &rows[row_count++] : &spare;
    *row = {action, target, index, part, label, length, 0};
    return row;
}
static bool is_header(int action) { return action >= MODULE && action <= MANAGER; }
static float height(const Row &row) {
    if (is_header(row.action)) return ROW;
    return row.action == SLIDER || row.action == RANGE || row.action == CHOICE || row.action == CHANNEL ? SLIDER_ROW : SMALL_ROW;
}
static bool same(const Row &a, const Row &b) { return a.action == b.action && a.target == b.target && a.index == b.index && a.part == b.part; }

// What the GUI remembers about a module or profile row.
struct Entry { const void *key; Fold fold; bool hovered; double left; };
static Entry *entry(const void *key) {
    static Entry entries[512], spare;
    for (Entry &e : entries) {
        if (!e.key) e.key = key;
        if (e.key == key) return &e;
    }
    spare = {};
    return &spare;
}
static const void *profile_key(const char *name) {        // not the address: the list is rebuilt while the GUI is open
    unsigned long long h = 0xcbf29ce484222325ull;
    while (name && *name) h = (h ^ (unsigned char)*name++) * 0x100000001b3ull;
    return (const void *)(h | 1);
}
static bool is_current_profile(const char *name) {        // null: Default
    const char *current = get_saved_string();
    return current && name ? profile_key(current) == profile_key(name) : !current && !name;
}

// Short colour fades after a click.
struct Fade { const void *key; double at; };
static Fade fades[16];
static unsigned next_fade;
static void fade(const void *key, double now) { fades[next_fade++ % 16] = {key, now}; }
static double fading(const void *key, double now, double duration) {       // 0 at the click, 1 when over
    double newest = -1;
    for (Fade &f : fades) if (f.key == key && f.at > newest) newest = f.at;
    double t = (now - newest) / duration;
    return newest < 0 || t > 1 ? 1 : t < 0 ? 0 : t;
}

// ---- interaction state ----
static float mouse_x, mouse_y;                            // in layout units
static int mouse_px, mouse_py;
static bool button;                                       // left mouse button
static struct { Row row; int panel; float dx, dy, at, scale; } held;        // what the button holds. at: the slider handle, 0..1
static struct { Row row; const void *key; } bound;        // waiting for a key
static struct { Row row; char text[0x80]; CharFilter filter; bool replace; } edit;        // text being typed. replace: the next character replaces it
static struct { int action; const void *key; double until; } armed;         // "click again to confirm"
static struct { void *setting; int index; } expanded;     // the colour whose channels are shown
static volatile bool wants_keys;                          // binding or typing
static double profiles_read;
// Module priority (include/slinky/module_priority.h): the corner button opens a page of its own; "Add" goes back to
// the panels, where a click on a module puts it in the list or takes it out, until "Done".
enum { PRIO_OFF, PRIO_PAGE, PRIO_PICK };
static int prio;
static struct { int from; float grab; } prio_drag = {-1, 0};          // the row being dragged, and where it was taken
static float prio_list_top;                                          // of the page's first row, last frame

static Rgb *colour_at(void *setting, int index) {
    if (index < 0) return &((Colour *)setting)->value;
    List *list = (List *)setting;
    return (unsigned long long)index < list->ops.count(list->ops.ctx) ? list->ops.colour(list->ops.ctx, index) : nullptr;
}
static void changed(void *setting, int index) {           // index >= 0: a list setting
    if (index >= 0) ((List *)setting)->changed = 1;
    set_profile_dirty(1);
}
static void stop_typing() {
    edit.row = {};
    edit.text[0] = 0;
}
static void start_typing(const Row &row, CharFilter filter) {
    __builtin_memset(edit.text, 0, sizeof edit.text);     // the filters write a character and rely on the zeros after it
    edit.row = row;
    edit.filter = filter;
    edit.replace = false;
}
static void number(char *out, int size, const char *format, float value, float factor);
// Typing a slider's number starts with its current value.
static void start_typing_number(const Row &row, const char *format, float value, float scale) {
    char text[96];
    start_typing(row, numeric_text_filter);
    number(text, sizeof text, format, value, scale);
    slider_typing_number(edit.text, sizeof edit.text, text);
    edit.replace = true;
}
// The first click on a risky button asks, a second one within three seconds is the answer.
static bool asking(int action, const void *key, double now) { return armed.action == action && armed.key == key && now < armed.until; }
static bool confirmed(int action, const void *key, double now) {
    bool yes = asking(action, key, now);
    armed = {action, key, yes ? 0 : now + 3};
    return yes;
}

// ---- collecting the rows of a module ----
static char lower(char c) { return c >= 'A' && c <= 'Z' ? c + 32 : c; }
static bool contains(const char *s, const char *part) {
    if (!*part) return true;
    for (; *s; s++) {
        int k = 0;
        while (part[k] && lower(part[k]) == lower(s[k])) k++;
        if (!part[k]) return true;
    }
    return false;
}
static void add_channels(void *setting, int index) {
    if (expanded.setting != setting || expanded.index != index) return;
    add_row(CHANNEL, setting, "Red", index, 0);
    add_row(CHANNEL, setting, "Green", index, 1);
    add_row(CHANNEL, setting, "Blue", index, 2);
    add_row(HEX, setting, "Hex", index);
}
static void add_list(List *list) {
    add_row(DESCRIPTION, nullptr, list->label);
    unsigned long long n = list->ops.count(list->ops.ctx);
    for (unsigned long long i = 0; i < n; i++) {
        add_row(ENTRY, list, list->ops.name(list->ops.ctx, i), (int)i);
        if (list->kind == 1) add_channels(list, (int)i);
    }
    add_row(ADD, list);
    if (edit.row.action != ADD || edit.row.target != list || !list->get_candidates) return;
    const char **names = nullptr;
    unsigned long long count = 0;
    int hits = 0;
    list->get_candidates(&names, &count);
    for (unsigned long long i = 0; names && i < count; i++)
        if (contains(names[i], edit.text) && ++hits <= 8) add_row(CANDIDATE, list, names[i], (int)i);
    if (hits > 8) add_row(MORE, nullptr, nullptr, hits - 8);
}
static bool collecting;
extern "C" bool raven_click_gui_collect(int widget, const void *setting) {
    if (vape_click_gui_collect(widget, setting)) return true;
    if (!collecting) return false;
    void *target = (void *)setting;
    switch (widget) {
    case RAVEN_LABEL: add_row(DESCRIPTION, nullptr, (const char *)setting); break;
    case RAVEN_TOGGLE: add_row(TOGGLE, target, ((Toggle *)target)->label); break;
    case RAVEN_SLIDER: add_row(SLIDER, target, ((Slider *)target)->label); break;
    case RAVEN_RANGE: add_row(RANGE, target, ((Range *)target)->label); break;
    case RAVEN_CHOICE: if (((Choice *)target)->count) add_row(CHOICE, target, ((Choice *)target)->label); break;
    case RAVEN_COLOUR:
        add_row(COLOUR, target, ((Colour *)target)->label);
        add_channels(target, -1);
        break;
    case RAVEN_LIST: add_list((List *)target); break;
    }
    return true;
}
// Widths of Minecraft's default font, to wrap descriptions.
static int char_width(char c) {
    switch (c) {
    case 'i': case '!': case ',': case '.': case ':': case ';': case '|': case '\'': return 2;
    case 'l': case '`': return 3;
    case 'I': case '[': case ']': case 't': case ' ': return 4;
    case 'f': case 'k': case '"': case '(': case ')': case '*': case '<': case '>': case '{': case '}': return 5;
    case '@': case '~': return 7;
    default: return 6;
    }
}
static void add_wrapped(const char *s) {
    while (s && *s) {
        int width = 0, n = 0, cut = 0;
        for (; s[n]; n++) {
            if (s[n] == ' ') cut = n;
            if ((width += char_width(s[n])) > (int)(INNER * 2)) break;
        }
        if (!s[n] || !cut) cut = n ? n : 1;
        add_row(DESCRIPTION, nullptr, s, -1, 0, cut);
        for (s += cut; *s == ' ';) s++;
    }
}
// Adds a header and, while it is open or moving, the rows below it.
template <typename Rows> static void add_group(Row *header, const void *key, double now, Rows add_rows) {
    const Fold &fold = entry(key)->fold;
    if (!fold.open && !fold.moving(now, MODULE_TIME)) return;
    unsigned first = row_count;
    add_rows();
    float total = 0;
    for (unsigned i = first; i < row_count; i++) total += height(rows[i]);
    header->extra = total * fold.progress(now, MODULE_TIME);
}
static void add_module(Module *module, double now) {
    add_group(add_row(MODULE, module, module->name), module, now, [&] {
        add_wrapped(module->description);
        if (module->settings) {
            collecting = true;
            module->settings(gui_state_block, nullptr);
            collecting = false;
        }
        add_row(BIND, module);
        if (module->key && !(module->flags & (NO_BIND | NO_HOLD))) add_row(HOLD, module, "Hold");
    });
}
static void add_profiles(double now) {
    add_group(add_row(MANAGER, nullptr, "Manager"), &profiles_read, now, [] {
        add_row(CREATE, nullptr, "Create profile");
        add_row(FOLDER, nullptr, "Open folder");
    });
    add_row(PROFILE, nullptr, "Default");
    unsigned long long n = 0;
    Profile *list = profile_array(init_profile_list, &n);
    for (unsigned long long i = 0; i < n; i++) {
        Profile *profile = &list[i];
        add_group(add_row(PROFILE, profile, profile->name, (int)i), profile_key(profile->name), now, [&] {
            add_row(DESCRIPTION, nullptr, profile->description);
            add_row(SAVE, profile, "Save profile", (int)i);
            add_row(REMOVE_PROFILE, profile, "Remove profile", (int)i);
            add_row(PROFILE_BIND, profile, nullptr, (int)i);
        });
    }
}
static void collect_panel(int index, double now) {
    row_count = 0;
    if (index == PROFILES) add_profiles(now);
    else if (index == CLIENT) {
        add_module(GUI_MODULE, now);
        add_row(UNLOAD, nullptr, "Unload Slinky");
    } else {
        auto &list = MODULES->cat[index];
        for (unsigned long long i = 0; i < list.n; i++)
            if (list.list[i] != GUI_MODULE) add_module(list.list[i], now);
    }
}

// ---- drawing ----
static void area(const Row &row, int panel, float x1, float y1, float x2, float y2, float top, float bottom) {
    if (y1 < top) y1 = top;
    if (y2 > bottom) y2 = bottom;
    if (y2 > y1 && area_count < sizeof areas / sizeof *areas) areas[area_count++] = {row, panel, x1, y1, x2, y2};
}
static const char *caret(double now) { return (long long)(now * 2) & 1 ? "_" : ""; }
static void bar(float x, float y, float from, float to, int colour) {
    from = from < 0 ? 0 : from > 1 ? 1 : from;
    to = to < 0 ? 0 : to > 1 ? 1 : to;
    round_rect(x + 4, y + 11, x + WIDTH - 4, y + 15, 4, TRACK);
    if (to > from) round_rect(x + 4 + INNER * from, y + 11, x + 4 + INNER * to, y + 15, 4, colour);
}
static void number(char *out, int size, const char *format, float value, float factor) {
    log_fmt(out, size, format ? format : "%.2f", (double)(factor != 0 ? value * factor : value));
}
#define SECTION "\xc2\xa7"
// A setting's text, at half size.
static void small(const char *s, float x, float y, int colour, bool shadow, float less = 0) {
    text(texts, s, -1, x + 4, y, .5f, colour, shadow, INNER - less);
}
static void draw_entry(const Row &row, int panel, float x, float y, float top, float bottom, bool front) {
    bool coloured = ((List *)row.target)->kind == 1;
    Rgb *c = coloured ? colour_at(row.target, row.index) : nullptr;
    small(row.text, x + 4, y + 4, WHITE, false, coloured ? 24 : 14);
    if (c) round_rect(x + WIDTH - 22, y + 3, x + WIDTH - 13, y + 9, 3, argb(255, c->r, c->g, c->b));
    float cross = x + WIDTH - 10;
    bool over = front && mouse_x > cross - 2 && mouse_x < x + WIDTH && mouse_y > y && mouse_y < y + SMALL_ROW;
    text(texts, "x", 1, cross, y + 3, .5f, over ? RED : GREY, false, 8);
    area(row, panel, x, y, x + WIDTH, y + SMALL_ROW, top, bottom);
    Row remove = row;
    remove.action = REMOVE;
    area(remove, panel, cross - 2, y, x + WIDTH, y + SMALL_ROW, top, bottom);
}
static void draw_setting(const Row &row, int panel, float x, float y, float top, float bottom, bool front, double now) {
    char s[256], value[96], other[96];
    bool typing = same(row, edit.row), holding = same(row, held.row);
    int rainbow = hue(now / 11, .75f, .9f, 255);
    switch (row.action) {
    case DESCRIPTION: text(texts, row.text, row.length, x + 4, y + 4, .5f, sky(now), true, INNER); return;
    case MORE:
        log_fmt(s, sizeof s, "+%d more...", row.index);
        small(s, x + 8, y + 4, GREY, false, 8);
        return;
    case ENTRY: draw_entry(row, panel, x, y, top, bottom, front); return;
    case TOGGLE:
        if (row.target == &reset_positions) small(row.text, x, y + 4, blend(WHITE, GREEN, fading(row.target, now, .175)), false);
        else {
            bool on = ((Toggle *)row.target)->value;
            small(row.text, x, y + 4, blend(on ? GREEN : WHITE, on ? WHITE : GREEN, fading(row.target, now, .075)), false);
        }
        break;
    case HOLD: {
        unsigned char *hold = &((Module *)row.target)->hold;
        small(row.text, x, y + 4, blend(*hold ? GREEN : WHITE, *hold ? WHITE : GREEN, fading(hold, now, .075)), false);
        break;
    }
    case SLIDER: {
        Slider *slider = (Slider *)row.target;
        number(value, sizeof value, slider->format, slider->value, slider->scale);
        log_fmt(s, sizeof s, "%s: " SECTION "b%s%s", row.text, typing && edit.text[0] ? edit.text : value, typing ? caret(now) : "");
        bar(x, y, 0, holding ? held.at : (slider->value - slider->min) / (slider->max - slider->min), rainbow);
        small(s, x, y + 3, WHITE, true);
        break;
    }
    case RANGE: {
        Range *range = (Range *)row.target;
        float span = range->max - range->min;
        typing = edit.row.action == RANGE && edit.row.target == range;
        bool low = typing && !edit.row.part, high = typing && edit.row.part;
        number(value, sizeof value, range->format, range->low, range->scale);
        number(other, sizeof other, range->format, range->high, range->scale);
        log_fmt(s, sizeof s, "%s: " SECTION "b%s%s - %s%s", row.text, low && edit.text[0] ? edit.text : value, low ? caret(now) : "", high && edit.text[0] ? edit.text : other, high ? caret(now) : "");
        bar(x, y, (range->low - range->min) / span, (range->high - range->min) / span, rainbow);
        small(s, x, y + 3, WHITE, true);
        break;
    }
    case CHOICE: {
        Choice *choice = (Choice *)row.target;
        unsigned at = choice->value < choice->count ? choice->value : 0;
        log_fmt(s, sizeof s, "%s: " SECTION "e%s", row.text, choice->names[at]);
        bar(x, y, 0, holding ? held.at : choice->count > 1 ? (float)at / (float)(choice->count - 1) : 1, rainbow);
        small(s, x, y + 3, WHITE, true);
        break;
    }
    case COLOUR: {
        Rgb &c = ((Colour *)row.target)->value;
        small(row.text, x, y + 4, WHITE, false, 12);
        round_rect(x + WIDTH - 13, y + 3, x + WIDTH - 4, y + 9, 3, argb(255, c.r, c.g, c.b));
        break;
    }
    case CHANNEL: {
        Rgb *c = colour_at(row.target, row.index);
        if (!c) return;
        float v = row.part == 0 ? c->r : row.part == 1 ? c->g : c->b;
        log_fmt(s, sizeof s, "%s: " SECTION "b%d", row.text, byte_of(v));
        bar(x, y, 0, v, row.part == 0 ? (int)0xffe64545 : row.part == 1 ? (int)0xff45c94b : (int)0xff4a7cf0);
        small(s, x, y + 3, WHITE, true);
        break;
    }
    case HEX: {
        Rgb *c = colour_at(row.target, row.index);
        if (!c) return;
        if (typing) log_fmt(s, sizeof s, "Hex: " SECTION "b#%s%s", edit.text, caret(now));
        else log_fmt(s, sizeof s, "Hex: " SECTION "b#%02x%02x%02x", byte_of(c->r), byte_of(c->g), byte_of(c->b));
        small(s, x, y + 4, WHITE, false);
        break;
    }
    case ADD:
        log_fmt(s, sizeof s, SECTION "e> " SECTION "f%s%s", edit.text, caret(now));
        small(typing ? s : "Click to add", x + 4, y + 4, typing ? WHITE : GREY, false, 4);
        break;
    case CANDIDATE: {
        bool over = front && mouse_x > x && mouse_x < x + WIDTH && mouse_y > y && mouse_y < y + SMALL_ROW;
        small(row.text, x + 8, y + 4, over ? WHITE : DISABLED, false, 8);
        break;
    }
    case BIND: case PROFILE_BIND: {
        Module *module = (Module *)row.target;
        Profile *profile = (Profile *)row.target;
        bool of_module = row.action == BIND;
        bool waiting = bound.row.action == row.action && bound.key == (of_module ? (const void *)module : profile_key(profile->name));
        static const char *dots[] = {"", ".", "..", "..."};
        if (of_module && module->flags & NO_BIND) log_fmt(s, sizeof s, "Module cannot be bound.");
        else if (waiting) log_fmt(s, sizeof s, "Press a key%s", dots[(long long)(now / .3) % 4]);
        else log_fmt(s, sizeof s, "Current bind: '" SECTION "e%s" SECTION "r'", mouse_button_name(of_module ? module->key : profile->key));
        small(s, x, y + 3, sky(now), true);
        break;
    }
    case CREATE:
        log_fmt(s, sizeof s, "Name: " SECTION "b%s%s", edit.text, caret(now));
        small(typing ? s : row.text, x, y + 4, WHITE, false);
        break;
    case FOLDER: small(row.text, x, y + 4, blend(WHITE, GREEN, fading(&init_profile_list, now, .175)), false); break;
    case SAVE: case REMOVE_PROFILE: {
        const char *key = (const char *)profile_key(((Profile *)row.target)->name);
        bool ask = asking(row.action, key, now);
        small(ask ? "Click again to confirm" : row.text, x, y + 4, ask ? RED : blend(WHITE, GREEN, fading(key + row.action, now, .175)), false);
        break;
    }
    }
    area(row, panel, x, y, x + WIDTH, y + height(row), top, bottom);
}
static void draw_header(const Row &row, int panel, float x, float y, float top, float bottom, bool front, double now) {
    const char *profile = row.target ? row.text : nullptr;       // of a PROFILE row
    const void *key = row.action == MODULE ? row.target : row.action == PROFILE ? profile_key(profile)
                    : row.action == MANAGER ? (const void *)&profiles_read : (const void *)&armed;
    Entry *e = entry(key);
    bool over = front && mouse_x > x - 1 && mouse_x < x + WIDTH + 1 && mouse_y > y - 1 && mouse_y < y + ROW && mouse_y > top && mouse_y < bottom;
    if (e->hovered && !over) e->left = now;
    e->hovered = over;
    double shade = over ? 1 : e->left > 0 ? 1 - (now - e->left) / .15 : 0;
    if (shade > 0) rect(x - 1, y, x + WIDTH + 1, y + ROW, (int)(90 * shade) << 24);
    int colour = DISABLED;
    const char *label = row.text;
    if (row.action == MODULE) {
        Module *module = (Module *)row.target;
        bool on = module->enabled && !(module->flags & NO_TOGGLE);
        colour = blend(on ? ENABLED : DISABLED, on ? DISABLED : ENABLED, fading(module, now, .075));
        if (prio == PRIO_PICK) {                            // listed: green, cannot be listed: dim
            bool member = priority_is_member(module);
            colour = !priority_supported(module) ? (int)0xff5a5a5a : blend(member ? GREEN : WHITE, member ? WHITE : GREEN, fading(module, now, .075));
            if (member) rect(x - 1, y, x + WIDTH + 1, y + ROW, 0x3014ff00);
        }
    } else if (row.action == PROFILE) {
        if (is_current_profile(profile)) colour = get_profile_dirty() ? MODIFIED : ENABLED;
        if (asking(PROFILE, key, now)) { label = "Discard changes?"; colour = RED; }
    } else if (row.action == UNLOAD && asking(UNLOAD, nullptr, now)) {
        label = "Click to confirm";
        colour = RED;
    }
    text(texts, label, -1, x, y + 4, 1, colour, true, WIDTH - 2, x + WIDTH / 2, 1);
    area(row, panel, x - 1, y, x + WIDTH + 1, y + ROW, top, bottom);
}

static void place_panels(float w, float h) {
    int per_column = (int)((h - 21) / 20) + 1;
    if (per_column < 1) per_column = 1;
    for (int i = 0; i < PANELS; i++) {
        Panel &p = panels[i];
        bool moved = p.x.value >= 0;
        float x = moved ? p.x.value : 5.0f + (float)(i / per_column) * 100, y = moved ? p.y.value : 5.0f + (float)(i % per_column) * 20;
        // A smaller window still shows every panel, without forgetting where it belongs.
        if (x > w - WIDTH - 2) x = w - WIDTH - 2;
        if (y > h - TITLE) y = h - TITLE;
        p.left = x < 2 ? 2 : x;
        p.top = y < 0 ? 0 : y;
    }
}
static void draw_rows(int index, float x, float top, float bottom, float scroll, bool front, double now) {
    float y = top + scroll;
    shapes.n = texts.n = 0;
    for (unsigned i = 0; i < row_count;) {
        const Row &header = rows[i++];
        if (y + ROW > top && y < bottom) draw_header(header, index, x, y, top, bottom, front, now);
        y += ROW;
        float at = y, end = y + header.extra;
        for (; i < row_count && !is_header(rows[i].action); i++) {
            float h = height(rows[i]);
            if (at + h - 4 <= end && at + h > top && at < bottom) draw_setting(rows[i], index, x, at, top, bottom, front, now);
            at += h;
        }
        y = end;
    }
    int clip[] = {OP_CLIP, bits(x - 1), bits(top), bits(x + WIDTH + 1), bits(bottom)}, unclip = OP_UNCLIP;
    ops.put(clip, 5);
    ops.put(shapes.data, shapes.n);
    ops.put(texts.data, texts.n);
    ops.put(&unclip, 1);
}
static void draw_panel(int index, float screen_h, bool front, double now, double dt) {
    Panel &p = panels[index];
    float x = p.left, y = p.top, progress = p.fold.progress(now, PANEL_TIME), top = y + TITLE, view = 0;
    bool listed = p.fold.open || progress > 0, over_title = front && mouse_x >= x && mouse_x <= x + WIDTH && mouse_y >= y && mouse_y <= y + 13;
    int left = (int)0xff516395, right = (int)0xff614385;
    if (listed || over_title) {
        double phase = now / 7.5;                         // Raven's rainbow at speed 2
        left = rainbow_outlines.value ? hue(phase, .75f, 1, 130) : (int)0x96ffffff;
        right = rainbow_outlines.value ? hue(phase + .7 / 7.5, .75f, 1, 130) : (int)0x96ffffff;
    }
    if (listed) {
        collect_panel(index, now);
        float total = 2;
        for (unsigned i = 0; i < row_count; i++)
            if (is_header(rows[i].action)) total += ROW + rows[i].extra;
        view = total < screen_h * .8f ? total : screen_h * .8f;
        if (p.scroll_target < view - total) p.scroll_target = view - total;
        if (p.scroll_target > 0) p.scroll_target = 0;
        // Raven moves by a growing share of what is left, every frame.
        double t = now - p.scrolled, n = 60 * (t > 1 ? 1 : t) * dt;
        p.scroll += (p.scroll_target - p.scroll) * (float)(1 - 1 / (1 + n + n * n / 2));       // about 1 - e^-n, without a math library
        if (t > 1) p.scroll = p.scroll_target;
        view *= progress;
    }
    p.bottom = top + view;
    int op[] = {OP_PANEL, bits(x - 2), bits(y), bits(x + WIDTH + 2), bits(p.bottom), bits(10), (dark_background.value ? 110 : 130) << 24, left, right};
    ops.put(op, 9);
    area({BODY}, index, x - 2, y, x + WIDTH + 2, p.bottom, y, p.bottom);
    area({NAME}, index, x, y, x + WIDTH, y + 13, y, p.bottom);
    area({ICON}, index, x, y + 2, x + 11, y + 14, y, p.bottom);
    if (view >= 1) draw_rows(index, x, top, top + (float)(int)view, p.scroll, front, now);
    text(ops, p.name, -1, x + 13.5f, y + 4, 1, (int)0xffdcdcdc, false, WIDTH - 15, x + WIDTH / 2, progress);
    int icon[] = {OP_ICON, p.item, bits(x + 2), bits(y + 4)};
    ops.put(icon, 4);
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
static void set_range(Range *r, bool high, float v) {     // the two ends push each other
    float old_low = r->low, old_high = r->high;
    v = stepped(v, r->step, r->min, r->max);
    (high ? r->high : r->low) = v;
    if (high ? r->low > v : r->high < v) (high ? r->low : r->high) = v;
    if (r->low != old_low || r->high != old_high) changed(r, -1);
}
static void drag_held(float screen_w, float screen_h) {
    const Row &row = held.row;
    Panel &p = panels[held.panel];
    if (row.action == NAME) {
        float x = mouse_x - held.dx, y = mouse_y - held.dy;
        if (x == p.left && y == p.top) return;
        x = x > screen_w - WIDTH - 2 ? screen_w - WIDTH - 2 : x;
        y = y > screen_h - TITLE ? screen_h - TITLE : y;
        p.x.value = x < 2 ? 2 : x;
        p.y.value = y < 0 ? 0 : y;
        return;
    }
    float t = (mouse_x - p.left - 4) / INNER;
    held.at = t = t < 0 ? 0 : t > 1 ? 1 : t;
    if (row.action == SLIDER) {
        Slider *s = (Slider *)row.target;
        set_slider(s, s->min + t * (s->max - s->min));
    } else if (row.action == RANGE) {
        Range *r = (Range *)row.target;
        set_range(r, row.part, r->min + t * (r->max - r->min));
    } else if (row.action == CHOICE) {
        Choice *c = (Choice *)row.target;
        unsigned v = (unsigned)(t * (float)(c->count - 1) + .5f);
        if (v == c->value) return;
        c->value = v;
        changed(c, -1);
    } else if (row.action == CHANNEL) {
        Rgb *c = colour_at(row.target, row.index);
        if (!c) return;
        float v = __builtin_roundf(t * 255) / 255, &channel = row.part == 0 ? c->r : row.part == 1 ? c->g : c->b;
        if (v == channel) return;
        channel = v;
        changed(row.target, row.index);
    }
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
static Profile *profile_of(const Row &row) {              // null when the list no longer matches the row
    unsigned long long n = 0;
    Profile *list = profile_array(init_profile_list, &n);
    return row.index >= 0 && (unsigned long long)row.index < n && row.target == &list[row.index] ? &list[row.index] : nullptr;
}
static void bind(int key) {
    if (bound.row.action == BIND) set_module_bind(bound.row.target, key);
    else if (Profile *profile = profile_of(bound.row)) bind_profile_to_key(profile, key);
    bound = {};
}
static void add_to_list(List *list, const char *name) {
    Rgb red = {1, 0, 0};                                  // what the Default GUI gives a new entry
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
    if (!s[0]) {
        if (row.action == SLIDER || row.action == RANGE) stop_typing();      // keep the value
        return;
    }
    if (row.action == ADD) {
        List *list = (List *)row.target;
        if (!list->get_candidates) add_to_list(list, s);
        else
            for (unsigned i = 0; i < area_count; i++)     // the first suggestion
                if (areas[i].row.action == CANDIDATE && areas[i].row.target == list) { add_to_list(list, areas[i].row.text); break; }
    } else if (row.action == CREATE) {
        create_profile(s);
    } else if (row.action == HEX) {
        Rgb *c = colour_at(row.target, row.index);
        int digit[6], n = 0;
        for (; n < 6 && s[n]; n++) digit[n] = s[n] <= '9' ? s[n] - '0' : lower(s[n]) - 'a' + 10;
        if (n < 6 || !c) return;
        *c = {(float)(digit[0] << 4 | digit[1]) / 255, (float)(digit[2] << 4 | digit[3]) / 255, (float)(digit[4] << 4 | digit[5]) / 255};
        changed(row.target, row.index);
    } else if (parse(s, &v)) {
        if (row.action == SLIDER) {
            Slider *slider = (Slider *)row.target;
            set_slider(slider, slider->scale != 0 ? v / slider->scale : v);
        } else if (row.action == RANGE) {
            Range *range = (Range *)row.target;
            set_range(range, row.part, range->scale != 0 ? v / range->scale : v);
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
    held.row = a.row;
    held.panel = a.panel;
    held.dx = mouse_x - panels[a.panel].left;
    held.dy = mouse_y - panels[a.panel].top;
    held.scale = scale.value;
    held.at = 0;
}
static void left_click(Area a, const Row &editing, const Row &binding, double now) {
    Row &row = a.row;
    void *target = row.target;
    switch (row.action) {
    case MODULE: {
        Module *module = (Module *)target;
        if (prio == PRIO_PICK) {
            if (priority_supported(module)) {
                priority_toggle_member(module);
                priority_save();
                fade(module, now);
            }
            break;
        }
        if (module->flags & NO_TOGGLE) { entry(module)->fold.flip(now); break; }
        unsigned char on = !module->enabled;
        myau_mark_toggle(module, on, MYAU_TOGGLE_CLICK);
        queue_module_toggle(java_natives_world_module_manager, module, on);
        fade(module, now);
        break;
    }
    case MANAGER: entry(&profiles_read)->fold.flip(now); break;
    case PROFILE: {
        const char *name = target ? row.text : nullptr;
        // As in the Default GUI: reloading the current profile discards nothing that its file does not have.
        bool discards = get_profile_dirty() && !(name && is_current_profile(name));
        if (!discards || confirmed(PROFILE, profile_key(name), now)) run_profile_action(PROFILE_LOAD, name);
        break;
    }
    case UNLOAD: if (confirmed(UNLOAD, nullptr, now)) request_unload((GuiState *)gui_state_block); break;
    case TOGGLE:
        ((Toggle *)target)->value ^= 1;
        changed(target, -1);
        fade(target, now);
        break;
    case HOLD:
        ((Module *)target)->hold ^= 1;
        fade(&((Module *)target)->hold, now);
        break;
    case RANGE: {
        Range *r = (Range *)target;
        float middle = ((r->low + r->high) / 2 - r->min) / (r->max - r->min);
        row.part = mouse_x - panels[a.panel].left - 4 > middle * INNER;
        if (control_down()) start_typing_number(row, r->format, row.part ? r->high : r->low, r->scale); else hold(a);
        break;
    }
    case SLIDER: {
        Slider *slider = (Slider *)target;
        if (control_down()) start_typing_number(row, slider->format, slider->value, slider->scale); else hold(a);
        break;
    }
    case CHOICE: case CHANNEL: hold(a); break;
    case COLOUR: case ENTRY:
        if (row.action == ENTRY && ((List *)target)->kind != 1) break;
        if (expanded.setting == target && expanded.index == row.index) expanded = {};
        else expanded = {target, row.index};
        break;
    case HEX: start_typing(row, hex_colour_text_filter); break;
    case REMOVE: {
        List *list = (List *)target;
        if ((unsigned long long)row.index >= list->ops.count(list->ops.ctx)) break;
        list->ops.remove(list->ops.ctx, row.index);
        expanded = {};
        changed(list, 0);
        break;
    }
    case ADD: if (!same(editing, row)) start_typing(row, ((List *)target)->filter); break;
    case CANDIDATE:
        add_to_list((List *)target, row.text);
        stop_typing();
        break;
    case BIND: case PROFILE_BIND:                         // a second click gives up
        if (same(binding, row) || (row.action == BIND && ((Module *)target)->flags & NO_BIND)) break;
        bound.row = row;
        bound.key = row.action == BIND ? target : profile_key(((Profile *)target)->name);
        break;
    case CREATE: if (!same(editing, row)) start_typing(row, file_name_text_filter); break;
    case FOLDER:
        fade(&init_profile_list, now);
        run_profile_action(PROFILE_FOLDER, nullptr);
        break;
    case SAVE: case REMOVE_PROFILE: {
        Profile *profile = profile_of(row);
        if (!profile) break;
        const char *key = (const char *)profile_key(profile->name);
        if (!(row.action == SAVE && is_current_profile(profile->name)) && !confirmed(row.action, key, now)) break;
        fade(key + row.action, now);
        run_profile_action(row.action == SAVE ? PROFILE_SAVE : PROFILE_DELETE, profile->name);
        break;
    }
    }
}
// ---- module priority ----
static const float PAGE_W = 200;
static bool over(float x1, float y1, float x2, float y2) { return mouse_x >= x1 && mouse_x <= x2 && mouse_y >= y1 && mouse_y <= y2; }
static void page_area(int action, int index, float x1, float y1, float x2, float y2) {
    Row row = {action, nullptr, index, 0, nullptr, -1, 0};
    area(row, -1, x1, y1, x2, y2, -1e9f, 1e9f);
}
static void flush(float x1, float y1, float x2, float y2) {          // shapes, then texts, into the display list
    int clip[] = {OP_CLIP, bits(x1), bits(y1), bits(x2), bits(y2)}, unclip = OP_UNCLIP;
    ops.put(clip, 5);
    ops.put(shapes.data, shapes.n);
    ops.put(texts.data, texts.n);
    ops.put(&unclip, 1);
    shapes.n = texts.n = 0;
}
static void outline_colours(double now, bool lit, int *left, int *right) {
    *left = (int)0xff516395, *right = (int)0xff614385;
    if (!lit) return;
    double phase = now / 7.5;
    *left = rainbow_outlines.value ? hue(phase, .75f, 1, 130) : (int)0x96ffffff;
    *right = rainbow_outlines.value ? hue(phase + .7 / 7.5, .75f, 1, 130) : (int)0x96ffffff;
}
static void frame_op(float x1, float y1, float x2, float y2, bool lit, double now) {
    int left, right;
    outline_colours(now, lit, &left, &right);
    int op[] = {OP_PANEL, bits(x1), bits(y1), bits(x2), bits(y2), bits(10), (dark_background.value ? 110 : 130) << 24, left, right};
    ops.put(op, 9);
}
// "Priority" at the bottom left; "Done" while picking modules.
static void draw_priority_corner(float screen_h, double now, float unit) {
    // Above the info text at the bottom left (drawn by the Java side, in Minecraft's GUI scale), with some room.
    float above = watermark_top_px > 0 ? (float)watermark_top_px / unit : screen_h - 40;
    float x = 5, y = above - 8 - 16, x2 = x + WIDTH, y2 = y + 16;
    bool picking = prio == PRIO_PICK, hovered = over(x, y, x2, y2);
    frame_op(x - 2, y, x2 + 2, y2, hovered || picking, now);
    text(ops, picking ? "Done" : "Priority", -1, x, y + 4, 1, picking ? GREEN : hovered ? WHITE : (int)0xffdcdcdc, true, WIDTH - 2, x + WIDTH / 2, 1);
    if (picking) {
        char s[96];
        log_fmt(s, sizeof s, "Click modules to add or remove them (%d in the list)", priority_count());
        text(ops, s, -1, x, y - 9, .5f, sky(now), true, 400);
    }
    page_area(PRIO_CORNER, -1, x - 2, y, x2 + 2, y2);
}
static void page_button(int action, const char *label, float x1, float y, float x2, int colour) {
    bool hovered = over(x1, y, x2, y + ROW - 2);
    round_rect(x1, y, x2, y + ROW - 2, 4, hovered ? (int)0x50ffffff : 0x28ffffff);
    text(texts, label, -1, x1, y + 3, 1, colour, true, x2 - x1 - 4, (x1 + x2) / 2, 1);
    page_area(action, -1, x1, y, x2, y + ROW - 2);
}
static void draw_priority_page(float screen_w, float screen_h, double now) {
    int n = priority_count();
    float x = (screen_w - PAGE_W) / 2, y = screen_h * .12f, x2 = x + PAGE_W;
    if (x < 2) x = 2, x2 = x + PAGE_W;
    float body = TITLE + ROW + 2 * SMALL_ROW + (n ? n : 1) * ROW + 4;
    frame_op(x - 2, y, x2 + 2, y + body, true, now);
    text(ops, "Module priority", -1, x, y + 4, 1, (int)0xffdcdcdc, false, PAGE_W - 4, x + PAGE_W / 2, 1);
    shapes.n = texts.n = 0;
    float at = y + TITLE, third = (PAGE_W - 8) / 3;
    page_button(PRIO_BACK, "< Back", x + 2, at, x + 2 + third, WHITE);
    page_button(PRIO_ADD, "Add", x + 4 + third, at, x + 4 + 2 * third, GREEN);
    page_button(PRIO_RESET, asking(PRIO_RESET, &prio, now) ? "Confirm?" : "Reset", x + 6 + 2 * third, at, x2 - 2, RED);
    at += ROW;
    small("Higher rows win: while one acts, the ones below wait.", x, at + 2, sky(now), true, -(PAGE_W - WIDTH));
    small("Drag rows to reorder. Unlisted modules act as before.", x, at + 2 + SMALL_ROW - 2, GREY, false, -(PAGE_W - WIDTH));
    at += 2 * SMALL_ROW;
    prio_list_top = at;
    if (!n) small("Empty: every module uses Slinky's own order.", x, at + 4, GREY, false, -(PAGE_W - WIDTH));
    for (int pass = 0; pass < 2; pass++)                  // the dragged row last, on top
        for (int i = 0; i < n; i++) {
            bool dragged = i == prio_drag.from;
            if (dragged != (pass == 1)) continue;
            float ry = at + (float)i * ROW;
            if (dragged) {
                rect(x, ry, x2, ry + ROW, 0x18ffffff);   // where it will land
                ry = mouse_y - prio_drag.grab;
                rect(x - 1, ry, x2 + 1, ry + ROW, (int)0xc0202428);
            } else if (over(x, ry, x2, ry + ROW) && prio_drag.from < 0) rect(x, ry, x2, ry + ROW, 0x30000000);
            void *module = priority_at(i);
            char s[16];
            log_fmt(s, sizeof s, "#%d", i + 1);
            text(texts, s, -1, x + 4, ry + 4, 1, ENABLED, true, 18);
            text(texts, *(const char *const *)module, -1, x + 24, ry + 4, 1, WHITE, true, PAGE_W - 104);
            text(texts, priority_competes_for(module), -1, x2 - 78, ry + 6, .5f, GREY, false, 64);
            bool on_x = !dragged && over(x2 - 12, ry, x2, ry + ROW);
            text(texts, "x", 1, x2 - 9, ry + 4, 1, on_x ? RED : GREY, false, 8);
            if (!dragged) {
                page_area(PRIO_ROW, i, x, ry, x2, ry + ROW);
                page_area(PRIO_REMOVE, i, x2 - 12, ry, x2, ry + ROW);
            }
        }
    flush(x - 2, y, x2 + 2, screen_h);
}
static void prio_click(const Area &a, double now) {
    switch (a.row.action) {
    case PRIO_CORNER: prio = PRIO_PAGE; break;           // "Priority", or "Done" while picking
    case PRIO_BACK: prio = PRIO_OFF; break;
    case PRIO_ADD: prio = PRIO_PICK; break;
    case PRIO_RESET: if (confirmed(PRIO_RESET, &prio, now)) priority_reset(); break;
    case PRIO_REMOVE: {
        void *module = priority_at(a.row.index);
        if (module) { priority_toggle_member(module); priority_save(); }
        break;
    }
    case PRIO_ROW: prio_drag = {a.row.index, mouse_y - (prio_list_top + (float)a.row.index * ROW)}; break;
    }
}
static void prio_dragging() {
    if (prio_drag.from < 0) return;
    int n = priority_count();
    int to = (int)__builtin_floorf((mouse_y - prio_drag.grab - prio_list_top) / ROW + .5f);
    to = to < 0 ? 0 : to >= n ? n - 1 : to;
    if (to != prio_drag.from) { priority_move(prio_drag.from, to); prio_drag.from = to; }
}
static void prio_dropped() {
    if (prio_drag.from < 0) return;
    prio_drag.from = -1;
    priority_save();
}

static void click(int code, double now) {
    Area *hit = area_at_mouse();
    const Row editing = edit.row, binding = bound.row;
    bound = {};
    if (!hit || hit->row.action != CANDIDATE) stop_typing();
    if (!hit) return;
    const Area a = *hit;
    if (a.panel < 0) {
        if (code == 1) prio_click(a, now);
        return;
    }
    for (int i = 0; i + 1 < PANELS; i++)                  // bring the panel to the front
        if (order[i] == a.panel) { order[i] = order[i + 1]; order[i + 1] = a.panel; }
    Fold &fold = panels[a.panel].fold;
    if (a.row.action == NAME && code == 1) hold(a);
    else if (a.row.action == NAME || a.row.action == ICON) fold.flip(now);
    else if (fold.moving(now, PANEL_TIME)) return;
    else if (code == 1) left_click(a, editing, binding, now);
    else if (code == 2) {
        if (a.row.action == MODULE) entry(a.row.target)->fold.flip(now);
        else if (a.row.action == MANAGER) entry(&profiles_read)->fold.flip(now);
        else if (a.row.action == PROFILE && a.row.target) entry(profile_key(a.row.text))->fold.flip(now);
    }
}

// ---- input: queued by the window hook, handled at the start of the next frame ----
struct InputEvent { int type; union { int code; float wheel; }; union { int y; char text[4]; }; unsigned char down; };
enum { MOVE = 1, KEY = 2, WHEEL = 3 };
static InputEvent queue[64];
static unsigned queued;
static unsigned char queue_lock;
static void lock() { while (__atomic_exchange_n(&queue_lock, 1, __ATOMIC_ACQUIRE)) __builtin_ia32_pause(); }
static void unlock() { __atomic_store_n(&queue_lock, 0, __ATOMIC_RELEASE); }

extern "C" bool raven_click_gui_input(const void *event) {
    const InputEvent *e = (const InputEvent *)event;
    bool mouse = e->type == KEY && e->code >= 1 && e->code <= 3, typed = e->type == KEY && !mouse && wants_keys && e->down;
    if (e->type != MOVE && e->type != WHEEL && !mouse && !typed) return false;
    lock();
    if (e->type == MOVE && queued && queue[queued - 1].type == MOVE) queue[queued - 1] = *e;
    else if (queued < 64) queue[queued++] = *e;
    unlock();
    return typed;
}
extern "C" bool raven_click_gui_lets_through(int code, bool down) {
    if (!down) return true;                               // never leave a key stuck in the game
    return allow_movement.value && !wants_keys && code > 5 && code < KEY_COUNT && movement_keys[code];
}
static void handle(const InputEvent &e, float unit, double now) {
    if (e.type == MOVE) {
        mouse_px = e.code;
        mouse_py = e.y;
        mouse_x = (float)mouse_px / unit;
        mouse_y = (float)mouse_py / unit;
        return;
    }
    if (e.type == WHEEL) {
        float direction = e.wheel > 0 ? 1 : -1;
        if (control_down()) return set_slider(&scale, scale.value + .1f * direction);
        Area *a = area_at_mouse();
        if (!a || a->panel < 0 || !panels[a->panel].fold.open) return;
        panels[a->panel].scroll_target += direction * scroll_speed.value;
        panels[a->panel].scrolled = now;
        return;
    }
    if (bound.row.action && e.down && e.code > 2) {
        // Escape clears the bind. The GUI keeps its own, so that it can be opened again.
        if (e.code != KEY_ESCAPE) bind(e.code);
        else if (bound.row.target == GUI_MODULE) bound = {};
        else bind(0);
    } else if (e.code >= 1 && e.code <= 3) {
        if (e.code == 1) button = e.down;
        if (e.down) click(e.code, now);
        else if (e.code == 1) { held = {}; prio_dropped(); }
    } else if (edit.row.action && e.down) {
        unsigned long long n = __builtin_strlen(edit.text);
        if (e.code == KEY_ENTER) finish_typing();
        else if (e.code == KEY_ESCAPE) stop_typing();
        else if (e.code == KEY_BACKSPACE) { if (n) edit.text[n - 1] = 0; edit.replace = false; }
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
    }
}

// ---- every frame ----
// Raven turns the view by 8 and 5 degrees per tick while an arrow key is down. Spread over the frames here, and
// applied to the previous rotation too, like the game does for the mouse.
static void rotate(Jvm *jvm, void *minecraft, double dt) {
    int yaw = key_down(KEY_RIGHT) - key_down(KEY_LEFT), pitch = key_down(KEY_DOWN) - key_down(KEY_UP);
    if (!yaw && !pitch) return;
    void *player = get_local_player(jvm, minecraft);
    if (!player) return;
    Rot now = get_entity_rotation(jvm, player), previous = get_entity_prev_rotation(jvm, player);
    float turn = (float)(yaw * 160 * dt), target = now.pitch + (float)(pitch * 100 * dt);
    float tilt = (target > 90 ? 90 : target < -90 ? -90 : target) - now.pitch;
    set_entity_rotation(jvm, player, {now.yaw + turn, now.pitch + tilt});
    set_entity_prev_rotation(jvm, player, {previous.yaw + turn, previous.pitch + tilt});
}
static void let_go() {
    held = {};
    prio_drag.from = -1;
    bound = {};
    armed = {};
    stop_typing();
    button = wants_keys = false;
    area_count = 0;                                       // the lists behind the areas can change while the GUI is closed
    lock();
    queued = 0;
    unlock();
    reset_drag_state(gui_state_block);
}
static void opened(JNIEnv *env, void *minecraft) {
    let_go();
    prio = PRIO_OFF;
    close_popup_now(gui_state_block);
    profiles_read = 0;
    for (bool &key : movement_keys) key = false;
    jstring names = (jstring)(*env)->CallStaticObjectMethod(env, hud, hud_open, minecraft, (int)!allow_movement.value);
    if ((*env)->ExceptionCheck(env)) {
        hud_log_exception(env, "raven");
        return;
    }
    const char *s = names ? (*env)->GetStringUTFChars(env, names, nullptr) : nullptr;
    if (s) {                                              // LWJGL's key names, one per line. The client's are the same
        for (int code = 6; code < KEY_COUNT; code++) {
            const char *name = mouse_button_name(code);
            unsigned long long n = __builtin_strlen(name);
            for (const char *at = s; *at; at++)
                if ((at == s || at[-1] == '\n') && !__builtin_strncmp(at, name, n) && at[n] == '\n') movement_keys[code] = true;
        }
        (*env)->ReleaseStringUTFChars(env, names, s);
    }
    if (names) (*env)->DeleteLocalRef(env, names);
}
static void closed(JNIEnv *env) {
    let_go();
    (*env)->CallStaticVoidMethod(env, hud, hud_close, 0);
    if ((*env)->ExceptionCheck(env)) (*env)->ExceptionClear(env);
    // The panels stay where they were left. This writes only when something changed.
    int error = autosave_latest_settings(java_natives_world_module_manager, init_profile_list);
    if (error) slinky_logf("raven: saving the panel positions failed=%d", error);
}
extern "C" void raven_click_gui_shutdown(void *event) {
    Ctx *ctx = ((Hook *)event)->ctx;
    if (!hud || !ctx || !ctx->jvm) return;
    JNIEnv *env = ((Jvm *)ctx->jvm)->env;
    if ((*env)->ExceptionCheck(env)) return;
    (*env)->CallStaticVoidMethod(env, hud, hud_close, 1);
    if ((*env)->ExceptionCheck(env)) (*env)->ExceptionClear(env);
}
static void draw_list(JNIEnv *env, void *minecraft, float unit) {
    jintArray list = (*env)->NewIntArray(env, (jsize)ops.n);
    jstring lines = list ? (*env)->NewStringUTF(env, strings) : nullptr;
    if (lines) {
        (*env)->SetIntArrayRegion(env, list, 0, (jsize)ops.n, (const jint *)ops.data);
        int flags = (dark_background.value ? DARK : 0) | (hide_player_model.value ? HIDE_PLAYER : 0) | (hide_watermark.value ? HIDE_WATERMARK : 0);
        jstring error = (jstring)(*env)->CallStaticObjectMethod(env, hud, hud_render, minecraft, list, lines, flags, (double)unit,
                                                                (int)background_blur.value, mouse_px, mouse_py);
        failures = hud_call_succeeded(env, error, "raven", &logged) ? 0 : failures + 1;
        if (hud_watermark_top) watermark_top_px = (*env)->GetStaticIntField(env, hud, hud_watermark_top);
        if (failures == MAX_FAILURES) slinky_logf("raven: ClickGUI renderer keeps failing, the GUI falls back to the Default style");
        (*env)->DeleteLocalRef(env, lines);
    } else if ((*env)->ExceptionCheck(env)) (*env)->ExceptionClear(env);
    if (list) (*env)->DeleteLocalRef(env, list);
}

extern "C" void raven_click_gui_frame(Jvm *jvm, void *minecraft, int width, int height, double now) {
    JNIEnv *env = jvm->env;
    if (!hud || (*env)->ExceptionCheck(env)) return;
    bool open = GUI_MODULE->enabled == 1 && raven_click_gui_active();
    if (open != shown) {
        shown = open;
        if (open) opened(env, minecraft);
        else closed(env);
    }
    if (!open || width <= 0 || height <= 0) return;
    static double last;
    double dt = now - last;
    last = now;
    if (dt < 0 || dt > .1) dt = .1;

    // The scale stays put while its own slider is being dragged.
    float unit = held.row.action == SLIDER && held.row.target == &scale ? held.scale : scale.value;
    InputEvent events[64];
    lock();
    unsigned n = queued;
    __builtin_memcpy(events, queue, n * sizeof *events);
    queued = 0;
    unlock();
    mouse_x = (float)mouse_px / unit;
    mouse_y = (float)mouse_py / unit;
    for (unsigned i = 0; i < n; i++) {
        // A press and release within one frame still moves the slider to the click.
        if (held.row.action && events[i].type == KEY && !events[i].down) drag_held((float)width / unit, (float)height / unit);
        handle(events[i], unit, now);
    }
    float screen_w = (float)width / unit, screen_h = (float)height / unit;
    if (held.row.action && button) drag_held(screen_w, screen_h);
    if (reset_positions.value) {
        reset_positions.value = 0;
        for (Panel &p : panels) {
            p.x.value = p.y.value = -1;
            p.scroll = p.scroll_target = 0;
            if (p.fold.open) p.fold.flip(now);
        }
    }
    wants_keys = bound.row.action || edit.row.action;
    if (allow_rotating.value && !wants_keys) rotate(jvm, minecraft, dt);
    if (!wants_keys && now > profiles_read + 2) {         // profiles can be added or removed in their folder
        profiles_read = now;
        load_profiles(init_profile_list);
    }

    place_panels(screen_w, screen_h);
    Area *top = area_at_mouse();
    int front = top ? top->panel : -1;
    ops.n = strings_n = area_count = 0;
    if (prio == PRIO_PAGE) {
        if (button) prio_dragging();
        draw_priority_page(screen_w, screen_h, now);
    } else {
        for (int index : order) draw_panel(index, screen_h, index == front, now, dt);
        shapes.n = texts.n = 0;
        draw_priority_corner(screen_h, now, unit);
    }
    strings[strings_n] = 0;
    draw_list(env, minecraft, unit);
}
