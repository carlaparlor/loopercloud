"""LoopCloud CLI: ``python -m loopcloud_bridge`` (or the ``loopcloud`` script).

    loopcloud serve [--port 8765] [--open]
    loopcloud whoami
    loopcloud search [keyword] [--kind loops|acapellas] [--genre Trap] [--bpm 140] [--key Am] [--page 1]
    loopcloud download <id> [--kind loops|acapellas]
    loopcloud library
"""

import argparse
import json
import sys

from .looperman.client import LoopermanClient, LoopermanError, NotLoggedIn
from .looperman.library import Library, default_library_dir
from . import server


def _print_items(items, pagination):
    for item in items:
        bits = " · ".join(str(x) for x in [
            item.get("bpm") and f"{item['bpm']} BPM",
            item.get("key") and f"Key {item['key']}",
            item.get("genre"),
            item.get("category"),
            item.get("duration_seconds") and f"{item['duration_seconds']}s",
        ] if x)
        print(f"  #{item['id']}  {item['title']}  — {item.get('author') or '?'}  {bits}")
        print(f"        {item.get('url')}")
    if pagination and pagination.get("total"):
        print(f"\n{pagination['from']}–{pagination['to']} of {pagination['total']}")


def main(argv=None):
    parser = argparse.ArgumentParser(prog="loopcloud", description="Looperman -> DAW bridge")
    sub = parser.add_subparsers(dest="command", required=True)

    p = sub.add_parser("serve", help="Start the local bridge + web UI")
    p.add_argument("--port", type=int, default=None)
    p.add_argument("--host", default="127.0.0.1")
    p.add_argument("--open", action="store_true", help="Open the UI in a browser")

    sub.add_parser("whoami", help="Check whether your Looperman session is valid")

    p = sub.add_parser("search", help="Search Looperman (previews need no login)")
    p.add_argument("keyword", nargs="?", default="")
    p.add_argument("--kind", choices=("loops", "acapellas"), default="loops")
    p.add_argument("--genre"); p.add_argument("--category"); p.add_argument("--key")
    p.add_argument("--bpm", type=int); p.add_argument("--ftempo", type=int); p.add_argument("--ttempo", type=int)
    p.add_argument("--tsig"); p.add_argument("--when"); p.add_argument("--order")
    p.add_argument("--page", type=int, default=1)
    p.add_argument("--json", action="store_true")

    p = sub.add_parser("download", help="Download one item into the library (login required)")
    p.add_argument("id")
    p.add_argument("--kind", choices=("loops", "acapellas"), default="loops")

    sub.add_parser("library", help="List the local library")

    args = parser.parse_args(argv)
    try:
        if args.command == "serve":
            server.serve(host=args.host, port=args.port, open_browser=args.open)
            return 0
        client = LoopermanClient()
        if args.command == "whoami":
            print("logged in:" , client.ensure_session(), "| username:", client.username)
            return 0
        if args.command == "search":
            kwargs = {}
            for key in ("genre", "category", "key", "tsig", "when", "order", "ftempo", "ttempo", "bpm"):
                if getattr(args, key, None) is not None:
                    kwargs[key] = getattr(args, key)
            if args.keyword:
                kwargs["keyword"] = args.keyword
            items, pagination = client.search(args.kind, page=args.page, **kwargs)
            if args.json:
                print(json.dumps({"items": items, "pagination": pagination}, indent=1))
            else:
                _print_items(items, pagination)
            return 0
        if args.command == "download":
            library = Library()
            detail = client.detail(args.kind, args.id) or {"id": args.id, "kind": args.kind}
            destination = library.path_for(detail)
            if destination.is_file():
                print(f"Already in library: {destination}")
                return 0
            result = client.download(args.kind, args.id, destination)
            record = library.add(detail, destination.name,
                                 playable=destination.suffix.lower() == ".wav")
            print(f"Saved: {result['path']}")
            print(f"Library entry: {record['title']} ({record.get('bpm')} BPM, {record.get('key')})")
            return 0
        if args.command == "library":
            library = Library(default_library_dir())
            library.prune_missing()
            for item in library.items:
                print(f"  {item.get('file')}  — {item.get('title')} ({item.get('bpm')} BPM, {item.get('key')})")
            print(f"\n{len(library.items)} file(s) in {library.root}")
            return 0
    except NotLoggedIn as exc:
        print(f"Not logged in: {exc}", file=sys.stderr)
        return 2
    except LoopermanError as exc:
        print(f"Looperman error: {exc}", file=sys.stderr)
        return 1
    except KeyboardInterrupt:
        return 130
    return 0
