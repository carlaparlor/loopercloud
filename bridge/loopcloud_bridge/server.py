"""Local bridge server: stdlib-only, binds 127.0.0.1 only.

The VST3 plugin talks to this server for search results and downloads;
the web UI at http://127.0.0.1:8765/ is the full browser experience.
Downloads are one-at-a-time and polite (see looperman.client).
"""

import json
import os
import threading
from http.server import BaseHTTPRequestHandler, ThreadingHTTPServer
from pathlib import Path
from urllib.parse import parse_qs, unquote, urlparse

from .looperman import filters
from .looperman.client import LoopermanClient, LoopermanError, RateLimited, NotLoggedIn
from .looperman.library import Library, default_library_dir

WEB_DIR = Path(__file__).resolve().parent / "web"


def _jsonable(item):
    return {k: v for k, v in item.items() if not isinstance(v, (list, dict)) or k == "tags"}


class BridgeState:
    def __init__(self, library_dir=None, client=None):
        self.client = client or LoopermanClient()
        self.library = Library(library_dir or default_library_dir())
        self.download_lock = threading.Lock()


def _search_params(query):
    q = {k: v[0] for k, v in parse_qs(query).items() if v}
    return q


def _do_search(state, query):
    q = _search_params(query)
    kind = "acapellas" if q.get("kind") in ("acapellas", "acapella") else "loops"
    kwargs = {}
    for key in ("genre", "category", "key", "tsig", "when", "order", "direction",
                "keyword", "ftempo", "ttempo"):
        if q.get(key):
            kwargs[key] = q[key]
    if q.get("bpm"):
        try:
            kwargs["bpm"] = int(q["bpm"])
        except ValueError:
            pass
    if q.get("q"):
        kwargs.setdefault("keyword", q["q"])
    items, pagination = state.client.search(
        kind, page=int(q.get("page", "1") or 1),
        per_page=int(q.get("per_page", "25") or 25), **kwargs)
    # Mark what is already on disk.
    for item in items:
        cached = state.library.find_by_id(item["id"], kind)
        item["cached"] = bool(cached)
        item["cached_file"] = cached.get("file") if cached else None
    return {"kind": kind, "items": items, "pagination": pagination}


def _do_download(state, payload):
    kind = "acapellas" if payload.get("kind") in ("acapellas", "acapella") else "loops"
    item_id = str(payload.get("id") or "")
    if not item_id:
        raise LoopermanError("Download needs an item id.")
    cached = state.library.find_by_id(item_id, kind)
    if cached and (state.library.root / cached["file"]).is_file():
        return {"ok": True, "cached": True, "item": cached}
    detail = state.client.detail(kind, item_id) or {
        "id": item_id, "kind": kind, "title": f"{kind} {item_id}"}
    with state.download_lock:  # one download at a time: respect the quota
        destination = state.library.path_for(detail)
        result = state.client.download(kind, item_id, destination)
        record = state.library.add(
            detail, destination.name,
            playable=destination.suffix.lower() == ".wav")
    return {"ok": True, "cached": False, "item": record, "download": result}


