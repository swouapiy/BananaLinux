#!/usr/bin/env python3
"""Peel 3DS's catalog entry with a real release, on the PC: the Store's package manager in BananaOS mode installs the
release's ZIP on a stand-in handheld under a temporary folder (GitHub's answers as files) and the checks follow what
the handheld would see. Peel updates itself as well (its update.py swaps /data/store/apps/peel3ds whole and keeps the
copy before in /data/peel/updates/previous, and its tile puts that back when the new one never drew a frame), so
besides install and remove this checks that the two agree:
- the package's VERSION (what the Store reads) and its runtime/peel-runtime.json "release" (what Peel's updater reads)
  are the release's version;
- after Peel's own update (its update.py's switch, run here on the stand-in) the Store lists the newer version as
  installed, offers no update back to the older one, leaves it on an install, and keeps the line's picture;
- the tile's own rollback leaves the Store listing the version put back;
- a Store update over a half-finished switch of Peel's (its "pending" still there) clears it, so the next start keeps
  the Store's copy instead of rolling back to the one before;
- a remove takes the app, its tile, its line and its picture off the card and leaves the user's /data/peel.
Needs the network for the release (or --zip, then --version): not one of CI's checks; run it on each new Peel release.
  python3 store/test-peel3ds.py <rocknixds-store, with BananaOS's patches as of 0.7.0> [--zip <zip> --version 0.1.4]"""
import argparse
import hashlib
import importlib.util
import json
import os
import re
import shutil
import subprocess
import sys
import tempfile
import urllib.request
from pathlib import Path

HERE = os.path.dirname(os.path.abspath(__file__))
REPO = "ievy3/Peel-3DS"


def latest_release(t):
    """the newest release's version, ZIP (downloaded into t) and its sha256 as GitHub lists it"""
    with urllib.request.urlopen("https://api.github.com/repos/%s/releases?per_page=100" % REPO, timeout=30) as r:
        rels = [x for x in json.load(r) if not x.get("draft") and re.fullmatch(r"v\d+\.\d+\.\d+", x["tag_name"])]
    rel = max(rels, key=lambda x: [int(n) for n in x["tag_name"][1:].split(".")])
    v = rel["tag_name"][1:]
    name = "Peel-3DS-v%s-BananaOS-aarch64.zip" % v
    asset = next(a for a in rel["assets"] if a["name"] == name)
    z = os.path.join(t, name)
    print("downloading %s" % name)
    with urllib.request.urlopen(asset["browser_download_url"], timeout=600) as r, open(z, "wb") as f:
        shutil.copyfileobj(r, f, 1 << 20)
    return v, z, asset["digest"][len("sha256:"):]


