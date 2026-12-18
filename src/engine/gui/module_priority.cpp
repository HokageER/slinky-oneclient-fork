// Module priority (see include/slinky/module_priority.h): the order, the checks the modules call, the saved list,
// and its page in the click GUI: a "Priority" button at the bottom left opens it; "Add" goes back to the module
// cards to pick modules (a click on a card adds or removes it), "Done" returns; rows are dragged into order;
// "Reset" puts Slinky's own order back; "Back" closes the page.
#include "slinky/engine.h"
#include "slinky/gui_state.h"
#include "slinky/module_priority.h"

extern "C" char aim_assist_module_descriptor[], auto_clicker_module_descriptor[], clutch_module_descriptor[], block_in_module_descriptor[],
    knockback_displace_module_descriptor[], bridge_assist_module_descriptor[], auto_tool_module_descriptor[], auto_weapon_module_descriptor[],
    auto_pot_module_descriptor[], auto_rod_module_descriptor[], auto_soup_module_descriptor[];
FN(double, time_now, ());
FN(bool, update_rotation_priority_peak, (unsigned v));

// The modules that compete for something, and what for (shown on the page).
static void *const supported[] = {aim_assist_module_descriptor, auto_clicker_module_descriptor, clutch_module_descriptor, block_in_module_descriptor,
                                  knockback_displace_module_descriptor, bridge_assist_module_descriptor, auto_tool_module_descriptor,
                                  auto_weapon_module_descriptor, auto_pot_module_descriptor, auto_rod_module_descriptor, auto_soup_module_descriptor};
static const char *const competes[] = {"rotation", "attack clicks", "rotation, hotbar", "rotation", "rotation", "hotbar", "hotbar",
                                       "hotbar", "hotbar", "hotbar", "hotbar"};
enum { SUPPORTED = sizeof supported / sizeof *supported, DEFAULTS = 4 };
// Slinky's own order: the rotation priorities it gives them (1000, 500, 200, 100).
static void *const defaults[DEFAULTS] = {clutch_module_descriptor, block_in_module_descriptor, knockback_displace_module_descriptor,
                                         aim_assist_module_descriptor};
static void *order[SUPPORTED] = {clutch_module_descriptor, block_in_module_descriptor, knockback_displace_module_descriptor,
                                 aim_assist_module_descriptor};
static int count = DEFAULTS;
static bool custom;                    // the list is not Slinky's own order: the checks below apply
static double active_at[SUPPORTED];    // when each last acted
static const double HOLD = 0.2;        // how long a module counts as active after it acted, in seconds

static const char *name_of(void *module) { return *(const char *const *)module; }
static int index_of(void *module) {
    for (int i = 0; i < SUPPORTED; i++) if (supported[i] == module) return i;
    return -1;
}
static int rank(void *module) {
    for (int i = 0; i < count; i++) if (order[i] == module) return i;
    return -1;
}
static void changed() {
    custom = count != DEFAULTS;
    for (int i = 0; !custom && i < DEFAULTS; i++) custom = order[i] != defaults[i];
}

extern "C" bool priority_supported(void *module) { return index_of(module) >= 0; }
extern "C" bool priority_is_member(void *module) { return rank(module) >= 0; }
extern "C" void priority_active(void *module) {
    int i = index_of(module);
    if (i >= 0) active_at[i] = time_now();
}
extern "C" bool priority_blocked(void *module) {
    int r = rank(module);
    if (!custom || r <= 0) return false;      // unlisted modules keep their own behaviour
    double now = time_now();
    for (int i = 0; i < r; i++) {
        double at = active_at[index_of(order[i])];
        if (at > 0 && now - at < HOLD) return true;
    }
    return false;
}
extern "C" bool priority_rotation(void *module, unsigned slinky_priority) {
    if (!custom) {
        bool ok = update_rotation_priority_peak(slinky_priority);
        if (ok) priority_active(module);
        return ok;
    }
    int r = rank(module);
    if (r >= 0 && priority_blocked(module)) return false;
    // Listed modules bid above every unlisted one, in list order.
    bool ok = update_rotation_priority_peak(r >= 0 ? 100000u - 100u * (unsigned)r : slinky_priority);
    if (ok) priority_active(module);
    return ok;
}
extern "C" bool priority_outranks(void *module, void *other) {
    if (!custom) return false;
    int a = rank(module), b = rank(other);
    return a >= 0 && b >= 0 && a < b;
}
extern "C" void priority_toggle_member(void *module) {
    int r = rank(module);
    if (r >= 0) {
        for (int i = r; i + 1 < count; i++) order[i] = order[i + 1];
        count--;
    } else if (index_of(module) >= 0 && count < SUPPORTED) {
        order[count++] = module;
    }
    changed();
}
static void save_now();
static void reset_order(void *, void *) {
    for (int i = 0; i < DEFAULTS; i++) order[i] = defaults[i];
    count = DEFAULTS;
    changed();
    save_now();
}

