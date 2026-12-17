"""Exercise the Global touch dispatcher with a host compiler and emWin stubs."""

import os
from pathlib import Path
import shlex
import subprocess
import tempfile


ROOT = Path(__file__).resolve().parents[2]
SOURCE = ROOT / "MainMCU" / "GUI" / "Screens" / "global_settings.c"

PREAMBLE = r"""
#include <assert.h>
#include <stdint.h>

typedef struct { int x, y, Pressed; } GUI_PID_STATE;
typedef struct { int MsgId; union { int v; void *p; } Data; } WM_MESSAGE;
static const uint16_t GlobalRectXY[11][4] = {
    [7] = {103, 368, 295, 476}, [8] = {304, 368, 496, 476}, [9] = {505, 368, 697, 476}
};
enum { MY_MESSAGE_1 = 0x400, MSG_TAP = 0, MSG_LONGTAP, MSG_ADD, MSG_SUB,
       Filter_data = 5, SHORTTAPTIME = 300, LONGTAPTIME = 600 };
static const int hWinGlobalWork = 2;
static int active = 2, count, last_id, last_value;
static uint8_t is_para_slide;
static uint32_t now, Globalfirst_pressed_time, Globalfirst_unpressed_time;
static uint32_t GetSysTime(void) { return now; }
static int WM_GetActiveWindow(void) { return active; }
static void WM_SendMessage(int window, WM_MESSAGE *msg) {
    assert(window == hWinGlobalWork && msg);
    ++count;
    last_id = msg->MsgId;
    last_value = msg->Data.v;
}
"""

CHECKS = r"""
static void gesture(int x, int pressed, uint32_t delay) {
    const GUI_PID_STATE state = {x, 400, pressed};
    now += delay;
    GlobalTouchUserFunc(&state);
}

int main(void) {
    /* The three rectangles on Display page 1 are mode, language and color. */
    for (int knob = 0; knob < 3; ++knob) {
        const int center = (GlobalRectXY[knob + 7][0] + GlobalRectXY[knob + 7][2]) / 2;
        gesture(center, 1, 150);
        gesture(center, 0, 20);
        assert(count == knob + 1 && last_id == MY_MESSAGE_1 + knob * 4 + MSG_TAP && last_value == 50);
    }
    gesture(600, 1, 150);
    gesture(620, 1, 10);
    assert(last_id == MY_MESSAGE_1 + 8 + MSG_ADD && last_value > 50);
    gesture(900, 1, 10);
    assert(last_value == 100);
    gesture(0, 1, 10);
    assert(last_id == MY_MESSAGE_1 + 8 + MSG_SUB && last_value == 0 && is_para_slide);
    gesture(0, 0, 10);
    assert(!is_para_slide);
    active = 3;
    const int before = count;
    gesture(400, 1, 150);
    gesture(400, 0, 20);
    assert(count == before);
}
"""


def main():
    source = SOURCE.read_text(encoding="utf-8")
    start = source.index("GlobalTouchUserFunc(const GUI_PID_STATE * pState)")
    start = source.rindex("\n", 0, start) + 1
    end = source.index("\nstatic uint16_t Gain_pre;", start)
    with tempfile.TemporaryDirectory() as work:
        c_file = Path(work, "check.c")
        c_file.write_text(PREAMBLE + source[start:end] + CHECKS, encoding="utf-8")
        exe = Path(work, "check")
        subprocess.run(shlex.split(os.environ.get("CC", "cc")) + [
            "-std=c99", "-O2", "-Wall", "-Wextra", "-Werror", "-fsanitize=undefined",
            "-fno-sanitize-recover=all", str(c_file), "-o", str(exe),
        ], check=True)
        subprocess.run([exe], check=True)
    print("Global touch dispatch passed (display mode, language, color, drag bounds, inactive window)")


if __name__ == "__main__":
    main()
