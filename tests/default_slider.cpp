#include <stdio.h>
#include <stdarg.h>
#include <string.h>
#include <math.h>
#include "slinky/gui_state.h"
struct R { float x, y, w, h; }; struct P { long long a, b; };
struct Ev { int type; union { int key; float wheel; }; union { int y; unsigned char ch[4]; }; unsigned char down; };
extern "C" {
bool ctrl; bool control_key_held() { return ctrl; }
bool point_in_rect(P r, unsigned long long m) { R q; memcpy(&q, &r, 16); float p[2]; memcpy(p, &m, 8); return p[0] >= q.x && p[0] < q.x + q.w && p[1] >= q.y && p[1] < q.y + q.h; }
unsigned long long libc_strlen(const char *s) { return strlen(s); } float libc_roundf(float f) { return roundf(f); } void *libc_memcpy(void *a, const void *b, unsigned long long n) { return memcpy(a, b, n); }
int libc_snprintf(char *b, unsigned long long n, const char *f, ...) { va_list a; va_start(a, f); int r = vsnprintf(b, n, f, a); va_end(a); return r; }
extern const float tenth_b = .1f; extern const double factor_0_1_in_gui_controls = .1; extern const char fmt_float_2dp[] = "%0.2f"; char value_label_buffer[0x40];
bool handle_gui_input(GuiState *, Ev *); void mark_click_consumed(GuiState *); void reset_drag_state(GuiState *);
unsigned char draw_slider_track(GuiState *, const R *, const R *, float, float, float, float, unsigned char *, float *); const char *slider_value_text(GuiState *, float *, const char *, float);
bool dragged_item_is(GuiState *, void *);
}
static GuiState *g; static float val = 3; static unsigned char active; static const char *shown; static bool bad; static const char *fmt = "%.2fx"; static float scale_factor;
#define CHECK(c) do { if (!(c)) { bad = true; printf("FAIL line %d: val=%.2f shown=[%s] mode=%d active=%d\n", __LINE__, val, shown ? shown : "-", g->input_mode, active); } } while (0)
static void frame() { R t = {100, 0, 100, 4}, h = {0, 0, 200, 20}; draw_slider_track(g, &t, &h, 0, 10, .5f, scale_factor, &active, &val); shown = active ? slider_value_text(g, &val, fmt, scale_factor) : nullptr; g->click_consumed = g->click_capture; }
static void key(int k, bool d) { Ev e = {}; e.type = 2; e.key = k; e.down = d; handle_gui_input(g, &e); }
static void chr(const char *s) { for (; *s; s++) { Ev e = {}; e.type = 2; e.down = 1; e.ch[0] = *s; handle_gui_input(g, &e); } frame(); }
static void at(float x) { g->mouse_scene.x = x; g->mouse_scene.y = 5; }
static void click(float x) { at(x); key(1, true); frame(); }
static void up() { key(1, false); frame(); }
static void drags() { click(120); CHECK(val == 2 && !strcmp(shown, "2.00x")); at(170); frame(); CHECK(val == 7); up(); CHECK(!active); at(130); frame(); CHECK(val == 7); }
int main() {
    alignas(GuiState) static unsigned char mem[0x2000]; g = (GuiState *)mem;
    drags();
    ctrl = true; key(100, true); key(100, false); ctrl = false; drags();        // Ctrl tapped with the GUI open
    key(100, true); reset_drag_state(g); drags();                               // its release never seen
    g->numeric_drag_enabled = 1; drags();                                       // stuck flag from anywhere
    ctrl = true; click(150); ctrl = false; CHECK(val == 7 && !strcmp(shown, "7.00")); up(); CHECK(active && !strcmp(shown, "7.00"));
    at(110); frame(); CHECK(val == 7);
    chr("z"); CHECK(!strcmp(shown, "7.00")); chr("4.5"); CHECK(!strcmp(shown, "4.5") && val == 7); key(0x55, true); frame(); CHECK(val == 4.5f && g->input_mode == 0 && !active); drags();
    ctrl = true; click(150); ctrl = false; up(); key(0x53, true); key(0x53, true); frame(); CHECK(!strcmp(shown, "7.")); key(0x53, true); key(0x53, true); frame(); CHECK(!strcmp(shown, "7.00x"));   // empty: the value
    key(0x55, true); frame(); CHECK(val == 7 && g->input_mode == 0 && !active); drags();
    ctrl = true; click(150); ctrl = false; chr("2"); key(0x57, true); frame(); CHECK(val == 7 && !active); at(110); frame(); CHECK(val == 7); up(); drags();      // Escape, button still down
    ctrl = true; click(150); ctrl = false; chr("2"); key(0x55, true); frame(); CHECK(val == 2 && !active); at(190); frame(); CHECK(val == 2); up(); drags();      // Enter, button still down
    ctrl = true; click(150); ctrl = false; up(); at(500); key(1, true); frame(); CHECK(g->input_mode == 0 && val == 7 && !active); up(); drags();      // click elsewhere
    ctrl = true; click(150); ctrl = false; reset_drag_state(g); frame(); CHECK(!active && val == 7); drags();      // closed while typing
    fmt = "%.0f%%"; val = 7; ctrl = true; click(150); CHECK(!strcmp(shown, "7")); up(); chr("-3"); key(0x55, true); frame(); CHECK(val == 0); ctrl = false;
    scale_factor = 10; val = 4; ctrl = true; click(150); CHECK(!strcmp(shown, "40")); up(); ctrl = false;
    chr("65"); CHECK(!strcmp(shown, "65") && val == 4); key(0x55, true); frame(); CHECK(val == 6.5f && !active);
    fmt = "%.2fx"; scale_factor = 0; drags(); // editing a scaled value must not change later normal drags
    puts(bad ? "FAILED" : "ALL OK"); return bad ? 1 : 0;
}
