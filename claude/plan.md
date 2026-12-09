# ELinks68k — port plan for 68k Mac OS 7.6.1

## Decisions (agreed)

| Area | Decision |
|---|---|
| Target OS | System 7.6.1, 68k |
| Baseline machine | Macintosh IIci: 68030 + 68882 FPU, Color QuickDraw (`-m68030 -m68881`) |
| Toolchain | Retro68 (GCC), **Apple Universal Interfaces 3.4** (Multiversal lacks Open Transport) |
| Build system | **CMake only.** Meson and autotools are removed. CMake builds both native Linux and the Retro68 Mac target |
| Networking | **Open Transport only** (no MacTCP) |
| TLS | **BearSSL**, new backend beside OpenSSL/GnuTLS, bundled CA store |
| Front end | Color character-grid window (QuickDraw, Monaco) **plus** Mac menu bar, mouse clicks, clipboard |
| Protocols | HTTP, HTTPS, `file:`, `about:`, `data:`, Gopher, Gemini |
| JavaScript | **QuickJS-ng, later milestone** (needs libdom/libcss etc.; no libcurl fetch initially) |
| Dropped | All scripting (Lua, Perl, Python, Ruby, Guile, SpiderMonkey/smjs), SMB, BitTorrent, FSP, finger, FTP, NNTP, curl, CGI, mailcap, interlink master/slave, sixel |

## Prerequisites

- Retro68 built for m68k **with Universal Interfaces 3.4** (from MPW 3.5 GM; user must supply, not redistributable).
- Test machine: emulator (68030 + FPU, System 7.6.1, Open Transport 1.1.2+) and/or a real IIci.
  Always quit via **Special > Shut Down** in the guest; never kill the emulator.
- BearSSL source (MIT) vendored or fetched by CMake.

## Architecture

Model the port on the DJGPP/DOS port (`src/osdep/dos/dos.c`), which already solves
the same problem: no fork, no tty, no POSIX select on real handles.

New `src/osdep/macos/`:

1. **Virtual fd layer** (`mac_read/write/close/pipe/select`, `CONFIG_OS_MACOS`)
   - fd table entries: OT endpoint, in-memory pipe, console input, console output, HFS file.
   - `mac_select()` is the integration point: it calls `WaitNextEvent` (with sleep
     derived from the ELinks timer), dispatches Mac events, then reports readiness of
     OT endpoints (`OTLook`/`OTCountDataBytes`, non-blocking/async mode) and pipes.
   - `src/main/select.c` gets a `CONFIG_OS_MACOS` branch next to the existing
     `CONFIG_OS_DOS` ones (lines ~36, 1323, 1368, 1471).
2. **Console window** (grid front end)
   - Output: ELinks writes ANSI/VT sequences to the terminal fd; an ANSI interpreter
     (like `ansi_write` in dos.c) updates a cell buffer; dirty cells redrawn with
     `DrawText` in Monaco 9, 256-colour via Color QuickDraw. Window resize → terminal
     resize callback (`handle_terminal_resize`).
   - Input: `keyDown`/`autoKey` → bytes/escape sequences pushed to the console-input
     fd; Command-key equivalents go to the menu bar.
   - Mouse: clicks translated to ELinks mouse events (`handle_mouse`, as dos.c does).
   - Menus: Apple (About), File (Open URL, Close, Quit), Edit (Copy/Paste via Scrap
     Manager → `src/osdep` clipboard hooks). Quit runs ELinks' normal shutdown.
   - Charset: Mac Roman as terminal charset (ELinks already has codepage tables).
3. **Networking** (`src/network/` on OT)
   - Thin BSD-ish shim: `socket/connect/send/recv/close` → OT TCP endpoints in
     non-blocking mode; errors mapped to errno values ELinks expects (EINPROGRESS etc.).
   - DNS: replace `start_thread` + `getaddrinfo` in `src/network/dns.c` with async
     `OTInetStringToAddress` on an internet services provider; result delivered through
     a virtual pipe so `dns.c`'s async reader path is reused.
   - IPv4 only.
4. **TLS** (`src/network/ssl/`)
   - Add `CONFIG_BEARSSL` backend: `br_ssl_client_context` + I/O callbacks on the
     virtual fd; hostname verification via BearSSL (keep `match-hostname.c` unused).
   - CA trust anchors: generated C file (`brssl ta`) from a pruned Mozilla bundle,
     optionally overridable by a file in the prefs folder.
   - Entropy: no `/dev/urandom` — seed from `TickCount`, `Microseconds`, mouse/key
     timing, OT timestamps (`os_seed_random`).
   - Used by HTTPS and Gemini. Expect slow handshakes; prefer ECDHE + AES-GCM/ChaCha
     suites and session resumption.
