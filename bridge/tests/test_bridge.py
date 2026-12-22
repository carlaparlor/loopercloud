"""Offline tests for the Looperman parser, filters, library and client.

Run from the repo root:  python3 -m unittest discover -s bridge/tests -v
No network access is needed: the client is tested through a fake opener.
"""

import io
import sys
import unittest
from pathlib import Path
from unittest import mock

sys.path.insert(0, str(Path(__file__).resolve().parents[1]))

from loopcloud_bridge.looperman import filters, parse  # noqa: E402
from loopcloud_bridge.looperman.client import (  # noqa: E402
    LoopermanClient, NotAudio, NotLoggedIn, RateLimited,
)
from loopcloud_bridge.looperman.library import Library  # noqa: E402

FIXTURES = Path(__file__).resolve().parent / "fixtures"


class ParseTests(unittest.TestCase):
    def test_listing_two_items_scoped_correctly(self):
        items, pagination = parse.parse_listing(
            (FIXTURES / "listing.html").read_text(encoding="utf-8"), kind="loops")
        self.assertEqual(len(items), 2)
        first, second = items
        self.assertEqual(first["id"], "439195")
        self.assertEqual(first["title"], "32 Wet Concrete 126 BPM")
        self.assertEqual(first["author"], "clickmepls")
        self.assertEqual(first["bpm"], 126)
        self.assertEqual(first["genre"], "Garage")
        self.assertEqual(first["category"], "Drum")
        self.assertEqual(first["key"], "Unknown")
        self.assertEqual(first["size"], "1.28 MB")
        self.assertEqual(first["time_signature"], "4/4")
        self.assertEqual(first["duration_seconds"], 8)
        self.assertEqual(first["downloads"], 526)
        self.assertEqual(first["preview_url"],
                         "https://www.looperman.com/media/loops/preview1.mp3")
        # Second item must not inherit the first item's tags/preview.
        self.assertEqual(second["id"], "439196")
        self.assertEqual(second["bpm"], 129)
        self.assertEqual(second["key"], "Am")
        self.assertIsNone(second["size"])
        self.assertEqual(second["preview_url"],
                         "https://www.looperman.com/media/loops/preview2.mp3")
        self.assertEqual(pagination["total"], 5000)
        self.assertTrue(pagination["total_capped"])

    def test_download_link_is_first_after_h1(self):
        html_text = (FIXTURES / "detail.html").read_text(encoding="utf-8")
        self.assertEqual(
            parse.extract_download_link(html_text),
            "https://www.looperman.com/getfiles/439195/looperman-439195.wav")

    def test_parse_detail_returns_main_item(self):
        html_text = (FIXTURES / "detail.html").read_text(encoding="utf-8")
        item = parse.parse_detail(html_text, kind="loops", item_id="439195")
        self.assertIsNotNone(item)
        self.assertEqual(item["id"], "439195")
        self.assertEqual(item["bpm"], 126)


class FilterTests(unittest.TestCase):
    def test_resolve_by_label_id_and_slug(self):
        self.assertEqual(filters.resolve_genre("Trap"), ("54", "Trap"))
        self.assertEqual(filters.resolve_genre("54"), ("54", "Trap"))
        self.assertEqual(filters.resolve_genre("free-trap-loops-samples-sounds-wavs-download")[0], "54")
        self.assertEqual(filters.resolve_category("Drum Loops"), ("1", "Drum"))
        self.assertEqual(filters.resolve_key("Bb"), ("a", "A"))
        self.assertEqual(filters.resolve_key("A#m"), ("asm", "A#m"))
        self.assertEqual(filters.resolve_time_signature("4/4"), ("4x4", "4/4"))

    def test_unknown_filter_suggests(self):
        with self.assertRaises(filters.UnknownFilter) as ctx:
            filters.resolve_genre("Trapzz")
        self.assertIn("trap", ctx.exception.suggestions)

    def test_build_query_exact_bpm(self):
        query = filters.build_query("loops", genre="Trap", bpm=140, key="Cm", page=2)
        self.assertEqual(query["gid"], "54")
        self.assertEqual((query["ftempo"], query["ttempo"]), ("140", "140"))
        self.assertEqual(query["mkey"], "cm")
        self.assertEqual(query["page"], "2")

    def test_build_query_keyword(self):
        query = filters.build_query("loops", keyword="+funky -techno")
        self.assertEqual(query["keys"], "+funky -techno")


