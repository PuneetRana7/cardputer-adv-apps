# PlatformIO pre-script: src/track.h is not committed (see README, "Sound"). Without it, generate the click track.
Import("env")  # noqa: F821
import os, subprocess, sys

root = env["PROJECT_DIR"]  # noqa: F821
if not os.path.exists(os.path.join(root, "src", "track.h")):
    subprocess.check_call([sys.executable, os.path.join(root, "tools", "gen", "make_click.py")])
