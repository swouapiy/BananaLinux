# EasyPSP and EasyCast: every PSP and Dreamcast game came straight back to the menu (0.8.0 Beta)

Owner report, RG DS Plus, 0.8.0 Beta: EasyPSP and EasyCast are installed from the Store and are what PSP and
Dreamcast games are meant to start in. Picking a game returns to the HOME menu at once: no emulator, no message.

**Status: cause found and fixed on the 0.8.0 Beta tree (`feat/0.8.0-beta-build-prep`, commit `e0168d29`); a
corrected candidate has been built from the fix and checked (§8); the handheld check is still to be made.** The
fix is on `fix/080-easy-launch`, a branch off `e0168d29`.

## 1. The cause

`systems.conf` starts those games with the launcher itself:

    [psp]       run = /usr/libexec/banana/run-easy easypsp %ROM%
    [dreamcast] run = /usr/libexec/banana/run-easy easycast %ROM%

The menu runs that line as it is (`execl("/bin/sh", "sh", "-c", cmd)`, `ui/src/main.cpp`), and in the Beta image
`/usr/libexec/banana/run-easy` has no executable bit:

    usr/libexec/banana/run-easy   -rw-r--r--      (every other launcher: -rwxr-xr-x)

So `sh` answers `Permission denied`, the child ends at once with status 126, and `runGame` only logs
`game ended after 0 s (status 126)` and brings the menu back. The launcher's own words went to
`banana/logs/banana-ui.log` (the menu's stderr), never to the screen. One launcher, one cause, both emulators: a
shared launcher regression, not two emulator problems.

Where the bit went: `run-easy` was added executable (`100755`) in `04cde0e1`, and merge `c6efaea5`
("Merge #320: PSP and Dreamcast in EasyPSP and EasyCast") recorded it as `100644`. Every branch carrying that
launcher has it as `100644`: `main`, `int/0.8.0-final`, `int/0.8.0-modern-full`,
`feat/0.8.0-beta-build-prep`. Nothing in the build restored it (the rootfs overlay is copied as the tree has it;
`post-build.sh` then only wrote `/etc/banana/board` and the build id; it now runs the check of §6).

The same merge left `/usr/libexec/banana/board` without its bit, and three things run it as a program:
`run-easy` (which handheld this is), `run-retroarch` (the joypad profile by board) and PortMaster's
`mod_BananaOS`. With it failing, `joypad_dir ""` gives `/usr/share/libretro/autoconfig`, so an RG DS Plus ran
every RetroArch game with the two-stick profile instead of `autoconfig-one-stick` (#438): a second, silent
consequence of the same bit.

## 2. What it was not

- **The kernel or the emulators' Mali module.** The Beta's kernel is `7.2.7-banana`, the same as 0.7.0's; the
  kernel config, the kernel patch series and the device trees are identical to `main` (the only change under
  `buildroot/board/rgds` is `post-image.sh`'s image assembly), and the defconfigs differ only in the ccache
  size. The failure happens before `run.py` runs, so no emulator code is involved.
- **The Store install layout.** `store/catalog.json` installs both with their own installer into
  `/data/banana/<id>` (`current`, `runtime/<version>/run.py`, `userdata`), which is what `run-easy` looks
  for; `store/test-banana.py`'s stand-in writes exactly that.
- **A default-emulator setting.** On the 0.8 trees there is no PSP/Dreamcast emulator picker: `pickRun` returns
  the system's own `run` line (no `pick` for either system), and Settings offers `core.<system>` rows only for
  the RetroArch systems. Nothing in `ui/src` names `easypsp` or `easycast`. The run line is what decides, and
  the card's own `banana/systems.conf` still merges over it (`systems-merge`).
- **The image's other launchers.** Only `run-easy` and `board` lack the bit among the programs a run line
  starts; `one-panel`, `kv-env`, `nds-unpack` and `save-put.sh` are sourced with `.` and rightly have none.

## 3. Evidence

- The Beta image itself: `output/rgds-plus/images/rootfs.squashfs` and all three Beta update packages
  (`0.8.0-beta-00f39b32`, `-8e94fdf7`, `-e0168d29`) hold `run-easy` and `board` as `-rw-r--r--`. The image's
  `/etc/banana/build` is `0.8.0-beta-e0168d29`, and its `run-easy` is byte-identical to the tree at `e0168d29`.
- On the host, the menu's own way of starting a game, with the launcher as the Beta ships it:

      $ sh -c ".../run-easy easypsp /g.iso"
      sh: line 1: .../run-easy: Permission denied
      status=126

  and with the bit back the launcher runs (on a PC it then refuses, as it should: "EasyPSP is for the RG DS Plus
  only (this handheld: unknown)").

## 4. The fix (`fix/080-easy-launch`, eight commits, one topic each)

1. **`d18be581` Launchers: run-easy and board keep their executable bit.** Mode only.
2. **`e068dbec` Launchers test: every program a run or pick line starts can be started.** The suite started
   `run-easy` with `sh`, which needs no bit, so the loss went unseen. It now checks the bit of every program a
   `run`/`pick` line starts, starts `run-easy` the way the menu does, and checks the helpers the launchers run
   as programs (`board`).
3. **`1594fd64` Menu: a game that cannot start says why, and the launcher's words are kept.** A run line whose
   program is missing or not executable is refused before anything is let go, with the reason on screen and in the
   log. The launcher's stdout and stderr go to `banana/logs/game.log` and from there into the menu's log when the
   game ends, as before; a game that ended within three seconds with a failing status shows the launcher's own
   first line.
4. **`3c2a5e87` Tools: a script that says why EasyPSP and EasyCast do not start, on the handheld.**
   `tools/easy-launch-diag.sh`.
5. **`e45199fe` Docs: this investigation.**
6. **`d34fd12b` Launchers test: a host's rm wrapper no longer decides what a launcher left behind.** See §5.
7. **`71ed8342` Tools: one check that every program the image ships can be started, in the tree and in the
   build.** `tools/check-launcher-exec.sh`, run by the launcher suite and by `post-build.sh`. See §6.
8. **`7c05f69f` Tools: the same check on what a build made: the image, the update package and the card image.**
   `tools/check-artifact-exec.sh`. See §6 and §8.

The build in §8 was made from `7c05f69f`; this document is kept current on top of it.

Nothing else changed: no kernel, driver or Mesa change, no Store catalog change, no settings or user configuration
touched, and the launchers' own behaviour is as it was.

## 5. The seven failures that were there before

The launcher suite failed seven checks from the start of this work, on a pristine checkout of `e0168d29` as well
(357 passed there; 361 passed and 7 failed once the four checks of `e068dbec` were in). They were not the
launchers: this host's `rm` is a trash bin wrapper that follows `HOME` and `XDG_DATA_HOME`, and `run-easy` exports
`HOME=/data/home`, where the wrapper cannot write its trash, so the installer's part file stayed; the wrapper also
took a symlink a launcher deliberately left alone. That reads as a launcher that left its installer or a stale
swapfile behind, and no launcher does.

`d34fd12b` puts a plain `rm` first on `PATH` for everything the suite's launchers run, so what is tested is the
launcher's own `rm` call and not the host's. No check was changed or weakened: 361 passed and 7 failed before, 368
passed and 0 failed after.

## 6. Keeping the bit

A file mode is the kind of thing a merge, a patch or a copy loses again without anyone noticing, so the rule is
held in one script, `tools/check-launcher-exec.sh`: a file under `usr/libexec/banana` or `usr/libexec/banana-noswap`
that starts with `#!` and that no shipped script sources is a program and must be **executable**; a helper that is
only sourced (`one-panel`, `kv-env`, `nds-unpack`, `save-put.sh`) needs no bit.
Every `run` and `pick` line in `systems.conf` starts a program under `usr/libexec/banana` (the two that do not,
`banana:bshare` and `banana:files`, are the menu's own pages and start no program), so this covers everything the
menu starts, and the other launchers and helpers beside them: 51 programs in the tree.

It runs in four places, so that no step between the tree and a handheld can drop a bit unnoticed:

- **The source tree**, in `system/tests/launchers-test.sh` (it also keeps the older check of every program a run
  or pick line names, and starts `run-easy` and `board` as programs).
- **The build**, at the end of `buildroot/board/rgds/post-build.sh`: on the finished target directory, before the
  image and the update package are made from it, and with `set -e` it fails the build naming the program. Against
  the Beta's own target tree it reads 8,291 files in about ten seconds and names `board` and `run-easy`.
  `system/tests/post-build-test.sh` covers it: a program without its bit fails the build and is named, with its
  bit the same target builds, a sourced helper needs none.
- **What a build made**, in `tools/check-artifact-exec.sh`: a `rootfs.squashfs`, the `rootfs.squashfs` inside an
  update package (checked against the package's own `sha256sums`, the ones the handheld's update reads before it
  writes anything), and the root slots of a card image (`.img` or `.img.gz`), or a whole images directory. The
  archive's own listing decides the modes, so an unpacker that drops them can neither fail a good image nor pass a
  bad one; a slot with no root filesystem in it (slot b of a new card) is reported as empty, not as a pass. It
  needs a 7-Zip that reads SquashFS (`7zz` or `7z`).
- **CI**: `system/tests/artifact-exec-test.sh` covers the artifact check against made-up artifacts and a 7-Zip
  stand-in (no SquashFS tools needed), and the image job runs `check-artifact-exec.sh` on `output/<board>/images`
  before it uploads anything.

## 7. Test evidence (host)

- `sh system/tests/launchers-test.sh`: **368 passed, 0 failed** (361 and 7 before the `rm` isolation).
- `sh system/tests/post-build-test.sh`: **14 passed, 0 failed**.
- `sh system/tests/artifact-exec-test.sh`: **33 passed, 0 failed**.
- `sh tools/check-launcher-exec.sh system/rootfs -v`: 51 programs, all executable.
- `make ui`: builds clean, no new warnings.
- `make test`: exit 0 (the UI headless suite, the randomizer test, `bshare` 67 + 23 passed, `fetch-test` 60
  passed, Activity's sync test). Two skips this host always has: `fetch-test` has no `7zz` in `PATH` (the 7z
  and RAR checks), and the Store test needs a patched `rocknixds-store` checkout (`ROCKNIXDS_STORE` unset).
- Not run here: the launcher suite as root (CI runs it with `sudo`; this host has no passwordless sudo), and the
  suites under dash (this host's `/bin/sh` is bash; `shellcheck -s dash -S warning` is clean on everything
  added).

## 8. The corrected candidate

Built from `fix/080-easy-launch` at `7c05f69f` with the release infrastructure (`make rgds-plus`, the shared
downloads and compiler cache), stamped the way the betas before it were stamped: `VERSION` held
`0.8.0-beta-7c05f69f` while it ran (so `post-image.sh` names the update package after it and `post-build.sh`
writes `/etc/banana/version` and `os-release`), `BANANA_BUILD_ID` with the same string is what
`/etc/banana/build` holds, and `VERSION` was put back afterwards. It is a new output tree
(`/home/tom/.local/state/banana/build-out/easy-080/rgds-plus`), so no other build tree was touched.

The artifacts, in `.../easy-080/rgds-plus/images/`:

| File | SHA-256 |
|---|---|
| `banana-rgds-plus-0.8.0-beta-7c05f69f.update.tar` | `37a30a1b081307261b2e23d65378e0bf0d69a2fdeae26bc3ba05452090a63e9a` |
| `banana-rgds-plus.img.gz` | `9fb1d5ecf380d7b147ae7af41e07821265139a8625b45f24dc5f497139ee1823` |
| `banana-rgds-plus.img` | `517b8431a38c7734245201197f0f419b1d13f21956fbaa9f35bfe04c1e471b66` |
| `rootfs.squashfs` | `fc44bc3e2f7aa4c98666cad3b339e242762ed6d77959edf73bf3c9638f928831` |

Checked on what was built, not on the tree:

- `sh tools/check-artifact-exec.sh .../images` ends 0: 51 programs, all executable, in the `rootfs.squashfs`, in
  the update package (whose own `sha256sums` match what it holds) and in slot a of both the card image and the
  `.img.gz`; slot b is empty, as a new card's is.
- Read back from the new root filesystem: `usr/libexec/banana/board -rwxr-xr-x`,
  `usr/libexec/banana/run-easy -rwxr-xr-x`.
- The build's own guard ran (`post-build.sh`) and passed: a launcher without its bit would have stopped the
  build before the image and the update package were made.
- The target tree is the Beta's in size: 9,355 files, 715 MB (the Beta's target: the same).

To apply it: copy the update package into `banana/updates/` on the card (the BANANA drive) and pick it in
Settings > System > Update. The update writes the other root slot, checks every file against the package's
`sha256sums`, reads the slot back before it switches, and the new slot starts on trial. A package is applied
whatever version the card has (only "check for updates" compares versions), so a card on the Beta can take this
one.

## 9. What still needs the handheld

The fix is a file mode in the image, so the Beta on the card cannot be corrected in place (the root is a read-only
squashfs). Either the update package above carries it, or, to check on the card today, the card's own
`banana/systems.conf` can start the same launcher through `sh` (it merges over the image's `run` line):

    [psp]
    run = sh /usr/libexec/banana/run-easy easypsp %ROM%
    [dreamcast]
    run = sh /usr/libexec/banana/run-easy easycast %ROM%

`tools/easy-launch-diag.sh` (run on the handheld over SSH) prints the build id, how PSP and Dreamcast are set to
start, what the card holds for the two emulators, and starts each system's first game through its own run line
with stdout, stderr and the exit status kept. "The game reached a playable state" is a handheld claim: it needs a
real PSP and a real Dreamcast game, and it has not been made yet.

## 10. Open points

- `main` (0.7.0) carries the same missing bits; they are on `fix/070-launcher-exec-bits` (mode only, two files),
  with the patch beside it. Nothing has been pushed or merged.
- The launcher suite is run by CI as root and under dash; this host has neither (no passwordless sudo, `/bin/sh`
  is bash), so the suite was run here as a user under bash.
- There is no default-emulator choice for PSP/Dreamcast on the 0.8 trees; if one is wanted, it is a feature, not
  a fix.
