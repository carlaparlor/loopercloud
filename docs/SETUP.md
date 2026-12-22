# Setup

## 1. Get the bridge running

### Windows (recommended — the .exe from Releases)

1. Download `LoopCloudBridge-<version>-windows-x64.exe` from the
   [Releases page](https://github.com/carlaparlor/loopercloud/releases).
2. Double-click it. The bridge starts on `http://127.0.0.1:8765/` and opens
   the browser UI. Keep the window open while you browse/download.
3. Extract `LooperCloud-<version>-windows.zip` into
   `C:\Program Files\Common Files\VST3\`.

### From source (any OS)

```bash
cd bridge
python -m pip install -e .
loopcloud serve --open        # or: python -m loopcloud_bridge serve --open
```

Python 3.10+ only — the bridge is stdlib-only, no dependencies to install.

## 2. Connect your Looperman account

Downloads are login-gated. Give the bridge **your own** session — one of:

### Option A: browser cookies (fastest)

1. Log in to [looperman.com](https://www.looperman.com) in your browser.
2. Open DevTools → **Application → Cookies → https://www.looperman.com**.
3. Copy the values of `loop_session` and `loop_csrfc` and set them:

```bash
# macOS/Linux
export LOOP_SESSION='…paste…'
export LOOP_CSRF='…paste…'

# Windows PowerShell
$env:LOOP_SESSION = '…paste…'
$env:LOOP_CSRF    = '…paste…'
```

Cookies expire — re-export when `loopcloud whoami` reports logged out.

### Option B: email + password

```bash
export LOOPERMAN_EMAIL='you@example.com'
export LOOPERMAN_PASSWORD='…'
```

The bridge logs itself in (reads the `csrftoken`/`page_token` from the
login page and posts, like a browser).

> Never commit cookies or passwords. `.env` is git-ignored; the cookie file
> (`~/.config/loopcloud/cookies.json`, `%APPDATA%\loopcloud\cookies.json`)
> is written with mode `0600`.

## 3. Use it in the DAW

1. Start the bridge (`LoopCloudBridge.exe`, or `loopcloud serve`).
2. In your DAW, add the **LooperCloud** instrument to a track.
3. In the plugin window: press **Refresh Library**, pick a loop in the
   list, double-click it — it plays.
4. **Search** (top field) queries Looperman live through the bridge.
   Double-clicking an online result downloads it (one at a time, quota-safe)
   and then loads it.
5. Playback: **MIDI note-on** starts the loop, **note-off** stops it, or use
   the **Play / Stop** button for free-running playback. Volume / Pan / Rate
   steppers are also automatable parameters.

The plugin reads WAV files from the library folder:

| OS | Library folder |
|----|----------------|
| Windows | `%APPDATA%\LoopCloud\library` |
| macOS | `~/Library/Application Support/LoopCloud/library` |
| Linux | `~/.local/share/LoopCloud/library` |

Override with the `LOOPER_CLOUD_LIBRARY` environment variable (plugin) /
`LOOPCLOUD_LIBRARY` (bridge). Loops download as WAV and play in the plugin;
acapellas download as MP3 for dragging into the DAW directly.

## Rate limits (by design)

Looperman throttles abusive downloaders and blocks IPs. The bridge:

- waits `LOOPCLOUD_MIN_INTERVAL` seconds (default **1.5**) between requests,
- downloads **one item at a time**,
- surfaces HTTP 429 as a clear "wait" error instead of retrying.

Please take what you need, one loop at a time.
