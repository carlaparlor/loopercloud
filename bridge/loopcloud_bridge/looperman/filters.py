"""Looperman filter vocabulary.

IDs below are the ones Looperman itself submits in its advanced-search
form (``/ajax/ajax_adv_search_modal``) and uses in listing URLs such as
``/loops?gid=54&cid=1&mkey=am&ftempo=140&ttempo=140&tsig=4x4``.

Only the values we have actually seen on the live site are listed here.
Unknown values raise :class:`UnknownFilter` with close suggestions instead
of silently producing an empty result page. Keyword search (``keys=``)
needs no vocabulary at all and is the safest way to find material.
"""

import difflib
import re

# genre id -> label
GENRES = {
    "56": "8Bit Chiptune", "52": "Acid", "3": "Acoustic", "67": "Afrobeat",
    "2": "Ambient", "66": "Big Room", "33": "Blues", "65": "Boom Bap",
    "37": "Breakbeat", "21": "Chill Out", "36": "Cinematic", "13": "Classical",
    "51": "Comedy", "44": "Country", "39": "Crunk", "17": "Dance",
    "55": "Dancehall", "30": "Deep House", "23": "Dirty", "18": "Disco",
    "11": "Drum And Bass", "5": "Dub", "49": "Dubstep", "64": "EDM",
    "42": "Electro", "16": "Electronic", "15": "Ethnic", "25": "Folk",
    "19": "Funk", "46": "Fusion", "24": "Garage", "31": "Glitch",
    "43": "Grime", "53": "Grunge", "48": "Hardcore", "61": "Hardstyle",
    "27": "Heavy Metal", "7": "Hip Hop", "22": "House", "63": "Indie",
    "38": "Industrial", "6": "Jazz", "10": "Jungle", "69": "Latin",
    "62": "Lo-Fi", "72": "Math Rock", "57": "Moombahton", "34": "Orchestral",
    "70": "Phonk", "50": "Pop", "60": "Psychedelic", "14": "Punk",
    "8": "Rap", "4": "Reggae", "32": "Reggaeton", "45": "Religious",
    "12": "RnB", "1": "Rock", "29": "Samba", "41": "Ska", "59": "Soul",
    "47": "Spoken Word", "9": "Techno", "28": "Trance", "54": "Trap",
    "58": "Trip Hop", "68": "UK Drill", "71": "Vaporwave", "35": "Weird",
}

# category id -> label
CATEGORIES = {
    "40": "Accordion", "47": "Arpeggio", "35": "Bagpipe", "36": "Banjo",
    "2": "Bass", "43": "Bass Guitar", "44": "Bass Synth", "39": "Bass Wobble",
    "31": "Beatbox", "42": "Bells", "23": "Brass", "34": "Choir",
    "37": "Clarinet", "28": "Didgeridoo", "1": "Drum", "7": "Flute",
    "5": "Fx", "24": "Groove", "33": "Guitar Acoustic", "3": "Guitar Electric",
    "25": "Harmonica", "41": "Harp", "30": "Harpsichord", "32": "Mandolin",
    "22": "Orchestral", "26": "Organ", "11": "Pad", "20": "Percussion",
    "21": "Piano", "46": "Rhodes Piano", "12": "Scratch", "9": "Sitar",
    "45": "Soundscapes", "10": "Strings", "4": "Synth", "8": "Tabla",
    "38": "Ukulele", "29": "Violin", "6": "Vocal", "27": "Woodwind",
}

# Looperman only knows sharps: "s" = sharp, trailing "m" = minor.
KEYS = {
    "a": "A", "am": "Am", "as": "A#", "asm": "A#m",
    "b": "B", "bm": "Bm",
    "c": "C", "cm": "Cm", "cs": "C#", "csm": "C#m",
    "d": "D", "dm": "Dm", "ds": "D#", "dsm": "D#m",
    "e": "E", "em": "Em",
    "f": "F", "fm": "Fm", "fs": "F#", "fsm": "F#m",
    "g": "G", "gm": "Gm", "gs": "G#", "gsm": "G#m",
}

KEY_FLAT_ALIASES = {
    "bb": "a", "bbm": "am", "db": "cs", "dbm": "csm", "eb": "ds", "ebm": "dsm",
    "gb": "fs", "gbm": "fsm", "ab": "gs", "abm": "gsm",
}

TIME_SIGNATURES = {"4x4": "4/4", "2x4": "2/4", "3x4": "3/4", "6x8": "6/8"}
WHEN = {
    "1": "Last 24 Hours", "5": "Last 48 Hours", "2": "Last 7 Days",
    "3": "Last 30 Days", "4": "Last 60 Days",
}
ORDERS = {
    "date": "Date", "name": "Title", "author": "Author", "genre": "Genre",
    "tempo": "Tempo", "fsize": "File Size", "duration": "Duration",
    "downloads": "Downloads", "favs": "Favourites", "comments": "Comments",
}
PER_PAGE = {"25": 25, "50": 50, "100": 100}

# Acapella-only vocabularies
USAGE_RIGHTS = {
    "1": "Free Commercial & Non Commercial",
    "2": "Free Non Commercial Only / Commercial Licence Required",
}
VOCAL_TYPES = {"1": "Hook", "2": "Verse", "3": "Full Song"}
VOCAL_GENDERS = {"1": "Male Vocal Only", "2": "Female Vocal Only", "3": "Both Male & Female"}
VOCAL_STYLES = {"1": "Rap Only", "2": "Singing Only", "3": "Rap & Singing"}
AUTOTUNE = {"1": "Didn't Use Autotune", "2": "Used Autotune"}
ADULT = {"y": "Has Adult Content", "n": "Remove Adult Content"}


