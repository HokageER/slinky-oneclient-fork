// Ctrl + click on a slider: typing a number instead of dragging. Shared by the Default and the Raven GUI.
#pragma once

// Is Ctrl down right now? Asks Windows, not the key table: that one misses a release while another window has the focus.
extern "C" bool control_key_held();   // protected/input.cpp

// The number in a formatted value, without its unit: "12.50x" -> "12.50". `out` is filled with zeros after it,
// which the text filters rely on.
static inline void slider_typing_number(char *out, unsigned capacity, const char *formatted) {
    __builtin_memset(out, 0, capacity);
    const char *s = formatted;
    while (*s && !(*s >= '0' && *s <= '9')) s++;
    unsigned n = 0;
    if (s > formatted && *s && s[-1] == '-') out[n++] = '-';
    for (; n + 1 < capacity && ((*s >= '0' && *s <= '9') || *s == '.' || *s == ','); s++) out[n++] = *s;
}