// ---- saved with the settings and in profiles: "module_priority": ["Aim Assist", ...] ----
struct cJSON;
struct JItem { JItem *next, *prev, *child; int type; const char *valuestring; };
FN(cJSON *, cjson_add_array_to_object, (cJSON *object, const char *name));
FN(cJSON *, cjson_create_string, (const char *text));
FN(int, cjson_add_item_to_array, (cJSON *array, cJSON *item));
FN(cJSON *, cjson_get_object_item, (const cJSON *object, const char *name));
FN(int, cjson_is_array, (const cJSON *object));
FN(int, cjson_is_string, (const cJSON *object));
FN(int, libc_strcmp, (const char *left, const char *right));
extern "C" void module_priority_store(void *root) {
    cJSON *list = cjson_add_array_to_object((cJSON *)root, "module_priority");
    for (int i = 0; list && i < count; i++) {
        cJSON *name = cjson_create_string(name_of(order[i]));
        if (name) cjson_add_item_to_array(list, name);
    }
}
// A file without the key (the original Slinky's, or older) leaves the order as it is.
extern "C" void module_priority_restore(void *root) {
    JItem *list = (JItem *)cjson_get_object_item((cJSON *)root, "module_priority");
    if (!list || !cjson_is_array((cJSON *)list)) return;
    count = 0;
    for (JItem *e = list->child; e; e = e->next) {
        if (!cjson_is_string((cJSON *)e)) continue;
        for (int i = 0; i < SUPPORTED; i++)
            if (libc_strcmp(name_of(supported[i]), e->valuestring) == 0 && rank(supported[i]) < 0) order[count++] = supported[i];
    }
    changed();
}

// ---- the page in the click GUI ----
struct R16t { float x, y, w, h; };
struct V4t { float x, y, z, w; };
struct GWin { void *ig; double t; void *padding_10; float w, h, scale; };
FN(R16t, add_cell, (GuiState *gui, float h));
FN(R16t, make_rect, (float x, float y, float w, float h));
FN(R16t, inset_rect, (R16t r, float d));
FN(V4t, nvg_rgba_f, (float r, float g, float b, float a));
FN(void, nvg_FillColor, (void *nvg, V4t *c));
FN(void, nvg_FontSize, (void *nvg, float size));
FN(void, nvg_Save, (void *nvg));
FN(void, nvg_Restore, (void *nvg));
FN(void, nvg_GlobalAlpha, (void *nvg, float a));
FN(void, draw_rect_rounded, (GWin *w, const R16t *r, float round));
FN(float, draw_text, (GWin *w, R16t r, int align, int col, const void *text));
FN(bool, clicked_inside_r_frame_p, (GuiState *gui, R16t r)) __asm__("clicked_inside_r_frame");
FN(bool, mouse_over_rect_r_p, (GuiState *gui, const R16t *r)) __asm__("mouse_over_rect_r");
FN(void, confirmation_popup_formatted_message, (GuiState *gui, void *context, void *callback, const char *fmt, ...));
FN(int, autosave_latest_settings, (void *manager, void *profiles));
extern "C" void *java_natives_world_key_state_table_one_byte, *init_profile_list;
extern "C" char java_natives_world_module_manager[];
extern "C" const float gui_panel_grey_level, gui_tab_highlight_grey_level, gui_card_background_grey_level, colour_level_0_866667;

enum { MAIN, PAGE, PICK };
static int page;
static int dragging = -1;
static float grab;                     // where in the row it was picked up
extern "C" bool priority_picking() { return page == PICK; }

static V4t grey(float k, float a = 1.0f) { return nvg_rgba_f(k, k, k, a); }
static void fill(GWin *w, V4t c) { nvg_FillColor(w->ig, &c); }
FN(void, set_profile_dirty, (unsigned char v));
// Into the settings at once, and the profile marked changed, as a moved slider does.
static void save_now() {
    set_profile_dirty(1);
    autosave_latest_settings(java_natives_world_module_manager, init_profile_list);
}
// A text button: highlighted under the mouse. True when clicked.
static bool button(GuiState *gui, GWin *w, R16t r, const char *text, bool danger = false) {
    bool over = mouse_over_rect_r_p(gui, &r);
    if (over) {
        fill(w, grey(gui_tab_highlight_grey_level));
        draw_rect_rounded(w, &r, r.h / 2);
    }
    nvg_FontSize(w->ig, 16.0f);
    fill(w, danger ? (over ? nvg_rgba_f(0.933333f, 0.345098f, 0.345098f, 1) : nvg_rgba_f(0.866667f, 0.278431f, 0.278431f, 1))
                   : grey(over ? 1.0f : colour_level_0_866667));
    draw_text(w, r, 1, 0, text);
    return clicked_inside_r_frame_p(gui, r);
}
static R16t corner_button(GuiState *gui, GWin *w) { return make_rect(12.0f, w->h - 40.0f, 110.0f, 28.0f); }

