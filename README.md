# LooperCloud

**Free Looperman loops, straight from your DAW.** A VST3 instrument that
plays WAV loops downloaded by a small local bridge — search, preview,
download and play, without leaving the session.

```
┌─────────────┐   http://127.0.0.1:8765   ┌──────────────────┐
│  DAW        │ ◄────────────────────────► │  LoopCloud       │
│  LooperCloud│        search / download   │  bridge (.exe)   │
│  VST3       │ ◄── library/*.wav ──────── │  + web UI        │
└─────────────┘                            └────────┬─────────┘
                                                   │ your session
                                                   ▼
                                         looperman.com (free loops)
```

## What you get

- **LooperCloud VST3** — plays downloaded loops with MIDI note-on/off
  triggering, free-run play, loop toggle, volume / pan / rate (0.5×–2×),
  sample-accurate resampling, and an editor that browses your library and
  searches Looperman through the bridge.
- **LoopCloud Bridge** — stdlib-only Python service (ships as a single
  `LoopCloudBridge.exe` on Windows) with a web UI at
  `http://127.0.0.1:8765/`, a CLI, and a small JSON API. It parses
  Looperman listings/detail pages, resolves the login-gated
  `/getfiles/` download link, and stores WAVs in a shared library folder.
- **Release pipeline** — tag `vX.Y.Z` after merging a PR and GitHub Actions
  builds + validates the VST3 on Windows/Linux/macOS, builds the `.exe`,
  and publishes everything to [Releases](https://github.com/carlaparlor/loopercloud/releases).

## Quick start

1. Download the latest release: `LoopCloudBridge-*-windows-x64.exe` +
   `LooperCloud-*-windows.zip`.
2. Double-click the `.exe` (opens the browser UI). Give the bridge your
   Looperman session — `LOOP_SESSION` / `LOOP_CSRF` cookies from your
   browser, or `LOOPERMAN_EMAIL` / `LOOPERMAN_PASSWORD`. See
   [docs/SETUP.md](docs/SETUP.md).
3. Extract the VST3 zip into `C:\Program Files\Common Files\VST3\`.
4. In the DAW: add **LooperCloud**, press **Refresh Library**, double-click
   a loop. Search at the top to fetch new ones.

## Build from source

```bash
# bridge
cd bridge && python -m pip install -e .
loopcloud serve --open

# plugin (CMake + Ninja; FetchContent pulls the VST3 SDK automatically)
./scripts/build_plugin.sh
```

On Linux the VSTGUI editor needs X11/cairo/pango dev libraries; use
`LOOPCLOUD_HEADLESS=1 ./scripts/build_plugin.sh` for an audio-only build.

## Tests

```bash
python -m unittest discover -s bridge/tests -v        # parser, filters, library, client
g++ -std=c++17 -I plugin/source plugin/tests/test_wavreader.cpp plugin/source/wavreader.cpp -o /tmp/test_wavreader
plugin/build/bin/Release/validator plugin/build/VST3/Release/loopercloud.vst3   # 47/47
```

## How releases work

PRs run [CI](.github/workflows/ci.yml) (tests + builds + validator) and
publish nothing. When a PR is merged, tag the merge commit:

```bash
git tag v1.0.0 && git push origin v1.0.0
```

[.github/workflows/release.yml](.github/workflows/release.yml) then builds
the Windows `.exe` + VST3, the Linux and macOS VST3s, generates checksums,
and creates the GitHub Release with all artifacts attached.

## Notes & etiquette

- Unofficial, personal-use tool — not affiliated with Looperman.
- Downloads use **your own** account and Looperman's daily quota. The
  bridge downloads one item at a time and backs off on HTTP 429.
- Loops are royalty-free under Looperman's terms; acapellas download as MP3
  (the plugin plays WAV loops — acapellas are for dragging into the DAW).
- Cookies/passwords are never committed: `.env` and cookie files are
  git-ignored. If you paste session cookies anywhere, rotate them.

## License

MIT — see [LICENSE](LICENSE).
