"""Run a smooth, horizontal pass in ForgeSim's selection orbit on Windows."""

import argparse
import ctypes
from ctypes import wintypes
import math
import sys
import time


class MouseInput(ctypes.Structure):
    _fields_ = [
        ("dx", wintypes.LONG),
        ("dy", wintypes.LONG),
        ("mouseData", wintypes.DWORD),
        ("dwFlags", wintypes.DWORD),
        ("time", wintypes.DWORD),
        ("dwExtraInfo", ctypes.c_size_t),
    ]


class Input(ctypes.Structure):
    # MOUSEINPUT is the largest member of the Windows INPUT union.
    _fields_ = [("type", wintypes.DWORD), ("mouse", MouseInput)]


def eased_position(total, progress):
    progress = min(1.0, max(0.0, progress))
    # Keep some motion at both ends so integer mouse steps don't stall.
    # A short acceleration ramp leads into a steady-speed middle.
    ramp = 0.06
    speed_change = 0.65
    distance = 1.0 - speed_change * ramp

    if progress < ramp:
        fraction = progress / ramp
        traveled = progress * (1.0 - speed_change) + speed_change * ramp * (
            fraction**3 - 0.5 * fraction**4
        )
    elif progress > 1.0 - ramp:
        fraction = (1.0 - progress) / ramp
        remaining = (1.0 - progress) * (1.0 - speed_change) + speed_change * ramp * (
            fraction**3 - 0.5 * fraction**4
        )
        traveled = distance - remaining
    else:
        traveled = progress - 0.5 * speed_change * ramp

    return round(total * traveled / distance)


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--seconds", type=float, default=10.0, help="total orbit duration in seconds")
    parser.add_argument("--speed", type=float, default=1.0,
                        help="multiply mouse travel while keeping orbit duration fixed")
    parser.add_argument("--pixels", type=int, default=360, help="horizontal mouse travel at 1x speed")
    parser.add_argument("--direction", choices=("left", "right"),
                        help="camera travel direction, overriding the sign of --pixels")
    parser.add_argument("--delay", type=float, default=6.0, help="seconds to switch to ForgeSim")
    args = parser.parse_args()
    if not math.isfinite(args.seconds) or args.seconds <= 0:
        parser.error("--seconds must be positive and finite")
    if not math.isfinite(args.speed) or args.speed <= 0:
        parser.error("--speed must be positive and finite")
    if not math.isfinite(args.delay) or args.delay < 0:
        parser.error("--delay must be nonnegative and finite")
    if not -10000 <= args.pixels <= 10000 or args.pixels == 0:
        parser.error("--pixels must be between -10000 and 10000 and nonzero")
    scaled_travel = args.pixels * args.speed
    if not math.isfinite(scaled_travel) or abs(scaled_travel) > 10000:
        parser.error("--pixels times --speed must be within 10000 pixels of travel")
    travel = round(scaled_travel)
    if travel == 0:
        parser.error("--pixels times --speed must yield at least one rounded pixel of travel")
    if sys.platform != "win32":
        parser.error("this script requires Windows")

    # ForgeSim's orbit drag moves the camera opposite the mouse delta.
    if args.direction == "left":
        travel = abs(travel)
    elif args.direction == "right":
        travel = -abs(travel)

    user32 = ctypes.WinDLL("user32", use_last_error=True)
    user32.SendInput.argtypes = (wintypes.UINT, ctypes.POINTER(Input), ctypes.c_int)
    user32.SendInput.restype = wintypes.UINT
    user32.GetForegroundWindow.restype = wintypes.HWND
    user32.GetWindowTextW.argtypes = (wintypes.HWND, wintypes.LPWSTR, ctypes.c_int)
    user32.GetWindowTextW.restype = ctypes.c_int
    user32.GetAsyncKeyState.argtypes = (ctypes.c_int,)
    user32.GetAsyncKeyState.restype = ctypes.c_short

    def send_mouse(flags, dx=0):
        event = Input(0, MouseInput(dx, 0, 0, flags, 0, 0))
        if user32.SendInput(1, ctypes.byref(event), ctypes.sizeof(event)) != 1:
            raise RuntimeError("Windows rejected mouse input. Run ForgeSim and the terminal at the same privilege level.")

    print(f"Starting a {args.seconds:g}s orbit in {args.delay:g}s. Focus ForgeSim and hover over Scene.", flush=True)
    time.sleep(args.delay)
    window = user32.GetForegroundWindow()
    title = ctypes.create_unicode_buffer(256)
    user32.GetWindowTextW(window, title, len(title))
    if not title.value.startswith("ForgeSim Sandbox"):
        raise RuntimeError("ForgeSim Sandbox must be the foreground window when the countdown ends.")

    send_mouse(0x0008)  # Right button down.
    try:
        time.sleep(0.12)  # Let ForgeSim enter its orbit drag before moving.
        start = time.perf_counter()
        sent = 0
        while True:
            if user32.GetForegroundWindow() != window or user32.GetAsyncKeyState(0x1B) & 0x8000:
                print("Orbit canceled.", flush=True)
                return 1
            progress = (time.perf_counter() - start) / args.seconds
            target = eased_position(travel, progress)
            if target != sent:
                send_mouse(0x0001, target - sent)  # Relative mouse movement.
                sent = target
            if progress >= 1.0:
                break
            time.sleep(1 / 120)
    finally:
        send_mouse(0x0010)  # Right button up, including on cancellation.
    print("Orbit complete.", flush=True)
    return 0


if __name__ == "__main__":
    try:
        sys.exit(main())
    except RuntimeError as error:
        sys.exit(str(error))