// At the start of the frame, before the page: the corner button takes its click first. `scroll`: the page's.
extern "C" void priority_gui_begin(GuiState *gui, GWin *w) {
    if (gui->card_open_progress == 0.0f) page = MAIN, dragging = -1;    // the window just opened
    if (page == PAGE) return;                                           // the page has its own Back
    R16t r = corner_button(gui, w);
    r.y += gui->scroll;                                                 // hit test in page space
    if (clicked_inside_r_frame_p(gui, r)) page = PAGE;    // "Priority", or "Done" while picking
}
// At the end of the frame, unscrolled, over the page.
extern "C" void priority_gui_end(GuiState *gui, GWin *w) {
    if (page == PAGE) return;
    R16t r = corner_button(gui, w);
    void *nvg = w->ig;
    fill(w, grey(gui_panel_grey_level));
    draw_rect_rounded(w, &r, 14.0f);
    R16t hit = r;
    hit.y += gui->scroll;
    bool over = mouse_over_rect_r_p(gui, &hit);
    nvg_FontSize(nvg, 15.0f);
    if (page == PICK) {
        fill(w, over ? nvg_rgba_f(0.4f, 1.0f, 0.65f, 1) : nvg_rgba_f(0.24f, 0.88f, 0.54f, 1));
        draw_text(w, r, 1, 0, "Done");
        char hint[80];
        log_fmt(hint, sizeof hint, "Click modules to add or remove them (%d in the list)", count);
        fill(w, grey(colour_level_0_866667));
        draw_text(w, make_rect(r.x + r.w + 10.0f, r.y, 400.0f, r.h), 0, 0, hint);
    } else {
        fill(w, grey(over ? 1.0f : colour_level_0_866667));
        draw_text(w, r, 1, 0, "Priority");
    }
}

