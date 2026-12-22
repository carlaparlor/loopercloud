"""Parse Looperman listing and detail pages.

Looperman renders every listing card as a sequence::

    [data-mp3="<preview>"]  ->  a.player-title (detail URL)
    ->  profile link  ->  .tag-wrapper anchors  ->  next [data-mp3]

The shared ``div.col-12`` wrapper means "find the card's parent" returns the
same ancestor for every item, so this parser instead splits the document at
each ``data-mp3`` marker and reads only the region that belongs to one item.

On a detail page the item's own download link is the first ``/getfiles/``
anchor after the ``<h1>``; related cards follow with their own links.

The parser is deliberately stdlib-only (``re`` + ``html``) so the bridge can
ship as a single-file .exe with no third-party dependencies.
"""

import html
import json
import re
from urllib.parse import urljoin

BASE = "https://www.looperman.com"

_DETAIL_RE = re.compile(r"/(loops|acapellas)/detail/(\d+)(?:/[^\"'\s<>]*)?")
_MP3_RE = re.compile(r"data-mp3\s*=\s*[\"']([^\"']+)[\"']", re.I)
_TITLE_RE = re.compile(
    r"<a[^>]+class\s*=\s*[\"'][^\"']*player-title[^\"']*[\"'][^>]+href\s*=\s*[\"']([^\"']+)[\"'][^>]*>(.*?)</a>",
    re.I | re.S,
)
_TITLE_RE_FALLBACK = re.compile(
    r"<a[^>]+href\s*=\s*[\"'](/[^\"']*/(?:loops|acapellas)/detail/\d+[^\"']*)[\"'][^>]*>(.*?)</a>",
    re.I | re.S,
)
_PROFILE_RE = re.compile(r"/users/profile/(\d+)", re.I)
# One anchor anywhere in a region: (tag attrs, inner html). href and
# data-bs-title are extracted from the attrs independently — combining them
# in one regex made the optional hint group lose to the lazy [^>]*? skip.
_ANCHOR_RE = re.compile(r"<a\b([^>]*)>(.*?)</a>", re.I | re.S)
_ATTR_RE = re.compile(r"([\w-]+)\s*=\s*[\"']([^\"']*)[\"']", re.I)
_TAG_WRAPPER_RE = re.compile(
    r"class\s*=\s*[\"'][^\"']*tag-wrapper[^\"']*[\"'][^>]*>(.*?)</div>", re.I | re.S
)
_BPM_RE = re.compile(r"^(\d+)\s*bpm$", re.I)
_DURATION_HINT_RE = re.compile(r"(\d+)\s+seconds?", re.I)
_STAT_HINT_RE = re.compile(r"(\d[\d,]*)\s*(downloads?|favs?|comments?|favourites?)", re.I)
_SIZE_HINT_RE = re.compile(r"File\s*Size\s*:\s*([^\"]+)", re.I)
_KEY_HINT_RE = re.compile(r"key of\s+(.+)", re.I)
_DAW_HINT_RE = re.compile(r"created with\s+(.+)", re.I)
_GETFILES_RE = re.compile(r"href\s*=\s*[\"'](?:https?://[^/]+)?(/getfiles/[^\"']+)[\"']", re.I)
_WINDOW_RE = re.compile(
    r"(?:Loops|Acapellas)\s+([\d,]+)\s*-\s*([\d,]+)\s+of\s+([\d,]+)", re.I
)
_SHAPED_DURATION_RE = re.compile(r"P(?:\d+D)?T(?:(\d+)H)?(?:(\d+)M)?(?:(\d+(?:\.\d+)?)S)?")
_TIMER_RE = re.compile(r"(\d+):(\d{2})")


def _abs(href):
    if not href:
        return None
    return urljoin(BASE, href)


def _strip_tags(fragment):
    text = re.sub(r"<[^>]+>", " ", fragment or "")
    return re.sub(r"\s+", " ", html.unescape(text)).strip()


def _num(text):
    try:
        return int(str(text).replace(",", ""))
    except (TypeError, ValueError):
        return None