def make_handler(state):
    class Handler(BaseHTTPRequestHandler):
        protocol_version = "HTTP/1.1"
        server_version = "LoopCloudBridge/1.0"

        # -- helpers -------------------------------------------------------
        def _send_json(self, payload, status=200):
            body = json.dumps(payload).encode("utf-8")
            self.send_response(status)
            self.send_header("Content-Type", "application/json")
            self.send_header("Content-Length", str(len(body)))
            self.end_headers()
            self.wfile.write(body)

        def _send_bytes(self, body, content_type, status=200, extra=None):
            self.send_response(status)
            self.send_header("Content-Type", content_type)
            self.send_header("Content-Length", str(len(body)))
            for key, value in (extra or {}).items():
                self.send_header(key, value)
            self.end_headers()
            self.wfile.write(body)

        def log_message(self, fmt, *args):  # keep the console readable
            print(f"[loopcloud] {self.address_string()} {fmt % args}", flush=True)

        # -- routes ----------------------------------------------------------
        def do_GET(self):
            parsed = urlparse(self.path)
            path = parsed.path.rstrip("/") or "/"
            try:
                if path == "/":
                    index = WEB_DIR / "index.html"
                    self._send_bytes(index.read_bytes(), "text/html; charset=utf-8")
                elif path == "/api/health":
                    self._send_json({
                        "ok": True,
                        "logged_in": state.client.is_logged_in(),
                        "username": state.client.username,
                        "library_dir": str(state.library.root),
                        "library_count": len(state.library.items),
                        "min_interval_seconds": state.client.min_interval,
                    })
                elif path == "/api/search":
                    self._send_json(_do_search(state, parsed.query))
                elif path == "/api/filters":
                    self._send_json({"genres": filters.GENRES, "categories": filters.CATEGORIES,
                                     "keys": filters.KEYS, "time_signatures": filters.TIME_SIGNATURES,
                                     "when": filters.WHEN, "orders": filters.ORDERS})
                elif path == "/api/library":
                    state.library.prune_missing()
                    self._send_json({"library_dir": str(state.library.root),
                                     "items": state.library.items})
                elif path.startswith("/api/item/"):
                    _, _, kind, item_id = path.split("/", 4)
                    self._send_json(state.client.detail(kind, unquote(item_id)))
                elif path.startswith("/api/preview/"):
                    _, _, kind, item_id = path.split("/", 4)
                    detail = state.client.detail(kind, unquote(item_id))
                    if not detail or not detail.get("preview_url"):
                        self._send_json({"error": "no preview"}, status=404)
                        return
                    response = state.client._request(detail["preview_url"])
                    body = response.read()
                    self._send_bytes(body, "audio/mpeg",
                                     extra={"Cache-Control": "private, max-age=300"})
                elif path.startswith("/static/"):
                    target = (WEB_DIR / path[len("/static/"):]).resolve()
                    if WEB_DIR.resolve() in target.parents and target.is_file():
                        mime = "application/javascript" if target.suffix == ".js" else "text/css"
                        self._send_bytes(target.read_bytes(), mime)
                    else:
                        self._send_json({"error": "not found"}, status=404)
                else:
                    self._send_json({"error": "not found"}, status=404)
            except RateLimited as exc:
                self._send_json({"error": str(exc), "rate_limited": True}, status=429)
            except NotLoggedIn as exc:
                self._send_json({"error": str(exc), "logged_in": False}, status=401)
            except filters.UnknownFilter as exc:
                self._send_json({"error": str(exc)}, status=422)
            except LoopermanError as exc:
                self._send_json({"error": str(exc)}, status=502)
            except Exception as exc:  # never drop the connection silently
                self._send_json({"error": f"{type(exc).__name__}: {exc}"}, status=500)

        def do_POST(self):
            parsed = urlparse(self.path)
            length = int(self.headers.get("Content-Length") or 0)
            try:
                payload = json.loads(self.rfile.read(length) or b"{}")
            except ValueError:
                self._send_json({"error": "invalid JSON body"}, status=400)
                return
            try:
                if parsed.path == "/api/download":
                    self._send_json(_do_download(state, payload))
                elif parsed.path == "/api/auth/ensure":
                    self._send_json({"logged_in": state.client.ensure_session(),
                                     "username": state.client.username})
                elif parsed.path == "/api/library/refresh":
                    state.library.prune_missing()
                    self._send_json({"items": state.library.items})
                else:
                    self._send_json({"error": "not found"}, status=404)
            except RateLimited as exc:
                self._send_json({"error": str(exc), "rate_limited": True}, status=429)
            except NotLoggedIn as exc:
                self._send_json({"error": str(exc), "logged_in": False}, status=401)
            except LoopermanError as exc:
                self._send_json({"error": str(exc)}, status=502)
            except Exception as exc:
                self._send_json({"error": f"{type(exc).__name__}: {exc}"}, status=500)

    return Handler


def serve(host="127.0.0.1", port=None, state=None, open_browser=False):
    port = int(port or os.environ.get("LOOPCLOUD_PORT", "8765"))
    server = ThreadingHTTPServer((host, port), make_handler(state or BridgeState()))
    print(f"LoopCloud bridge listening on http://{host}:{port}/", flush=True)
    print(f"Library: {(state or BridgeState()).library.root}", flush=True)
    if open_browser:
        import webbrowser
        webbrowser.open(f"http://{host}:{port}/")
    try:
        server.serve_forever()
    except KeyboardInterrupt:
        print("\nStopping LoopCloud bridge.", flush=True)
    finally:
        server.server_close()