// The page itself, in place of the tab bar and the module cards. True when it drew.
extern "C" bool priority_gui_page(GuiState *gui, GWin *w) {
    if (page != PAGE) return false;
    void *nvg = w->ig;
    // header: Back | title | Add  Reset
    R16t bar = add_cell(gui, 42.0f);
    fill(w, grey(gui_panel_grey_level));
    draw_rect_rounded(w, &bar, 20.0f);
    R16t in = inset_rect(bar, 6.0f);
    nvg_FontSize(nvg, 16.0f);
    fill(w, grey(1.0f));
    draw_text(w, bar, 1, 0, "Module priority");
    if (button(gui, w, make_rect(in.x, in.y, 90.0f, in.h), "< Back")) {
        page = MAIN;
        dragging = -1;
    }
    if (button(gui, w, make_rect(in.x + in.w - 190.0f, in.y, 90.0f, in.h), "Add")) page = PICK, dragging = -1;
    if (button(gui, w, make_rect(in.x + in.w - 90.0f, in.y, 90.0f, in.h), "Reset", true))
        confirmation_popup_formatted_message(gui, nullptr, (void *)reset_order, "Reset to Slinky's default priority order?");
    R16t note = add_cell(gui, 20.0f);
    nvg_FontSize(nvg, 14.0f);
    fill(w, grey(0.6f));
    draw_text(w, note, 0, 0, custom ? "Top wins: while a module is active, the ones below it wait. Drag rows to reorder."
                                    : "Slinky's default order. Drag rows to reorder, or Add modules.");
    if (!count) {
        R16t empty = add_cell(gui, 42.0f);
        fill(w, grey(gui_card_background_grey_level));
        draw_rect_rounded(w, &empty, 20.0f);
        nvg_FontSize(nvg, 15.0f);
        fill(w, grey(colour_level_0_866667));
        draw_text(w, empty, 1, 0, "No modules: each keeps its own behaviour. Add some, or Reset.");
        return true;
    }

    // rows: lay them all out first, then move the one being dragged, then draw
    R16t slot[SUPPORTED];
    for (int i = 0; i < count; i++) slot[i] = add_cell(gui, 42.0f);
    float mouse = gui->mouse_scene.y;
    bool held = (((unsigned char *)java_natives_world_key_state_table_one_byte)[1] & 1) != 0;
    int remove = -1;
    if (dragging < 0) {
        for (int i = 0; i < count; i++) {
            R16t x = make_rect(slot[i].x + slot[i].w - 92.0f, slot[i].y + 8.0f, 80.0f, slot[i].h - 16.0f);
            if (button(gui, w, x, "Remove")) remove = i;
            else if (clicked_inside_r_frame_p(gui, slot[i])) dragging = i, grab = mouse - slot[i].y;
        }
    }
    if (remove >= 0) {
        priority_toggle_member(order[remove]);
        save_now();
        return true;
    }
    if (dragging >= 0) {
        if (!held) {
            dragging = -1;
            save_now();
        } else {
            float y = mouse - grab + slot[0].h / 2;
            int to = 0;
            for (int i = 1; i < count; i++) if (y >= slot[i].y) to = i;
            while (to != dragging) {             // move it one place at a time
                int next = dragging + (to > dragging ? 1 : -1);
                void *t = order[dragging];
                order[dragging] = order[next];
                order[next] = t;
                dragging = next;
            }
            changed();
        }
    }
    for (int pass = 0; pass < 2; pass++) {       // the dragged row last, on top
        for (int i = 0; i < count; i++) {
            if ((i == dragging) != (pass == 1)) continue;
            R16t r = slot[i];
            if (i == dragging) {
                fill(w, grey(gui_card_background_grey_level, 0.5f));
                draw_rect_rounded(w, &r, 20.0f);    // where it will land
                r.y = mouse - grab;
            }
            fill(w, i == dragging ? grey(gui_tab_highlight_grey_level) : grey(gui_card_background_grey_level));
            draw_rect_rounded(w, &r, 20.0f);
            R16t text = inset_rect(r, 12.0f);
            char number[8];
            log_fmt(number, sizeof number, "#%d", i + 1);
            nvg_FontSize(nvg, 16.0f);
            fill(w, nvg_rgba_f(gui->accent_color.r, gui->accent_color.g, gui->accent_color.b, 1));
            draw_text(w, make_rect(text.x, text.y, 40.0f, text.h), 0, 0, number);
            fill(w, grey(1.0f));
            float nw = draw_text(w, make_rect(text.x + 40.0f, text.y, text.w - 40.0f, text.h), 0, 0, name_of(order[i]));
            nvg_FontSize(nvg, 14.0f);
            fill(w, grey(0.6f));
            int k = index_of(order[i]);
            draw_text(w, make_rect(nw + 12.0f, text.y, 200.0f, text.h), 0, 0, k >= 0 ? competes[k] : "");
            if (i != dragging) {                    // the Remove button: drawn here so it sits over the row
                R16t x = make_rect(r.x + r.w - 92.0f, r.y + 8.0f, 80.0f, r.h - 16.0f);
                bool over = mouse_over_rect_r_p(gui, &x) && dragging < 0;
                nvg_FontSize(nvg, 14.0f);
                fill(w, over ? nvg_rgba_f(0.933333f, 0.345098f, 0.345098f, 1) : grey(0.6f));
                draw_text(w, x, 1, 0, "Remove");
            }
        }
    }
    return true;
}

// On a module card while picking: a click adds or removes it; listed cards are tinted, the others dimmed.
// Returns the background colour to use; *dim: draw the card faded.
extern "C" bool priority_card_pick(GuiState *gui, void *module, R16t card, V4t *background, float *alpha) {
    if (page != PICK) return false;
    bool ok = priority_supported(module);
    if (clicked_inside_r_frame_p(gui, card) && ok) {
        priority_toggle_member(module);
        save_now();
    }
    *alpha = ok ? 1.0f : 0.3f;
    if (priority_is_member(module)) {
        GuiColor a = gui->accent_color;
        float k = background->x;
        *background = nvg_rgba_f(k + (a.r - k) * 0.25f, k + (a.g - k) * 0.25f, k + (a.b - k) * 0.25f, 1);
    }
    return true;
}

// ---- for the Raven style's page (src/logic/visual/raven_click_gui.cpp) ----
extern "C" int priority_count() { return count; }
extern "C" void *priority_at(int r) { return r >= 0 && r < count ? order[r] : nullptr; }
extern "C" const char *priority_competes_for(void *module) {
    int i = index_of(module);
    return i >= 0 ? competes[i] : "";
}
extern "C" void priority_move(int from, int to) {
    if (from < 0 || from >= count || to < 0 || to >= count || from == to) return;
    void *moving = order[from];
    for (int i = from; i < to; i++) order[i] = order[i + 1];
    for (int i = from; i > to; i--) order[i] = order[i - 1];
    order[to] = moving;
    changed();
}
extern "C" void priority_reset() { reset_order(nullptr, nullptr); }
extern "C" void priority_save() { save_now(); }
