"""Local library: the on-disk index the VST3 plugin scans.

Layout::

    <library>/
        439195_32-wet-concrete-126-bpm.wav
        library.json          # metadata the plugin + bridge share

The plugin only ever plays ``.wav`` files (loops). Acapellas download as
MP3 and are recorded with ``playable: false`` so the plugin skips them and
the user can still drag them into the DAW from the library folder.
"""

import json
import re
import time
from pathlib import Path

INDEX_NAME = "library.json"


def default_library_dir():
    override = __import__("os").environ.get("LOOPCLOUD_LIBRARY")
    if override:
        return Path(override).expanduser()
    if __import__("os").name == "nt":
        base = Path(__import__("os").environ.get("APPDATA", Path.home()))
        return base / "LoopCloud" / "library"
    return Path.home() / ".local" / "share" / "LoopCloud" / "library"


def slugify(text):
    slug = re.sub(r"[^a-z0-9]+", "-", (text or "").lower()).strip("-")
    return slug[:80] or "loop"


class Library:
    def __init__(self, root=None):
        self.root = Path(root or default_library_dir()).expanduser()
        self.index_path = self.root / INDEX_NAME
        self._items = []
        self.load()

    # -- persistence ------------------------------------------------------
    def load(self):
        try:
            data = json.loads(self.index_path.read_text(encoding="utf-8"))
            self._items = data.get("items", []) if isinstance(data, dict) else []
        except Exception:
            self._items = []
        return self._items

    def save(self):
        self.root.mkdir(parents=True, exist_ok=True)
        tmp = self.index_path.with_suffix(".json.tmp")
        tmp.write_text(
            json.dumps({"version": 1, "updated_at": time.time(), "items": self._items},
                       indent=1),
            encoding="utf-8",
        )
        tmp.replace(self.index_path)

    # -- queries ----------------------------------------------------------
    @property
    def items(self):
        return list(self._items)

    def find_by_id(self, item_id, kind=None):
        for item in self._items:
            if str(item.get("id")) == str(item_id) and (kind is None or item.get("kind") == kind):
                return item
        return None

    def playable_wavs(self):
        """Sorted .wav paths the VST3 plugin can play."""
        paths = []
        for item in self._items:
            if item.get("playable") and item.get("file"):
                path = self.root / item["file"]
                if path.is_file():
                    paths.append(path)
        return sorted(paths, key=lambda p: p.name.lower())

    def prune_missing(self):
        kept = [i for i in self._items
                if not i.get("file") or (self.root / i["file"]).is_file()]
        if len(kept) != len(self._items):
            self._items = kept
            self.save()
        return kept

    # -- mutation ---------------------------------------------------------
    def path_for(self, item):
        """Deterministic filename: ``<id>_<slug>.<ext>``."""
        ext = ".wav" if item.get("kind") != "acapellas" else ".mp3"
        return self.root / f"{item['id']}_{slugify(item.get('title'))}{ext}"

    def add(self, item, file_name, playable=True):
        """Record a downloaded file. Dedupe by (kind, id)."""
        existing = self.find_by_id(item.get("id"), item.get("kind"))
        record = {
            "id": str(item.get("id")),
            "kind": item.get("kind", "loops"),
            "title": item.get("title") or file_name,
            "author": item.get("author"),
            "author_id": item.get("author_id"),
            "bpm": item.get("bpm"),
            "key": item.get("key"),
            "genre": item.get("genre"),
            "category": item.get("category"),
            "duration_seconds": item.get("duration_seconds"),
            "url": item.get("url"),
            "preview_url": item.get("preview_url"),
            "file": file_name,
            "playable": bool(playable),
            "downloaded_at": time.time(),
        }
        if existing:
            self._items[self._items.index(existing)] = record
        else:
            self._items.append(record)
        self.save()
        return record
