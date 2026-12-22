# PyInstaller spec for LoopCloudBridge.exe (Windows release artifact).
# Build:  pyinstaller --noconfirm --clean LoopCloudBridge.spec
# The bridge is stdlib-only; the only bundled data file is the web UI.
block_cipher = None

a = Analysis(
    ["run_bridge.py"],
    pathex=[],
    binaries=[],
    datas=[("loopcloud_bridge/web", "loopcloud_bridge/web")],
    hiddenimports=[],
    hookspath=[],
    hooksconfig={},
    runtime_hooks=[],
    excludes=[],
    cipher=block_cipher,
    noarchive=False,
)
pyz = PYZ(a.pure, a.zipped_data, cipher=block_cipher)

exe = EXE(
    pyz,
    a.scripts,
    a.binaries,
    a.zipfiles,
    a.datas,
    [],
    name="LoopCloudBridge",
    debug=False,
    bootloader_ignore_signals=False,
    strip=False,
    upx=True,
    console=False,  # double-click UX: starts the server and opens the browser
)