5. **Files and config**
   - Config dir: `System Folder:Preferences:ELinks:` via `FindFolder`, exposed as the
     confdir in `src/config/home.c` (no `HOME`/XDG lookup on Mac).
   - Retro68 libc maps POSIX file calls to HFS; verify `stat`, `mkdir`, `rename`,
     path separators (`:`) for `file:` URLs and downloads.
6. **Stubbed / disabled on Mac**: `fork`/`exec`/`start_thread` callers (external
   viewers, CGI, mailcap, `exec_thread` in terminal.c/kbd.c), signals, interlink,
   `getifaddrs`, terminal size ioctls.
7. **Memory**: `SIZE` resource preferred 8 MB / minimum 4 MB to start; tune cache
   size defaults down; check heap fragmentation on large pages. Code is one segment
   or Retro68 multi-segment as size requires.

## Milestones

Each milestone ends with a native Linux build passing the existing tests, plus the
stated Mac check.

### M0 — CMake replaces Meson and autotools (Linux only)
- Write top-level `CMakeLists.txt` + per-directory files mirroring the 84 `meson.build`
  files and the 90 `meson_options.txt` options (keep option names, `ELINKS_*` cache vars).
- Generate `config.h` equivalent (replace `config2.h.in` handling), `vernum`, gettext/po
  catalogs, docs/manpage targets, `test/` suite via CTest.
- Delete `meson.build`, `meson_options.txt`, `configure.ac`, `Makefile*`,
  `autogen.sh`, `build.sh`, `cross/`, and update `docker/`, `INSTALL`, `README.md`.
- Exit: Linux build with default options equals Meson build output (feature list in
  `about:` / `elinks --version`), warning-free, tests pass.

### M1 — Trimmed feature profile (Linux)
- CMake preset `macos-min`: only the agreed protocols, no JS, no scripting, no curl,
  no OpenSSL/GnuTLS, no interlink.
- Fix any code that does not compile/link with those options off.
- Exit: Linux binary in that profile browses HTTP, Gopher, `file:`, `about:`, `data:`.

### M2 — BearSSL backend (Linux)
- Implement and test BearSSL on Linux first (real sockets), HTTPS + Gemini.
- Exit: HTTPS and Gemini sites load with cert verification; bad-cert sites rejected.

### M3 — Retro68 toolchain + headless Mac build
- Retro68 toolchain file, `-m68030 -m68881`, Rez resources (`SIZE`, `vers`, `BNDL`,
  icons, `MENU`), `.APPL`/`.dsk` output via Retro68's `add_application`.
- `src/osdep/macos/` skeleton: virtual fd layer, stubs, confdir.
- Exit: application launches on System 7.6.1 and shows a window; quits cleanly.

### M4 — Console window
- ANSI interpreter, colour grid, keyboard, resize, menus, mouse, clipboard.
- Exit: `about:` pages, option manager, bookmarks, and `file:` browsing fully usable.

### M5 — Open Transport networking
- OT socket shim, async DNS, integration in `mac_select`.
- Exit: HTTP and Gopher pages load on the guest; downloads to HFS work.

### M6 — TLS on Mac
- BearSSL on the OT shim, Mac entropy, CA store in resources/prefs.
- Exit: HTTPS and Gemini work on a IIci-class guest; handshake time measured.

### M7 — Polish and release
- Memory/cache tuning, performance pass, docs (build + install), `.sit`/`.dsk` release.

### M8 — JavaScript (later)
- Port libdom/libcss/libparserutils/libwapcaplet/libhubbub + QuickJS-ng under CMake
  for Retro68; JS without libcurl fetch.
- Exit: simple DOM-scripted pages work within IIci memory.

## Risks / open items

- **Universal Interfaces availability** is a hard dependency for OT.
- BearSSL handshake speed on a 25 MHz 68030 (RSA-2048 verify, ECDHE) — measure in M2/M6.
- Modern pages and memory: ELinks DOM/document size on 8–16 MB machines.
- C++17 sources (`src/protocol/map.cpp`, `src/terminal/map.cpp`, `src/util/memcount.cpp`)
  need Retro68's libstdc++; consider replacing if code size is a problem.
- Upstream merges: build changes from upstream must be hand-ported to CMake.
- Retro68 libc gaps (e.g. `select`, `poll`, `sockets`, `mmap`, `getpwuid`, `locale`):
  inventory in M3.
