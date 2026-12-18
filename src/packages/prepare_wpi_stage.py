#!/usr/bin/env python3
"""Prepare the staged install tree for a WarpIN package.

- plugin DLLs from lib/ are moved directly into plugins/
- *.lib import libraries are removed (they are build-time only)
- the now-empty lib/ directory is removed
- vacuum.dll stays at the root, next to vacuum.exe
"""

import os
import shutil
import sys


def main():
    if len(sys.argv) != 2:
        print("usage: prepare_wpi_stage.py STAGING_DIR", file=sys.stderr)
        return 2
    root = sys.argv[1]
    lib_dir = os.path.join(root, "lib")
    plugins_dir = os.path.join(root, "plugins")
    moved = 0
    removed = 0

    if os.path.isdir(lib_dir):
        os.makedirs(plugins_dir, exist_ok=True)
        for name in sorted(os.listdir(lib_dir)):
            source = os.path.join(lib_dir, name)
            if not os.path.isfile(source):
                continue
            if name.lower().endswith(".dll") and name.lower() != "vacuum.dll":
                shutil.move(source, os.path.join(plugins_dir, name))
                moved += 1
            else:
                os.remove(source)
                removed += 1
        if not os.listdir(lib_dir):
            os.rmdir(lib_dir)

    for base, _dirs, files in os.walk(root):
        for name in files:
            if name.lower().endswith(".lib") or name.lower() in ("tray-debug.log", "tray-debug.txt"):
                os.remove(os.path.join(base, name))
                removed += 1

    print("wpi stage: moved {} plugin DLLs to plugins/, removed {} .lib files".format(moved, removed))
    return 0


if __name__ == "__main__":
    sys.exit(main())
