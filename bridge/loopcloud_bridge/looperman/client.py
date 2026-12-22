"""Authenticated Looperman client (stdlib only).

Session handling, in order of preference:

1. ``loop_session`` / ``loop_csrfc`` cookie values from the environment
   (``LOOP_SESSION`` / ``LOOP_CSRF``) or a JSON cookie file
   (``LOOPCLOUD_COOKIES`` / ``~/.config/loopcloud/cookies.json``).
   These come from the user's own logged-in browser — never hard-code them.
2. Email/password login (``LOOPERMAN_EMAIL`` / ``LOOPERMAN_PASSWORD``):
   GET ``/account/login``, read ``csrftoken`` + ``page_token``, POST.

Downloads are polite by design: a minimum interval between requests,
followed redirects (``/getfiles/`` answers 307 to a signed media URL),
429 handling (Looperman's daily quota / throttle), and audio content
validation so an HTML error page is never saved as a ``.wav``.
"""

import http.cookiejar
import json
import os
import re
import time
import urllib.error
import urllib.parse
import urllib.request
from pathlib import Path

from . import filters, parse

BASE = "https://www.looperman.com"
USER_AGENT = (
    "Mozilla/5.0 (Windows NT 10.0; Win64; x64) AppleWebKit/537.36 "
    "(KHTML, like Gecko) Chrome/120.0.0.0 Safari/537.36"
)


class LoopermanError(Exception):
    """Upstream problem worth surfacing to the caller."""


class RateLimited(LoopermanError):
    """Looperman refused the transfer (daily quota or throttle)."""


class NotAudio(LoopermanError):
    """Looperman answered HTML/text where an audio file was expected."""


class NotLoggedIn(LoopermanError):
    """No usable session; the download link is login-gated."""


def _default_cookies_path():
    override = os.environ.get("LOOPCLOUD_COOKIES")
    if override:
        return Path(override)
    if os.name == "nt":
        base = Path(os.environ.get("APPDATA", Path.home()))
    else:
        base = Path(os.environ.get("XDG_CONFIG_HOME", Path.home() / ".config"))
    return base / "loopcloud" / "cookies.json"


def load_cookie_values():
    """Return ``{cookie_name: value}`` from env, then from the cookie file."""
    values = {}
    if os.environ.get("LOOP_SESSION"):
        values["loop_session"] = os.environ["LOOP_SESSION"].strip()
    if os.environ.get("LOOP_CSRF") or os.environ.get("LOOP_CSRF_C"):
        values["loop_csrfc"] = (os.environ.get("LOOP_CSRF") or os.environ["LOOP_CSRF_C"]).strip()
    if values:
        return values
    try:
        data = json.loads(_default_cookies_path().read_text(encoding="utf-8"))
    except Exception:
        return {}
    for key in ("loop_session", "loop_csrfc"):
        if data.get(key):
            values[key] = str(data[key]).strip()
    return values


def save_cookie_values(values):
    path = _default_cookies_path()
    path.parent.mkdir(parents=True, exist_ok=True)
    path.write_text(json.dumps(values, indent=1), encoding="utf-8")
    try:
        os.chmod(path, 0o600)
    except OSError:
        pass
    return path