def _parse_tags(region):
    """Extract bpm/genre/category/key/size/time signature/daw from a region."""
    data = {"tags": [], "bpm": None, "genre": None, "category": None,
            "key": None, "size": None, "time_signature": None, "daw": None}
    wrapper = None
    m = _TAG_WRAPPER_RE.search(region)
    if m:
        wrapper = m.group(1)
    # The wrapper regex above stops at the first </div>; tag wrappers only
    # contain anchors, so this is safe. Fall back to all anchors in the region
    # when a card uses different markup.
    source = wrapper if wrapper else region
    for attrs, raw_text in _ANCHOR_RE.findall(source):
        attr_map = {k.lower(): html.unescape(v) for k, v in _ATTR_RE.findall(attrs)}
        href = attr_map.get("href", "")
        hint = attr_map.get("data-bs-title", "").strip()
        text = _strip_tags(raw_text)
        if not text:
            continue
        data["tags"].append({"label": text, "url": _abs(href)})
        bpm_match = _BPM_RE.match(text)
        if bpm_match:
            data["bpm"] = int(bpm_match.group(1))
        elif hint.lower().startswith("genre"):
            data["genre"] = re.sub(r"\s+(Loops|Acapellas)$", "", text).strip()
        elif hint.lower().startswith("category"):
            data["category"] = re.sub(r"\s+Loops$", "", text).strip()
        elif "time signature" in hint.lower():
            data["time_signature"] = text
        elif "file size" in hint.lower():
            data["size"] = text
        elif "key of" in hint.lower():
            key_match = _KEY_HINT_RE.search(hint)
            data["key"] = (key_match.group(1) if key_match else text.replace("Key :", "")).strip()
        elif "created with" in hint.lower():
            daw_match = _DAW_HINT_RE.search(hint)
            data["daw"] = daw_match.group(1).strip() if daw_match else text
    return data


def _parse_region(region, kind_hint=None):
    title_match = _TITLE_RE.search(region) or _TITLE_RE_FALLBACK.search(region)
    if not title_match:
        return None
    href, raw_title = title_match.group(1), title_match.group(2)
    detail = _DETAIL_RE.search(href)
    if not detail:
        return None
    kind = detail.group(1)
    if kind_hint and kind != kind_hint:
        return None
    mp3_match = _MP3_RE.search(region)
    preview = _abs(html.unescape(mp3_match.group(1))) if mp3_match else None
    profile = _PROFILE_RE.search(region)
    tags = _parse_tags(region)
    item = {
        "id": detail.group(2),
        "kind": kind,
        "title": _strip_tags(raw_title),
        "url": _abs(href),
        "preview_url": preview,
        "author": None,
        "author_id": profile.group(1) if profile else None,
        "duration_seconds": None,
        "downloads": None,
        "favorites": None,
        "comments": None,
    }
    # Author name: the first plain profile anchor's text after the title.
    author_match = re.search(
        r"href\s*=\s*[\"'](?:https?://[^/]+)?/users/profile/\d+[\"'][^>]*>([^<]+)<", region, re.I
    )
    if author_match:
        item["author"] = _strip_tags(author_match.group(1))
    for hint_match in re.finditer(r"data-bs-title\s*=\s*[\"']([^\"']+)[\"']", region, re.I):
        hint = html.unescape(hint_match.group(1))
        duration = _DURATION_HINT_RE.fullmatch(hint.strip())
        if duration:
            item["duration_seconds"] = int(duration.group(1))
        stat = _STAT_HINT_RE.fullmatch(hint.strip())
        if stat:
            label = stat.group(2).lower()
            value = _num(stat.group(1))
            if value is not None:
                if label.startswith("download"):
                    item["downloads"] = value
                elif label.startswith("fav"):
                    item["favorites"] = value
                elif label.startswith("comment"):
                    item["comments"] = value
    item.update(tags)
    return item


def _json_ld_items(document):
    """AudioObject entries from JSON-LD, used as a fallback for previews."""
    found = []
    for script in re.findall(
        r"<script[^>]+type\s*=\s*[\"']application/ld\+json[\"'][^>]*>(.*?)</script>",
        document, re.I | re.S,
    ):
        try:
            data = json.loads(script)
        except (ValueError, TypeError):
            continue
        entries = data if isinstance(data, list) else [data]
        for entry in entries:
            if isinstance(entry, dict) and "contentUrl" in entry:
                found.append(entry)
    return found