class UnknownFilter(ValueError):
    """A filter value Looperman does not know; carries close matches."""

    def __init__(self, name, value, suggestions):
        self.name = name
        self.value = value
        self.suggestions = suggestions
        hint = f" Suggestions: {', '.join(suggestions)}." if suggestions else ""
        super().__init__(f"{name}: unknown value {value!r}.{hint}")


def _norm(value):
    text = str(value).strip().lower()
    text = text.replace("&", " and ")
    text = re.sub(r"[^a-z0-9#]+", " ", text)
    return re.sub(r"\s+", " ", text).strip()


def _index(table, extra_suffixes=()):
    index = {}
    for key_id, label in table.items():
        index.setdefault(_norm(label), key_id)
        index.setdefault(_norm(key_id), key_id)
        for suffix in extra_suffixes:
            index.setdefault(f"{_norm(label)} {suffix}", key_id)
    return index


_GENRE_INDEX = _index(GENRES, ("loops", "acapellas", "loop", "samples"))
_CATEGORY_INDEX = _index(CATEGORIES, ("loops", "loop", "samples"))


def _resolve(name, value, table, index, suffixes=()):
    """Accept an id, a label, or a slug and return (id, canonical label)."""
    if value is None or str(value).strip() == "":
        return None, None
    raw = str(value).strip()
    if raw in table:
        return raw, table[raw]
    normalised = _norm(raw)
    normalised = re.sub(r"^free ", "", normalised)
    if "loops samples" in normalised or "acapellas vocals" in normalised:
        normalised = re.sub(r" (loops?|acapellas?) samples.*$", "", normalised)
    for suffix in suffixes:
        if normalised.endswith(" " + suffix):
            normalised = normalised[: -len(suffix) - 1]
    if normalised in index:
        return index[normalised], table[index[normalised]]
    if normalised.endswith("s") and normalised[:-1] in index:
        return index[normalised[:-1]], table[index[normalised[:-1]]]
    suggestions = difflib.get_close_matches(normalised, list(index), n=4)
    raise UnknownFilter(name, value, suggestions)


def resolve_genre(value):
    return _resolve("genre", value, GENRES, _GENRE_INDEX, ("loops", "acapellas", "loop"))


def resolve_category(value):
    return _resolve("category", value, CATEGORIES, _CATEGORY_INDEX, ("loops", "loop"))


def resolve_key(value):
    if value is None or str(value).strip() == "":
        return None, None
    raw = str(value).strip().lower().replace(" ", "")
    if raw in KEY_FLAT_ALIASES:
        raw = KEY_FLAT_ALIASES[raw]
    if raw in KEYS:
        return raw, KEYS[raw]
    # Accept display labels such as "A#m" or "Bb".
    lowered = raw.replace("#", "s").replace("b", "") if raw not in KEYS else raw
    for key_id, label in KEYS.items():
        if label.lower() == str(value).strip().lower():
            return key_id, label
    raise UnknownFilter("key", value, list(KEYS.values())[:8])


def resolve_time_signature(value):
    if value is None or str(value).strip() == "":
        return None, None
    raw = str(value).strip()
    if raw in TIME_SIGNATURES:
        return raw, TIME_SIGNATURES[raw]
    if "/" in raw:
        wanted = raw.replace("/", "x")
        if wanted in TIME_SIGNATURES:
            return wanted, TIME_SIGNATURES[wanted]
    raise UnknownFilter("time signature", value, list(TIME_SIGNATURES.values()))


def resolve_choice(name, value, table):
    if value is None or str(value).strip() == "":
        return None, None
    raw = str(value).strip()
    if raw in table:
        return raw, table[raw]
    for key_id, label in table.items():
        if label.lower() == raw.lower():
            return key_id, label
    raise UnknownFilter(name, value, list(table.values()))


def build_query(kind, *, genre=None, category=None, key=None, bpm=None,
                ftempo=None, ttempo=None, tsig=None, when=None, order=None,
                direction=None, keyword=None, page=1, per_page=25,
                extra=None):
    """Build the query-string dict Looperman's listing pages expect.

    ``kind`` is ``"loops"`` or ``"acapellas"``. A single ``bpm`` becomes an
    exact ``ftempo``/``ttempo`` pair; ``keyword`` is sent as ``keys`` where
    a leading ``+`` includes and ``-`` excludes a word.
    """
    if kind not in ("loops", "acapellas"):
        raise ValueError(f"kind must be 'loops' or 'acapellas', got {kind!r}")
    pairs = {}
    genre_id, _ = resolve_genre(genre)
    if genre_id:
        pairs["gid"] = genre_id
    category_id, _ = resolve_category(category)
    if category_id:
        pairs["cid"] = category_id
    key_id, _ = resolve_key(key)
    if key_id:
        pairs["mkey"] = key_id
    if bpm is not None:
        pairs["ftempo"] = str(int(bpm))
        pairs["ttempo"] = str(int(bpm))
    else:
        if ftempo is not None:
            pairs["ftempo"] = str(int(ftempo))
        if ttempo is not None:
            pairs["ttempo"] = str(int(ttempo))
    tsig_id, _ = resolve_time_signature(tsig)
    if tsig_id:
        pairs["tsig"] = tsig_id
    when_id, _ = resolve_choice("when", when, WHEN)
    if when_id:
        pairs["when"] = when_id
    if order:
        order_id, _ = resolve_choice("order", order, ORDERS)
        pairs["order"] = order_id
        pairs["dir"] = "a" if str(direction).lower() == "a" else "d"
    if keyword:
        pairs["keys"] = keyword
    if per_page:
        pairs["ppage"] = str(int(per_page))
    if page and int(page) > 1:
        pairs["page"] = str(int(page))
    if extra:
        pairs.update({str(k): str(v) for k, v in extra.items() if v not in (None, "")})
    return pairs
