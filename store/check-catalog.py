#!/usr/bin/env python3
"""Every version_match in the Store's catalog reads a whole version.

The Store takes the version a package carries from the app's own version file: the first group of the catalog's
version_match on that file's text (own_version), which it compares with the version the release is tagged with.
A pattern that reads a fixed number of segments cuts a version short, and the Store then answers "Wrong version
inside" and installs nothing (#531: BananaFileManager 2.1.1 read as 2.1). The release's version is always of the
shape the Store accepts (VER_RE: numbers joined by dots), so a file that holds nothing but the version must give
that whole version back, whatever number of segments it has.

Only the apps whose version file holds the version alone are held to it (VERSION, current, version); the others
read a version out of a larger file (a manifest, a README, a Lua source) and say where it is.

  python3 -I store/check-catalog.py [store/catalog.json]
Exits 0 when every one of them reads a whole version, 1 with the apps' names on stderr otherwise.
"""
import json
import os
import re
import sys

# the versions the Store accepts (VER_RE in rocknixds-store), one of each shape it can be tagged with
SAMPLES = ["1", "1.2", "1.2.3", "1.2.3.4", "12.0.1"]
# a version file that holds the version and nothing else
PLAIN = ("VERSION", "current", "version")


def main(argv):
    path = argv[1] if len(argv) > 1 else os.path.join(os.path.dirname(os.path.abspath(__file__)), "catalog.json")
    with open(path, encoding="utf-8") as f:
        catalog = json.load(f)
    bad = []
    checked = 0
    for app in catalog.get("apps", []):
        package = app.get("package") or {}
        pattern, version_file = package.get("version_match"), package.get("version_file")
        if not pattern or not version_file or os.path.basename(version_file) not in PLAIN:
            continue
        checked += 1
        try:
            rx = re.compile(pattern)
        except re.error as e:
            bad.append("%s: version_match is not a regex (%s)" % (app.get("id"), e))
            continue
        for v in SAMPLES:
            m = rx.search(v + "\n")          # the file as the packages carry it: the version, then a newline
            got = m.group(1).strip() if m and m.groups() else ""
            if got != v:
                bad.append("%s: %r reads %r as %r" % (app.get("id"), pattern, v, got or "nothing"))
                break
    if bad:
        for line in bad:
            print("check-catalog: " + line, file=sys.stderr)
        return 1
    print("check-catalog: %d version_match patterns, every one reads a whole version" % checked)
    return 0


if __name__ == "__main__":
    sys.exit(main(sys.argv))
