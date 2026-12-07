# TODO

WiiBrowser Lite is an experimental Homebrew Channel browser for the original Nintendo Wii and is **not yet cleared for public release**. This file consolidates all remaining tasks, verification gates, and unresolved provenance items.

## 1. TLS & HTTPS Support (Release Blocker)

- [ ] Identify and review a strong Wii entropy source. Do **not** adopt predictable clock/device-ID pseudo-entropy patches, weaken `CURLOPT_SSL_VERIFYPEER=1` / `CURLOPT_SSL_VERIFYHOST=2`, or downgrade HTTPS to HTTP.
- [ ] Build `libcurl` with a reviewed TLS backend for Wii (replacing the current HTTP-only Docker setup in `scripts/Dockerfile.wii` and `scripts/wii-deps.sh`).
- [ ] Verify end-to-end HTTPS requests using `HBC/cacert.pem` and confirm missing or invalid certificate bundles fail closed.

## 2. Build, Warnings & Reproducibility

- [ ] Complete a clean TLS-enabled Wii build and verify the generated ELF/DOL.
- [ ] Audit and clean up remaining compiler warnings from devkitPPC builds (`devkitPPC r50` / GCC 16.1.0, `libogc 3.1.0`, `libfat 2.1.0`, `FreeType 2.14.1`, `curl 8.23.0`).
- [ ] Retain reproducible release-build records under `build/` alongside test artifacts (exact clean-build command/log, SDK package inventory, linked library hashes, and output checksums).

## 3. Incomplete Application Features

- [ ] Implement asynchronous image reflow for unknown-size images in `src/html_parser/html.cpp` (currently unknown-size images reserve fixed placeholder layout space instead of reflowing after dimensions are decoded) and verify resulting page layout.
- [ ] Implement GameCube/PAD button-release mapping (`PAD_ButtonsUp`) for `g_inputState[i].up` in `src/core/input.cpp`.

## 4. Hardware & Runtime Verification (Release Blocker)

Neither `boot.dol` nor `boot.elf` has been run in Dolphin or on real Wii hardware yet.

- [ ] Run and validate `boot.dol` in Dolphin and on real Wii hardware.
- [ ] Test controller matrix: 0, 1, and 4 Wii Remotes; Classic Controller and GameCube (`PAD`-only) input; controller disconnects/hotplug; and no-IR operation.
- [ ] Test video modes and outputs: PAL50, PAL60, NTSC, 4:3, 16:9, composite, and component.
- [ ] Test storage and launch paths: SD-only, USB-only, dual SD+USB media, and alternate HBC install directories (`argv[0]` vs. `wiibrowser-lite` fallback).
- [ ] Test offline/blocked networking and exit paths (`HOME`, console `RESET`, and console `POWER`) while loading pages, downloading files, or displaying modal dialogs.

## 5. Storage & Data-Integrity Verification (Release Blocker)

Run these tests on disposable, backed-up FAT media only.

- [ ] Inject failed opens, short reads/writes, full media, media removal during operation, and console `RESET`/`POWER` during saves.
- [ ] Verify interrupted `.new`/`.bak` generation replacement and read-only recovery behavior.
- [ ] Verify real-media removal detection (`MountManager_Poll`/`MountManager_IsInserted`) and volume swapping/replacement to confirm dirty caches are never written to replacement media.

## 6. Soak & Memory Testing (Release Blocker)

- [ ] Run multi-hour soak sessions covering repeated forms, bookmarks, navigation, concurrent downloads, unusual glyphs/characters, and screenshots.
- [ ] Measure and record peak and retained MEM1 and MEM2 memory usage.

## 7. Licensing, Provenance & Distribution Review (Release Blocker)

This is an open review checklist, not a clearance of rights or legal advice. Existing per-file source notices remain controlling.

- [ ] Resolve the GPLv2-only vs. GPLv3-or-later license conflict across the codebase (WiiBrowser HTTP/parsing glue and imported `src/html_parser/tree.h` carry GPLv2-only notices; adapted GUI long-text and frame-image files carry GPLv3-or-later notices; root `LICENSE` is GPLv3). Do not silently relicense GPLv2-only files.
- [ ] Audit standalone provenance and redistribution rights for historical project art (PNGs) and PCM sound effects.
- [ ] Produce a final manifest of upstream revisions, authors, licenses, and local modifications for `libwiigui` and WiiXplorer/WiiMC-derived code.
- [ ] Preserve LGPL notices and source obligations for `src/ui/FreeTypeGX.*`.
- [ ] Capture exact linked `libogc` and `portlibs` package versions, licenses, corresponding source, and dependency notices from the final release SDK.
- [ ] Review Mozilla/curl trust-store provenance, notices, and update policy for `HBC/cacert.pem` (118 Mozilla CA roots from `https://curl.se/ca/cacert.pem`, source date `2026-10-20`, full-file SHA-256 recorded in `HBC/cacert.sha256`).

> **Note:** Calibri has already been replaced with unmodified DejaVu Sans 2.37 (`dejavu-fonts-ttf-2.37.zip`, archive SHA-256 `7576310b219e04159d35ff61dd4a4ec4cdba4f35c00e002a136f00e96a908b0a`; `font_regular.ttf`=`7da195a74c55bef988d0d48f9508bd5d849425c1770dba5d7bfc6ce9ed848954`, `font_bold.ttf`=`e6476c1b80502924294eed40894c5b18e06c181444ca953e5334262df9c27724`, `font_italic.ttf`=`4af75fa16ee6d3ad43e1ecec41862c24954af26a55c6bb1ebb27bd486a50f5f4`) with `assets/fonts/LICENSE-DejaVu.txt`, but font replacement alone does not clear the application for public distribution.

## 8. Public Release Gate

- [ ] Complete and archive evidence for all blockers above before approving a public release or publishing release artifacts.

## 9. Quarantined / Deferred Legacy Features (Not Planned for First Release)

These legacy components remain disabled in `src/core/config.h` or excluded from `Makefile`. Each requires a separate security, provenance, and license review if ever reconsidered:

- [ ] **Forwarder (`forwarder/`):** Rebuild and audit `app_booter.dol` provenance and verify fixed-RAM/USB bounds before ever un-quarantining.
- [ ] **MPlayer video playback (`external/mplayer/`, `external/mplayerwii/`):** Currently a no-op stub (`#undef MPLAYER`). Requires populating and cross-compiling `external/mplayer` into `libmplayerwii.a`, removing the stub, and auditing security/licensing if video playback is ever revived.
- [ ] **Other dormant legacy code:** Decide whether to permanently remove or independently audit/rebuild excluded components (`external/litehtml/`, `src/archive/`, `src/network/update.cpp`, `src/text/TextEditor.cpp`, `src/utils/giflib.c`, `src/utils/easybmp.cpp`, and disabled flags `WBL_ENABLE_UPDATER`, `WBL_ENABLE_ARCHIVES`, `WBL_ENABLE_UPLOADS`, `DOCWRITE`, `IFRAME`, `WIIFLOW`).