def sha256(p):
    h = hashlib.sha256()
    with open(p, "rb") as f:
        for chunk in iter(lambda: f.read(1 << 20), b""):
            h.update(chunk)
    return h.hexdigest()


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("cli")
    ap.add_argument("--zip")
    ap.add_argument("--version")
    a = ap.parse_args()
    if bool(a.zip) != bool(a.version):
        ap.error("--zip and --version go together")
    t = tempfile.mkdtemp(prefix="banana-peel3ds-")
    fails = []

    def check(ok, what):
        print(("ok   " if ok else "FAIL ") + what)
        if not ok:
            fails.append(what)

    try:
        if a.zip:
            v, z, digest = a.version, os.path.abspath(a.zip), sha256(a.zip)
        else:
            v, z, digest = latest_release(t)
            check(sha256(z) == digest, "the download is the ZIP GitHub lists (sha256 %s)" % digest)
        tag = "v" + v
        root = os.path.join(t, "root")
        os.makedirs(root + "/etc/banana")
        with open(root + "/etc/os-release", "w") as f:
            f.write("ID=bananaos\n")
        os.makedirs(root + "/data/store/tiles")
        share = os.path.join(t, "share")
        shutil.copytree(os.path.join(HERE, "apps"), os.path.join(share, "apps"))
        shutil.copy(os.path.join(HERE, "catalog.json"), share)
        shutil.copy(a.cli, os.path.join(share, "rocknixds-store"))
        dl = os.path.join(t, "dl", tag, "Peel-3DS-%s-BananaOS-aarch64.zip" % tag)
        os.makedirs(os.path.dirname(dl))
        os.symlink(z, dl)
        api = os.path.join(t, "api", REPO + ".json")
        os.makedirs(os.path.dirname(api))
        with open(api, "w") as f:
            json.dump([{"tag_name": tag, "prerelease": True, "body": "", "assets": [
                {"name": os.path.basename(dl), "size": os.path.getsize(z), "digest": "sha256:" + digest}]}], f)
        env = dict(os.environ, RNDS_STORE_PLATFORM="banana", RNDS_STORE_ROOT=root, RNDS_STORE_DEVICE="rgds-plus",
                   RNDS_STORE_MAIN_CATALOG="file://" + t + "/nowhere/catalog.json",
                   RNDS_STORE_API="file://" + t + "/api/{repo}.json",
                   RNDS_STORE_DOWNLOAD="file://" + t + "/dl/{tag}/{asset}")
        env.pop("RNDS_STORE_DATA", None)

        def run(*args, device="rgds-plus"):
            r = subprocess.run([sys.executable, os.path.join(share, "rocknixds-store")] + list(args),
                               env=dict(env, RNDS_STORE_DEVICE=device), stdout=subprocess.PIPE,
                               stderr=subprocess.STDOUT, text=True)
            return r.stdout

        def row(device="rgds-plus"):
            """(installed, newest, state) of Peel 3DS in the Store's list"""
            for ln in run("list", device=device).splitlines():
                f = ln.split("\t")
                if f[:2] == ["APP", "peel3ds"]:
                    return tuple(f[5:8])
            return None

        def version_file(d):
            with open(os.path.join(d, "VERSION")) as f:
                return f.read().strip()

        def manifest(d):
            with open(os.path.join(d, "runtime/peel-runtime.json")) as f:
                return json.load(f)["release"]

        def gamelist():
            try:
                with open(tiles + "/gamelist.xml", encoding="utf-8") as f:
                    return f.read()
            except OSError:
                return ""

        app = root + "/data/store/apps/peel3ds"
        tiles = root + "/data/store/tiles"
        tile = tiles + "/Peel 3DS.sh"
        picture = tiles + "/images/peel3ds-box.png"
        work = root + "/data/peel/updates"

        # BananaOS before 0.7.0: its Store checks the package for "library" before running the setup, and refuses
        with open(root + "/etc/banana/version", "w") as f:
            f.write("0.6.0.1\n")
        o = run("refresh")
        check(o.strip().endswith("OK"), "refresh: " + o.strip())
        check(row() and row()[2].startswith("needs-0.7.0"), "BananaOS 0.6.0.1: needs 0.7.0 (%s)" % (row(),))
        o = run("install", "peel3ds")
        check("FAIL" in o and not os.path.exists(app), "BananaOS 0.6.0.1: no install: " + o.strip().splitlines()[-1])

        with open(root + "/etc/banana/version", "w") as f:
            f.write("0.7.0\n")
        # the user's saves, a stale copy of the app and a "pending" left by an update of Peel's that never finished
        os.makedirs(root + "/data/peel/save")
        with open(root + "/data/peel/save/game.sav", "w") as f:
            f.write("save\n")
        os.makedirs(app)
        with open(app + "/stale", "w") as f:
            f.write("from an older copy\n")
        os.makedirs(work)
        with open(work + "/pending", "w") as f:
            f.write("v0.0.1\n")
        check(row() == ("", v, "install"), "BananaOS 0.7.0: %s to install (%s)" % (v, row()))
        o = run("install", "peel3ds")
        check(o.strip().endswith("DONE " + v), "install: " + o.strip().splitlines()[-1])
        check(version_file(app) == v, "VERSION says %s" % v)
        check(manifest(app) == tag, "runtime/peel-runtime.json says %s (what Peel's updater compares)" % tag)
        for e in ("library", "run-peel", "play.sh", "runtime/peel", "runtime/menutrim"):
            check(os.access(os.path.join(app, e), os.X_OK), e + " executable")
        check(not os.path.exists(app + "/stale"), "the older copy replaced, not merged into")
        check(not any(os.path.exists(app + s) for s in (".new", ".old")), "no .new or .old left")
        check(not os.path.exists(work + "/pending"), "the stale pending cleared")
        check(os.access(tile, os.X_OK), "the tile's script on the Apps shelf")
        with open(tile) as f:
            script = f.read()
        check("app=/data/store/apps/peel3ds\n" in script and "work=/data/peel/updates\n" in script
              and "exec ./library" in script, "the tile's script starts /data/store/apps/peel3ds/library")
        check("<path>./Peel 3DS.sh</path>" in gamelist() and "<image>./images/peel3ds-box.png</image>" in gamelist(),
              "its line in the shelf's gamelist.xml, with the box picture")
        check(os.path.isfile(picture), "the box picture in the shelf's images")
        check(not os.path.exists(tiles + "/media"), "nothing in the shelf's media folders (the Store can't remove them)")
        check(row() == (v, v, "installed"), "list: %s installed (%s)" % (v, row()))
        check(row("rgds") == (v, v, "installed"), "the RG DS is offered it too (%s)" % (row("rgds"),))

        # Peel's own update to a newer version: its update.py's switch, with a copy of this one renumbered (Peel's
        # updater takes nothing but store/apps/peel3ds from a release: no box.png)
        newer = "%s.%d" % (v.rsplit(".", 1)[0], int(v.rsplit(".", 1)[1]) + 1)
        spec = importlib.util.spec_from_file_location("peel_update", app + "/update.py")
        upd = importlib.util.module_from_spec(spec)
        spec.loader.exec_module(upd)

        def own_update(to):
            cand = os.path.join(work, "stage", "app")
            shutil.rmtree(os.path.dirname(cand), ignore_errors=True)
            shutil.copytree(app, cand, symlinks=True, ignore=shutil.ignore_patterns("box.png"))
            with open(cand + "/VERSION", "w") as f:
                f.write(to + "\n")
            with open(cand + "/runtime/peel-runtime.json") as f:
                m = json.load(f)
            m["release"] = "v" + to
            with open(cand + "/runtime/peel-runtime.json", "w") as f:
                json.dump(m, f)
            upd.switch(Path(app), Path(work), Path(cand))
            shutil.rmtree(os.path.dirname(cand))

        own_update(newer)
        check(os.path.exists(work + "/pending") and version_file(work + "/previous") == v,
              "Peel's update: pending, and %s kept as previous" % v)
        check(row() == (newer, v, "installed"), "list after Peel's update: %s installed, no update back to %s (%s)"
              % (newer, v, row()))
        o = run("update")
        check(version_file(app) == newer, "the Store's update all leaves Peel's newer version: " + o.strip())
        run("refresh")
        check("<image>./images/peel3ds-box.png</image>" in gamelist() and os.path.isfile(picture),
              "the line keeps its picture after Peel's update and a refresh")

        # the tile when the new version never drew a frame (pending still there): the copy before is put back
        rewired = script.replace("/data/", root + "/data/").replace("exec ./library", "exec cat VERSION")
        r = subprocess.run(["/bin/sh", "-c", rewired], stdout=subprocess.PIPE, stderr=subprocess.STDOUT, text=True)
        check(r.returncode == 0 and version_file(app) == v and not os.path.exists(work + "/pending"),
              "the tile's rollback puts %s back (%s)" % (v, r.stdout.strip()))
        check(row() == (v, v, "installed"), "list after the rollback: %s installed (%s)" % (v, row()))

        # a Store install with the installed version or a newer one does nothing (no Store rollback of Peel's update)
        own_update(newer)
        o = run("install", "peel3ds")
        check(o.strip().endswith("DONE " + newer) and version_file(app) == newer,
              "install with %s installed leaves it: %s" % (newer, o.strip().splitlines()[-1]))
        subprocess.run(["/bin/sh", "-c", rewired], stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL)
        check(version_file(app) == v, "(that update rolled back by the tile again)")

        # the Store's update over Peel's update to an older version that hasn't drawn a frame yet (its "pending"):
        # the update clears pending, so the next start keeps the Store's copy instead of rolling back
        own_update("0.0.1")
        check(row() == ("0.0.1", v, "update"), "list after Peel's switch to 0.0.1: update to %s (%s)" % (v, row()))
        o = run("update", "peel3ds")
        check(o.strip().endswith("DONE " + v) and not os.path.exists(work + "/pending"),
              "the Store's update over Peel's unfinished one clears pending: " + o.strip().splitlines()[-1])
        failed = sorted(os.listdir(work))
        r = subprocess.run(["/bin/sh", "-c", rewired], stdout=subprocess.PIPE, stderr=subprocess.STDOUT, text=True)
        check(r.returncode == 0 and version_file(app) == v and sorted(os.listdir(work)) == failed,
              "the next start keeps the Store's %s, no rollback (%s)" % (v, r.stdout.strip()))
        check(row() == (v, v, "installed"), "list: %s installed (%s)" % (v, row()))

        # remove: the app, its tile, its line and its picture go; the user's saves stay
        o = run("remove", "peel3ds")
        check(o.strip().endswith("DONE"), "remove: " + o.strip().splitlines()[-1])
        check(not os.path.exists(app), "the app gone")
        check(not os.path.exists(tile), "the tile gone")
        check("Peel 3DS.sh" not in gamelist(), "its line gone from the shelf's gamelist.xml")
        check(not os.path.exists(picture), "its picture gone")
        check(not os.path.exists(tiles + "/media") and not os.listdir(tiles + "/images"),
              "no artwork left in the shelf's folder")
        check(os.path.isfile(root + "/data/peel/save/game.sav"), "the user's /data/peel kept")
        check(row() == ("", v, "install"), "list: %s to install again (%s)" % (v, row()))
    finally:
        shutil.rmtree(t, ignore_errors=True)
    print("%d FAIL" % len(fails) if fails else "all ok")
    return 1 if fails else 0


if __name__ == "__main__":
    sys.exit(main())
