"""Exercise the Drum touch dispatcher with a host compiler and emWin stubs."""

import os
from pathlib import Path
import shlex
import subprocess
import tempfile


ROOT = Path(__file__).resolve().parents[2]
SOURCE = ROOT / "MainMCU" / "GUI" / "Screens" / "drum_screen.c"

PREAMBLE = r"""
#include <assert.h>
#include <stdint.h>

typedef struct { int x, y, Pressed; } GUI_PID_STATE;
typedef struct {
    int MsgId, hWin, hWinSrc;
    union { int v; const void *p; } Data;
} WM_MESSAGE;
enum { MY_MESSAGE_1 = 0x400, MSG_TAP = 0, MSG_LONGTAP, MSG_ADD, MSG_SUB,
       Filter_data = 5, SHORTTAPTIME = 300, LONGTAPTIME = 600 };
static int hWin_Drum = 2, active = 2, valid = 2, count, last_id, last_value;
static uint8_t is_para_slide;
static uint32_t now, Drumfirst_pressed_time, Drumfirst_unpressed_time;
static uint32_t GetSysTime(void) { return now; }
static int WM_GetActiveWindow(void) { return active; }
static int WM_IsWindow(int window) { assert(window); return window == valid; }
static void WM_SendMessage(int window, WM_MESSAGE *msg) {
    assert(window == hWin_Drum && window == active && WM_IsWindow(window));
    assert(msg && msg->hWin == 0 && msg->hWinSrc == 0);
    ++count;
    last_id = msg->MsgId;
    last_value = msg->Data.v;
}
"""

CHECKS = r"""
static void gesture(int x, int pressed, uint32_t delay) {
    const GUI_PID_STATE state = {x, 400, pressed};
    now += delay;
    DrumTouchUserFunc(&state);
}

static void tap(int x) {
    gesture(x, 1, 150);
    gesture(x, 0, 20);
}

static void expect(int expected_count, int id, int value) {
    assert(count == expected_count && last_id == id && last_value == value);
}

int main(void) {
    /* Tempo, Volume and Sync use different ranges for the same gestures. */
    const int centers[] = {166, 400, 627};
    const int first_add_values[] = {53, 52, 53};
    int expected = 0;
    for (int knob = 0; knob < 3; ++knob) {
        const int base = MY_MESSAGE_1 + knob * 4;
        const int x = centers[knob];
        tap(x);
        expect(++expected, base + MSG_TAP, 50);

        gesture(x, 1, 150);
        gesture(x, 1, LONGTAPTIME);
        expect(++expected, base + MSG_LONGTAP, 50);
        gesture(x, 0, 1);
        assert(count == expected);

        gesture(x, 1, 150);
        gesture(x + Filter_data, 1, 10);
        assert(count == expected);
        gesture(x + Filter_data + 1, 1, 10);
        expect(++expected, base + MSG_ADD, first_add_values[knob]);
        gesture(778, 1, 10);
        expect(++expected, base + MSG_ADD, 100);
        gesture(20, 1, 10);
        expect(++expected, base + MSG_SUB, 0);
        assert(is_para_slide);
        gesture(20, 0, 10);
        assert(!is_para_slide && count == expected);
    }

    active = 3;  /* Valid Drum window, but not active. */
    tap(400);
    assert(count == expected);

    active = hWin_Drum;
    valid = 3;  /* Active handle matches the stored Drum handle, but is stale. */
    tap(400);
    assert(count == expected);

    active = hWin_Drum = 0;  /* No window. */
    tap(400);
    assert(count == expected);
}
"""


def main():
    source = SOURCE.read_text(encoding="utf-8")
    rects_start = source.index("static const uint16_t DrumFocusRectXY[")
    rects_end = source.index("static const uint16_t Line3XY[", rects_start)
    start = source.index("DrumTouchUserFunc(const GUI_PID_STATE * pState)")
    start = source.rindex("\n", 0, start) + 1
    end = source.index("\nstatic int _DrawSkinFlex_DRUMBTN", start)
    with tempfile.TemporaryDirectory() as work:
        c_file = Path(work, "check.c")
        c_file.write_text(PREAMBLE + source[rects_start:rects_end] + source[start:end] + CHECKS,
                          encoding="utf-8")
        exe = Path(work, "check")
        subprocess.run(shlex.split(os.environ.get("CC", "cc")) + [
            "-std=c99", "-O2", "-Wall", "-Wextra", "-Werror", "-fsanitize=undefined",
            "-fno-sanitize-recover=all", str(c_file), "-o", str(exe),
        ], check=True)
        subprocess.run([exe], check=True)
    print("Drum touch dispatch passed (tempo, volume, sync, drag bounds, window guards)")


if __name__ == "__main__":
    main()
