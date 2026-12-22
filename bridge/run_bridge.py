"""PyInstaller entry point for the LoopCloudBridge.exe.

Double-clicking the .exe starts the local bridge and opens the web UI.
Pass CLI arguments (``serve``, ``search``, ``download``, ...) to use the
command-line interface instead.
"""

import sys

from loopcloud_bridge.cli import main

if __name__ == "__main__":
    raise SystemExit(main(sys.argv[1:] or ["serve", "--open"]))
