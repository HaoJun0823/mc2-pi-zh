#!/usr/bin/env python3
"""Launch a game build and report the titles of the windows it opens.

Used to check that native message boxes (the hardware sniffer prompt, the
"missing file" prompts) show readable text instead of mojibake, without
having to screenshot the screen.

Usage: probe_msgbox.py <game dir> <exe name> [seconds]

Prints one line per visible top-level window that belongs to the process.
"""
import ctypes
import os
import subprocess
import sys
import time
from ctypes import wintypes

user32 = ctypes.WinDLL("user32", use_last_error=True)

WNDENUMPROC = ctypes.WINFUNCTYPE(wintypes.BOOL, wintypes.HWND, wintypes.LPARAM)
user32.EnumWindows.argtypes = [WNDENUMPROC, wintypes.LPARAM]
user32.EnumChildWindows.argtypes = [wintypes.HWND, WNDENUMPROC, wintypes.LPARAM]
user32.GetWindowTextW.argtypes = [wintypes.HWND, wintypes.LPWSTR, ctypes.c_int]
user32.GetClassNameW.argtypes = [wintypes.HWND, wintypes.LPWSTR, ctypes.c_int]
user32.GetWindowThreadProcessId.argtypes = [wintypes.HWND,
                                            ctypes.POINTER(wintypes.DWORD)]
user32.IsWindowVisible.argtypes = [wintypes.HWND]


def window_text(hwnd):
    buf = ctypes.create_unicode_buffer(1024)
    user32.GetWindowTextW(hwnd, buf, 1024)
    return buf.value


def class_name(hwnd):
    buf = ctypes.create_unicode_buffer(128)
    user32.GetClassNameW(hwnd, buf, 128)
    return buf.value


def titles_of(pid):
    found = []

    def cb(hwnd, _):
        proc = wintypes.DWORD()
        user32.GetWindowThreadProcessId(hwnd, ctypes.byref(proc))
        if proc.value == pid and user32.IsWindowVisible(hwnd):
            text = window_text(hwnd)
            if text.strip():
                found.append((hwnd, text))
        return True

    user32.EnumWindows(WNDENUMPROC(cb), 0)
    return found


def children_of(hwnd):
    """Text of the controls inside a dialog (the message box body lives in a
    St*atic child, so this is how we read what the player will read)."""
    kids = []

    def cb(child, _):
        text = window_text(child)
        if text.strip():
            kids.append((class_name(child), text))
        return True

    user32.EnumChildWindows(hwnd, WNDENUMPROC(cb), 0)
    return kids


def main():
    if len(sys.argv) < 3:
        print(__doc__)
        return 1
    workdir = sys.argv[1]
    exe = sys.argv[2]
    wait = float(sys.argv[3]) if len(sys.argv) > 3 else 7.0

    env = os.environ.copy()
    if not os.environ.get("PROBE_KEEP_DLL"):
        env.setdefault("MC2_ZH", "cn")
        env.setdefault("MC2_ZH_FILE", "zh_cn.txt")

    proc = subprocess.Popen([os.path.join(workdir, exe)], cwd=workdir, env=env)
    time.sleep(wait)
    try:
        for hwnd, t in titles_of(proc.pid):
            print("WINDOW:", t)
            for cls, kid in children_of(hwnd):
                print("  [%s] %s" % (cls, kid))
    finally:
        proc.terminate()
        try:
            proc.wait(timeout=5)
        except subprocess.TimeoutExpired:
            proc.kill()
    return 0


if __name__ == "__main__":
    sys.exit(main())
