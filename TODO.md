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

## 10. Optional Ideas & Findings from `matthargett/WiiBrowser-Lite` Fork

Reference analysis of `https://github.com/matthargett/WiiBrowser-Lite.git` branch `claude/wii-browser-lto-https-011CUwSJJsKnXN5EYQfrP5TN` (142 commits from `e18beb75` through `8f857ad5`). All items below are **optional** and do not add release blockers; any adopted item must still satisfy Sections 1–8 and project security/license constraints.

### TLS, mbedTLS & Dependency Packaging (Optional)

- [ ] **Minimal mbedTLS 3.6 LTS + TLS 1.3 PSA profile:** Consider evaluating a client-only mbedTLS 3.6 LTS profile (`MBEDTLS_PSA_CRYPTO_C` with `RSA-PSS`, `AES-GCM`/`MBEDTLS_AES_FEWER_TABLES`, `ChaCha20-Poly1305`, `P-256`/`P-384`/`X25519`, `SNI`, `ALPN`, `MBEDTLS_NET_C`/`MBEDTLS_FS_IO` disabled on Wii, and one-time `psa_crypto_init()` on startup) plus `MBEDTLS_PLATFORM_MS_TIME_ALT` (`mbedtls_ms_time()` backed by libogc `gettime()`/`ticks_to_millisecs()`, since devkitPPC newlib lacks `clock_gettime(CLOCK_MONOTONIC)`). Only usable once paired with a reviewed strong Wii entropy source (Section 1). Re-evaluate the fork's 4 KiB TLS record cap (`MBEDTLS_SSL_IN_CONTENT_LEN`/`OUT_CONTENT_LEN = 4096`, which can fail on TLS 1.3 servers sending larger records/certificate chains) and avoid re-enabling legacy `MD5`, `SHA1`, or static-RSA key exchange without review.
- [ ] **In-memory CA bundle option (`CURLOPT_CAINFO_BLOB`):** Consider embedding `HBC/cacert.pem` as a read-only asset and loading it via `CURLOPT_CAINFO_BLOB` (`CURL_BLOB_NOCOPY`) when filesystem access or `MBEDTLS_FS_IO` is unavailable. Trade-off: removes SD/USB read dependency at runtime, but requires rebuilding `boot.dol` to update CA roots; keep `HBC/cacert.sha256` verification and fail-closed behavior.
- [ ] **Discrete upstream-submittable third-party patch stacks:** If `curl` or a TLS backend requires local build patches (e.g., the fork's `vtls/mbedtls.c` guard gating `mbedtls_ssl_conf_tls13_enable_signal_new_session_tickets()` on `MBEDTLS_SSL_PROTO_TLS1_3`, or a header-based config override avoiding fragile nested `-DMBEDTLS_CONFIG_FILE` shell quoting), consider tracking them as idempotently applied `git format-patch` stacks alongside `scripts/wii-deps.sh`.

### Networking, HTTP & Dolphin/Wii IOS Runtime (Optional)

- [ ] **Enable HTTP compression (`CURLOPT_ACCEPT_ENCODING`):** Consider setting `CURLOPT_ACCEPT_ENCODING` to `""` in `src/network/httplib.cpp::ConfigureHttp()` (already built `--with-zlib` in `scripts/wii-deps.sh`) to reduce bandwidth and handle gzip-preferring CDNs while keeping `wbl::MaxDocument` bounds enforced on decompressed bytes in `receiveBody()`.
- [ ] **Cross-check Dolphin/IOS socket quirks against `libogc 3.1.0` during Section 4 testing:** The fork (linking legacy `libnetport.a` + `curl 8.16`) encountered Dolphin IOS_NET rejecting `IPPROTO_TCP` (`6`) on `net_socket()` and `setsockopt(TCP_NODELAY)`, broken `getsockname()` and `net_poll()` in `libnetport.a`, `IOS_O_NONBLOCK` (`0x04`) vs. newlib `O_NONBLOCK` (`0x4000`), BSD/IOS vs. newlib errno numbering (`EAGAIN` 35 vs. 11, `EINPROGRESS` 36 vs. 119, `EALREADY` 37 vs. 120, `EISCONN` 56 vs. 127), `SO_ERROR` returning `EINVAL` during async `connect()`, and c-ares DNS failures. Confirm our `libogc 3.1.0` POSIX socket devoptab + `curl 8.23.0` (`--disable-threaded-resolver`) handles these cleanly on Dolphin and real hardware, and only add targeted workarounds (such as `CURLOPT_OPENSOCKETFUNCTION` protocol `0`, `CURLOPT_TCP_NODELAY = 0L`, or specific curl configure flags) if actually reproduced.
- [ ] **Guard against overlapping TLS contexts on multi-hop redirects (if adopting mbedTLS):** The fork hit mbedTLS `-0x7100` (`MBEDTLS_ERR_SSL_BAD_INPUT_DATA`) across multi-hop HTTPS redirects (e.g., `wikipedia.org`) when `curl_easy_reset()` retained live pooled connections from prior hops, working around it via `CURLOPT_FORBID_REUSE = 1L`, per-hop `curl_easy_cleanup()`/`curl_easy_init()`, and visited-URL loop detection. Evaluate `CURLOPT_FORBID_REUSE` / `CURLOPT_MAXCONNECTS = 1L` if reproduced under a TLS-enabled build, while retaining our relative-`Location` support, HTTPS-to-HTTP downgrade prohibition, and POST redirect ban.
- [ ] **Actionable network & download diagnostics:** Consider adding structured error reporting (`NetDiag`/`NetErrStr()` in `src/network/networkop.*` and `GetLastDownloadError()` in `src/network/httplib.*`) so failed connections and page loads display failing stage, errno, curl error string, HTTP status, and effective URL in a scrollable `WindowPrompt` instead of the current bare `"Failed"` dialog (`src/ui/menu.cpp`), optionally with a bounded non-blocking reachability diagnostic (without hardcoding third-party probes such as `8.8.8.8:443` by default).
- [ ] **Modern lightweight User-Agent presets (or remove dead UI setting):** `src/network/httplib.cpp::ConfigureHttp()` currently hardcodes `"WiiBrowser-Lite/0.1"` while `Settings.UserAgent` / `AgentName[]` (`src/core/settings.h`, `src/ui/menu.cpp`) still expose unused 2012-era choices. Optionally wire `Settings.UserAgent` with modern lightweight mobile presets (e.g., generic Android Chrome or embedded WebKit strings that favor smaller mobile DOMs for 88 MiB Wii RAM without triggering `x-safari-*` deep-link loops) or remove the unused setting.

### UX, Parsing & Renderer Polish (Optional)

- [ ] **Prevent URL-like inputs from falling back to Google search:** In `src/ui/menu.cpp::MenuBrowse()`, first-attempt load failures currently fall back to `omniBox()` (Google search) even for direct URLs/domains (e.g., `wikipedia.org` when offline or when TLS fails). Consider adding a URL heuristic (`http(s)://` prefix or `.` without whitespace) so direct-site errors surface immediately instead of searching Google.
- [ ] **Avoid 1 ms `SetText()` polling churn during network resume:** In `src/ui/menu.cpp::MenuBrowse()`, move `staticTxt.SetText("Resuming connection...")` out of the wait loop and relax `usleep(1000)` to ~20–50 ms to avoid UI flicker and unnecessary CPU churn observed in Dolphin.
- [ ] **Case-insensitive `Content-Type` handling:** `src/html_parser/html_helpers.cpp::knownType()` uses case-sensitive `strcmp`/`strstr` while `src/network/httplib.cpp` copies `CURLINFO_CONTENT_TYPE` verbatim without lowercasing; consider lowercasing `output.type` and/or using `strcasecmp`/`strcasestr` per RFC 7231.
- [ ] **Drop unused `%define parse.error verbose` in `src/html_parser/css_syntax.y`:** Our build regenerates the CSS parser with modern `bison` (avoiding the fork's bison 1.35 `YYERROR_VERBOSE` out-of-bounds `yycheck` bug), but `yyerror()` discards error strings outside `#if YYDEBUG`. Removing `%define parse.error verbose` can trim `.rodata` and simplify syntax-error paths.

### Build System, LTO, Debug Tooling & CI (Optional)

- [ ] **Optional LTO release build & `WBL_DEBUG=1` debug mode:** Consider an opt-in `-Os -flto -fuse-linker-plugin -flto-partition=one` build profile (using `powerpc-eabi-gcc-ar`/`gcc-ranlib` for static archives and a bitcode verification check like `tests/lto_check.sh`) paired with a `WBL_DEBUG=1` (`-O0 -g3 -fno-lto`) toggle for accurate `addr2line` traces in Dolphin. Benchmark size/stability before adopting; if `-fno-exceptions`/`-fno-rtti` is ever evaluated, replace `throw` sites with explicit error returns rather than `abort()`.
- [ ] **Opt-in Dolphin OSReport / USB Gecko stdio redirection:** Consider gating `SYS_STDIO_Report(true)` (before and after `InitVideo()`) behind an explicit debug build flag so `stderr` diagnostics appear in Dolphin's OSReport UART and USB Gecko without spamming release builds or logging URLs/form inputs.
- [ ] **Standalone ELF/DOL validation & size breakdown script:** Consider adding a standalone check script (modeled on the fork's `scripts/verify-dol.sh`) to verify `elf32-powerpc` headers, MEM1/MEM2 entry point, non-empty `.text`/`.rodata`/`.data`, and report `powerpc-eabi-size` plus largest symbols (`powerpc-eabi-nm --size-sort`), and optionally embedding a reproducible `WBL_BUILD_ID` (git SHA, respecting `SOURCE_DATE_EPOCH`).
- [ ] **Pinned two-stage CI cross-build with dependency caching:** Optionally extend `.github/workflows/checks.yml` with a host-tests-first → Wii-cross-build job using our pinned `scripts/Dockerfile.wii` image digest and hash-keyed dependency caches (without unpinned `:latest` images or artifact publication).
- [ ] **Compare `external/libwiigui/` against maintained Wii homebrew forks:** Consider diffing `external/libwiigui/` against actively maintained forks such as USB Loader GX (`wiiudev/usbloadergx`) for modern devkitPPC/GCC warning fixes, memory fixes, and provenance documentation (helps Sections 2 and 7).

### Host Testing, Fuzzing & Coverage (Optional)

- [ ] **Real-world HTML/CSS fixtures & expanded ASan/UBSan tests:** Expand `tests/test_css.c` and `tests/test_safety.cpp` with modern/malformed CSS error-recovery traps (`calc()`, `linear-gradient()`, `:root`/custom properties, `@media`, attribute selectors, multi-selector refcount and 100-iteration freelist stress), HTML5 void-element/entity/unclosed-tag stress cases, and unit tests for HTTP header parsing, `Content-Type` classification, and redirect-policy enforcement.
- [ ] **Clang `libFuzzer` harnesses, `gcov`/`gcovr` coverage & stateful redirect testing:** Consider adding optional `libFuzzer` + ASan/UBSan targets (`fuzz_css_parse`, `fuzz_html_parse`, HTTP header/URL/redirect fuzzers), `gcov`/`gcovr` branch-coverage targets in `tests/Makefile`, and mock-HTTP-server / property-based redirect-chain tests (addressing the stateful network fuzzing gaps noted in the fork's `tests/FUZZING_GAPS.md`).

### Long-Term / Exploratory Architecture (Optional, Not for First Release)

- [ ] **JavaScript engine exploration (QuickJS-ng "MicroQuickJS"):** The fork adds a MIT-licensed `quickjs-ng` wrapper (`include/wbl/js_engine.h`, `src/wbl/js_engine.c`, ~200 KiB code without BigInt/Atomics, capped heap/GC/stack), currently exercised only in host tests/fuzzers and not wired to HTML rendering or a DOM. Any future integration would require a bounded DOM layer, execution-time/interrupt guards against infinite loops, sandboxing, and a security/license review.
- [ ] **Cross-platform build abstraction (`include/wbl/platform.h`, `platform/*/build.mk`):** The fork sketches compile-time capability flags and RAM budgets for Wii, NDS (partial `build.mk`, no `src/` port), DSi (stub), Mac Plus (stub), and Host; only consider if multi-console support becomes an explicit project goal.

> **Fork items explicitly not to adopt:**
> - Predictable `gettime()`-loop entropy in `src/wbl/mbedtls_hooks.c::mbedtls_hardware_poll()` (violates Section 1).
> - `CURLOPT_SSL_VERIFYHOST = 1L` in `src/network/httplib.cpp` (invalid in modern libcurl; must remain `2L`) and the `CURLOPT_SSL_VERIFYPEER = 0L` fallback in `src/network/transfer.cpp` (must fail closed).
> - Font files in `fonts/` (all three remain Calibri; keep unmodified DejaVu Sans 2.37 + `assets/fonts/LICENSE-DejaVu.txt`).
> - `src/network/socket_wrappers.c` verbatim (its global `close()` unconditionally calls `net_close()`, breaking non-socket file descriptors, and `connected_fds[]` is not thread-safe) and `CURLOPT_RESOLVE`'s `www.` same-IP assumption / debug-log scraping.
> - Replacing C++ `throw` with `abort()` in `Uri.cpp`/`tree.h` (crashes on malformed web input) and unpinned `devkitpro/devkitppc:latest` CI container usage.
>
> **Fork fixes already addressed or superseded in this repository:** iterative destructors and value-initialization in `src/core/liste.cpp`; bounded `omniBox()`, `receiveBody()`, `receiveHeader()`, and `3xx` header isolation; `CURLOPT_XFERINFOFUNCTION` and `CURLINFO_*_T` migration; removal of Lua, pre-built `libs/wii/*.a`, and `htmlcommentbox.com` bug reporting; `FreeTypeGX` `fontSystem[0..MAX_FONT_SIZE]` initialization and const-correct `getOffset()`; `GuiText`/`GuiLongText`/`GuiDownloadManager`/`TextPointer` init, NULL-guard, virtual destructor, `SetState` override, and array-delete fixes; recursive-mutex `HaltGui()` (`GuiScopedLock`) and non-cycling `NetworkThread`; `pngu.h` deduplication; and `mxml` v4 opaque API usage.