class LibraryTests(unittest.TestCase):
    def test_add_dedupe_and_playable_wavs(self):
        with mock.patch.dict("os.environ", {}, clear=False):
            lib = Library(Path(__file__).parent / "_tmp_library")
            try:
                lib._items = []
                item = {"id": "439195", "kind": "loops", "title": "32 Wet Concrete",
                        "bpm": 126, "key": "Unknown"}
                record = lib.add(item, "439195_32-wet-concrete.wav", playable=True)
                self.assertEqual(record["file"], "439195_32-wet-concrete.wav")
                self.assertEqual(len(lib.items), 1)
                # Same (kind, id) replaces instead of duplicating.
                lib.add(item, "439195_32-wet-concrete.wav", playable=True)
                self.assertEqual(len(lib.items), 1)
                # Acapellas are recorded but not playable in the VST.
                lib.add({"id": "9", "kind": "acapellas", "title": "Vocal"}, "9_vocal.mp3",
                        playable=False)
                self.assertEqual(lib.find_by_id("9", "acapellas")["playable"], False)
                self.assertEqual(lib.playable_wavs(), [])  # file not on disk yet
                (lib.root / "439195_32-wet-concrete.wav").write_bytes(b"RIFF")
                self.assertEqual([p.name for p in lib.playable_wavs()],
                                 ["439195_32-wet-concrete.wav"])
            finally:
                import shutil
                shutil.rmtree(lib.root, ignore_errors=True)


class _FakeResponse:
    def __init__(self, body=b"", headers=None, url=""):
        self._body = io.BytesIO(body)
        self.headers = headers or {}
        self._url = url

    def read(self, size=-1):
        return self._body.read(size)

    def geturl(self):
        return self._url


class _FakeOpener:
    """Returns canned responses in order; records requests."""

    def __init__(self, responses):
        self.responses = list(responses)
        self.requests = []

    def open(self, request, timeout=None):
        self.requests.append(request)
        return self.responses.pop(0)


class ClientTests(unittest.TestCase):
    def _client(self, opener):
        return LoopermanClient(min_interval=0, opener=opener)

    def test_is_logged_in_detects_login_redirect(self):
        opener = _FakeOpener([_FakeResponse(b"<h1>Loops</h1>",
                                           url="https://www.looperman.com/account/login")])
        self.assertFalse(self._client(opener).is_logged_in())

    def test_is_logged_in_when_account_page_served(self):
        opener = _FakeOpener([_FakeResponse(b"<h1>clickmepls</h1>",
                                           url="https://www.looperman.com/account/")])
        client = self._client(opener)
        self.assertTrue(client.is_logged_in())
        self.assertEqual(client.username, "clickmepls")

    def test_download_link_requires_login(self):
        opener = _FakeOpener([_FakeResponse(b"", url="https://www.looperman.com/account/login")])
        with self.assertRaises(NotLoggedIn):
            self._client(opener).download_link("loops", "439195")

    def test_download_rejects_html_saved_as_wav(self):
        wav_head = b"RIFF" + b"\x00" * 4 + b"WAVE" + b"fmt "
        opener = _FakeOpener([
            _FakeResponse(b"<h1>clickmepls</h1>", url="https://www.looperman.com/account/"),
            _FakeResponse((FIXTURES / "detail.html").read_bytes()),
            _FakeResponse(b"<html>Sorry, quota</html>", headers={"Content-Type": "text/html"}),
        ])
        client = self._client(opener)
        import tempfile
        with tempfile.TemporaryDirectory() as tmp:
            with self.assertRaises(NotAudio):
                client.download("loops", "439195", Path(tmp) / "x.wav")
            self.assertEqual(list(Path(tmp).iterdir()), [])

    def test_download_writes_valid_wav(self):
        wav_body = b"RIFF" + b"\x24\x00\x00\x00" + b"WAVEfmt " + b"\x10\x00\x00\x00" + b"\x01\x00"
        opener = _FakeOpener([
            _FakeResponse(b"<h1>clickmepls</h1>", url="https://www.looperman.com/account/"),
            _FakeResponse((FIXTURES / "detail.html").read_bytes()),
            _FakeResponse(wav_body, headers={"Content-Type": "audio/wav",
                                              "Content-Disposition": 'filename="loop.wav"'}),
        ])
        client = self._client(opener)
        import tempfile
        with tempfile.TemporaryDirectory() as tmp:
            result = client.download("loops", "439195", Path(tmp) / "439195_loop.wav")
            self.assertTrue(Path(result["path"]).is_file())
            self.assertEqual(Path(result["path"]).read_bytes(), wav_body)


if __name__ == "__main__":
    unittest.main()