def _iso_duration(value):
    if not value:
        return None
    match = _SHAPED_DURATION_RE.fullmatch(str(value).strip())
    if not match:
        return None
    hours, minutes, seconds = (float(part) if part else 0 for part in match.groups())
    return int(round(hours * 3600 + minutes * 60 + seconds))


def parse_listing(html_text, kind=None):
    """Parse a listing page into (items, pagination)."""
    document = html_text or ""
    markers = [m.start() for m in _MP3_RE.finditer(document)]
    items = []
    if markers:
        bounds = markers + [len(document)]
        for start, end in zip(bounds, bounds[1:]):
            item = _parse_region(document[start:end], kind_hint=kind)
            if item:
                items.append(item)
    else:
        # No data-mp3 markers: fall back to one region per detail anchor.
        for match in _TITLE_RE_FALLBACK.finditer(document):
            item = _parse_region(document[match.start():], kind_hint=kind)
            if item and all(existing["id"] != item["id"] for existing in items):
                items.append(item)
    if not items:
        # Last resort: JSON-LD only carries the hero item on some pages.
        for entry in _json_ld_items(document):
            item = {
                "id": None, "kind": kind or "loops", "title": entry.get("name"),
                "url": entry.get("url"), "preview_url": entry.get("contentUrl"),
                "author": (entry.get("author") or {}).get("name")
                if isinstance(entry.get("author"), dict) else None,
                "author_id": None,
                "duration_seconds": _iso_duration(entry.get("duration")),
                "downloads": None, "favorites": None, "comments": None,
                "tags": [], "bpm": None, "genre": None, "category": None,
                "key": None, "size": None, "time_signature": None, "daw": None,
            }
            if item["id"] is None and item["url"]:
                m = _DETAIL_RE.search(item["url"])
                if m:
                    item["id"], item["kind"] = m.group(2), m.group(1)
            if item["id"]:
                items.append(item)
    window = _WINDOW_RE.search(document)
    if window:
        pagination = {
            "from": _num(window.group(1)), "to": _num(window.group(2)),
            "total": _num(window.group(3)),
            "total_capped": _num(window.group(3)) is not None and _num(window.group(3)) >= 5000,
        }
    else:
        pagination = {"from": None, "to": None, "total": None, "total_capped": False}
    return items, pagination


def parse_detail(html_text, kind=None, item_id=None):
    """Parse a detail page for one item (the first region on the page)."""
    items, _ = parse_listing(html_text, kind=kind)
    for item in items:
        if item_id is None or item["id"] == str(item_id):
            return item
    # A detail page whose first region is only related content: fall back
    # to the JSON-LD AudioObject, which describes the page's own item.
    for entry in _json_ld_items(html_text or ""):
        item = {
            "id": str(item_id) if item_id else None,
            "kind": kind or "loops",
            "title": entry.get("name"),
            "url": entry.get("url") or (f"{BASE}/{kind or 'loops'}/detail/{item_id}" if item_id else None),
            "preview_url": entry.get("contentUrl"),
            "author": (entry.get("author") or {}).get("name")
            if isinstance(entry.get("author"), dict) else None,
            "author_id": None,
            "duration_seconds": _iso_duration(entry.get("duration")),
            "downloads": None, "favorites": None, "comments": None,
            "tags": [], "bpm": None, "genre": None, "category": None,
            "key": None, "size": None, "time_signature": None, "daw": None,
            "description": entry.get("description"),
        }
        return item
    return None


def extract_download_link(html_text, item_id=None):
    """The item's own ``/getfiles/`` link: first one after the ``<h1>``.

    Related cards follow the main item, so taking the first link in the
    document would download a *different* loop. Without an ``<h1>`` the
    first ``/getfiles/`` link is the best available guess.
    """
    document = html_text or ""
    heading = re.search(r"<h1[^>]*>.*?</h1>", document, re.I | re.S)
    scope = document[heading.end():] if heading else document
    match = _GETFILES_RE.search(scope)
    return _abs(match.group(1)) if match else None