class LoopermanClient:
    """HTTP client for looperman.com. One instance = one account/session."""

    def __init__(self, min_interval=None, timeout=30, opener=None):
        self.min_interval = float(
            min_interval if min_interval is not None
            else os.environ.get("LOOPCLOUD_MIN_INTERVAL", "1.5")
        )
        self.timeout = timeout
        self._last_request = 0.0
        self._opener = opener  # injected in tests
        self.cookie_jar = http.cookiejar.CookieJar()
        self._logged_in = None
        self.username = None
        self._apply_cookie_values(load_cookie_values())

    # -- session ---------------------------------------------------------
    def _apply_cookie_values(self, values):
        if not values:
            return
        for name, value in values.items():
            self.cookie_jar.set_cookie(
                http.cookiejar.Cookie(
                    version=0, name=name, value=value, port=None,
                    port_specified=False, domain=".looperman.com",
                    domain_specified=True, domain_initial_dot=True,
                    path="/", path_specified=True, secure=True,
                    expires=None, discard=False, comment=None,
                    comment_url=None, rest={}, rfc2109=False,
                )
            )
        self._logged_in = None

    def _build_opener(self):
        handler = urllib.request.HTTPCookieProcessor(self.cookie_jar)
        return urllib.request.build_opener(handler)

    def _throttle(self):
        wait = self.min_interval - (time.monotonic() - self._last_request)
        if wait > 0:
            time.sleep(wait)
        self._last_request = time.monotonic()

    def _request(self, url, data=None, headers=None, method=None, stream=False):
        self._throttle()
        opener = self._opener or self._build_opener()
        req_headers = {
            "User-Agent": USER_AGENT,
            "Accept": "text/html,application/xhtml+xml,application/xml;q=0.9,*/*;q=0.8",
            "Accept-Language": "en-US,en;q=0.9",
        }
        if headers:
            req_headers.update(headers)
        body = None
        if data is not None:
            body = urllib.parse.urlencode(data).encode("utf-8")
            req_headers.setdefault("Content-Type", "application/x-www-form-urlencoded")
        request = urllib.request.Request(url, data=body, headers=req_headers, method=method)
        try:
            response = opener.open(request, timeout=self.timeout)
        except urllib.error.HTTPError as exc:
            if exc.code == 429:
                snippet = ""
                try:
                    snippet = exc.read(200).decode("latin-1", "replace").strip()
                except Exception:
                    pass
                raise RateLimited(
                    "Looperman refused (daily download quota or throttle). "
                    + snippet[:160]
                ) from exc
            raise LoopermanError(f"Looperman answered HTTP {exc.code} for {url}") from exc
        except urllib.error.URLError as exc:
            raise LoopermanError(f"Could not reach Looperman: {exc.reason}") from exc
        return response

    def get_html(self, url, use_auth=False):
        """GET a page as text. ``use_auth`` is a no-op switch kept for callers
        that distinguish public preview reads from authenticated reads; the
        cookie jar applies to every request."""
        response = self._request(url)
        return response.read().decode("utf-8", "replace")

    def is_logged_in(self):
        """Verify via /account/: anonymous visitors are redirected to
        /account/login. A logout link ships in the markup even when logged
        out, so it is never used as a signal."""
        if self._logged_in is not None and self._last_request:
            return self._logged_in
        try:
            response = self._request(f"{BASE}/account/")
            final_url = response.geturl()
            html_text = response.read().decode("utf-8", "replace")
        except LoopermanError:
            return False
        logged = "/account/login" not in urllib.parse.urlparse(final_url).path
        if logged:
            heading = re.search(r"<h1[^>]*>(.*?)</h1>", html_text, re.I | re.S)
            if heading:
                self.username = re.sub(r"<[^>]+>", "", heading.group(1)).strip() or None
        self._logged_in = logged
        return logged

    def login(self, email=None, password=None):
        """Log in with email/password; sets cookies and verifies."""
        email = email or os.environ.get("LOOPERMAN_EMAIL")
        password = password or os.environ.get("LOOPERMAN_PASSWORD")
        if not email or not password:
            raise NotLoggedIn("No email/password supplied for login.")
        login_url = f"{BASE}/account/login"
        html_text = self.get_html(login_url)
        def _field(name):
            m = re.search(
                rf"<input[^>]+name\s*=\s*[\"']{name}[\"'][^>]+value\s*=\s*[\"']([^\"']*)[\"']",
                html_text, re.I)
            return m.group(1) if m else ""
        csrftoken = _field("csrftoken") or (
            re.search(r"var\s+csrfToken\s*=\s*['\"]([^'\"]+)['\"]", html_text) or [None, ""])[1]
        if not csrftoken:
            raise LoopermanError("Could not extract csrftoken from the login page.")
        self._request(
            login_url,
            data={
                "csrftoken": csrftoken,
                "page_token": _field("page_token"),
                "user_email": email,
                "upass": password,
                "user_remember_code": "1",
                "user_disclaimer": "1",
                "submit": "submit",
            },
            headers={"Origin": BASE, "Referer": login_url},
            method="POST",
        )
        self._logged_in = None
        if not self.is_logged_in():
            raise NotLoggedIn("Login did not establish a session.")
        return True

    def ensure_session(self):
        """Restore cookies, else try email/password login from the env."""
        if self.is_logged_in():
            return True
        if os.environ.get("LOOPERMAN_EMAIL") and os.environ.get("LOOPERMAN_PASSWORD"):
            try:
                return self.login()
            except LoopermanError:
                return False
        return False

    # -- browsing ---------------------------------------------------------
    def search(self, kind, page=1, **kwargs):
        """Search loops or acapellas. Returns ``(items, pagination)``."""
        query = filters.build_query(kind, page=page, **kwargs)
        url = f"{BASE}/{kind}?{urllib.parse.urlencode(query)}"
        items, pagination = parse.parse_listing(self.get_html(url), kind=kind)
        return items, pagination

    def detail(self, kind, item_id):
        """Fetch one item's detail page. Raises NotLoggedIn when the page
        demands login for the data we need (preview URLs are public)."""
        if kind not in ("loops", "acapellas"):
            raise ValueError(f"kind must be 'loops' or 'acapellas', got {kind!r}")
        url = f"{BASE}/{kind}/detail/{item_id}"
        return parse.parse_detail(self.get_html(url), kind=kind, item_id=str(item_id))

    # -- downloads --------------------------------------------------------
    def download_link(self, kind, item_id):
        """Resolve the item's own ``/getfiles/`` URL (login-gated)."""
        if not self.is_logged_in():
            raise NotLoggedIn(
                "Download links need a logged-in session. Set LOOP_SESSION / "
                "LOOP_CSRF (from your browser) or LOOPERMAN_EMAIL / LOOPERMAN_PASSWORD."
            )
        url = f"{BASE}/{kind}/detail/{item_id}"
        link = parse.extract_download_link(self.get_html(url), item_id=str(item_id))
        if not link:
            raise LoopermanError(
                "No download link on the detail page: session may be expired, "
                "the daily quota may be reached, or Looperman changed its markup."
            )
        return link

    def fetch_media(self, url, referer=None):
        """Stream a /getfiles/ URL (follows the 307 to the signed file)."""
        response = self._request(
            url, headers={"Accept": "*/*", **({"Referer": referer} if referer else {})}
        )
        content_type = (response.headers.get("Content-Type") or "").split(";")[0].strip().lower()
        if content_type.startswith("text/") or content_type == "application/json":
            snippet = response.read(200).decode("latin-1", "replace").strip()
            raise NotAudio(
                f"Looperman returned {content_type or 'an unknown type'} instead of audio: "
                f"{snippet[:160]}"
            )
        return response

    def download(self, kind, item_id, destination):
        """Download one item into ``destination`` (a Path). Validates audio."""
        link = self.download_link(kind, item_id)
        response = self.fetch_media(link, referer=f"{BASE}/{kind}/detail/{item_id}")
        disposition = response.headers.get("Content-Disposition") or ""
        match = re.search(r"filename\*?=(?:UTF-8''|\"|')?([^\"';]+)", disposition, re.I)
        upstream_name = match.group(1).strip() if match else None
        destination = Path(destination)
        destination.parent.mkdir(parents=True, exist_ok=True)
        tmp = destination.with_suffix(destination.suffix + ".part")
        try:
            with tmp.open("wb") as out:
                while True:
                    chunk = response.read(64 * 1024)
                    if not chunk:
                        break
                    out.write(chunk)
            head = tmp.read_bytes()[:12]
            is_wav = head[:4] == b"RIFF" and head[8:12] == b"WAVE"
            is_mp3 = head[:3] == b"ID3" or (len(head) >= 2 and head[0] == 0xFF and head[1] & 0xE0 == 0xE0)
            if not (is_wav or is_mp3):
                raise NotAudio(
                    f"Downloaded file for {kind} {item_id} is neither WAV nor MP3 "
                    f"(first bytes: {head[:8]!r}). Refusing to save it as audio."
                )
            if not is_wav and destination.suffix.lower() != ".mp3":
                destination = destination.with_suffix(".mp3")
            tmp.replace(destination)
        except BaseException:
            try:
                tmp.unlink()
            except OSError:
                pass
            raise
        return {"path": str(destination), "upstream_filename": upstream_name,
                "kind": kind, "id": str(item_id)}
