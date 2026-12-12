# ELinks68k — port plan for 68k Mac OS 7.6.1

## Decisions (agreed)

| Area | Decision |
|---|---|
| Target OS | System 7.6.1, 68k |
| Baseline machine | Macintosh IIci (68030 + 68882) and Quadra 650 (68040), both with FPU, Color QuickDraw; one binary built with `-m68030 -m68881` (Retro68's `m68020` FPU multilib) |
| Memory partition | `SIZE`: 16 MB preferred, 8 MB minimum |
| Toolchain | Retro68 (GCC), **Apple Universal Interfaces 3.4** (Multiversal lacks Open Transport) |
| Build system | **CMake only.** Meson and autotools are removed. CMake builds both native Linux and the Retro68 Mac target |
| Networking | **Open Transport only** (no MacTCP) |
| TLS | **BearSSL** (vendored), new backend beside OpenSSL/GnuTLS, built-in Mozilla roots; TLS 1.2 max; Gemini certificates not checked |
| Front end | Color character-grid window (QuickDraw, Monaco) **plus** Mac menu bar, mouse clicks, clipboard |
| Protocols | HTTP, HTTPS, `file:`, `about:`, `data:`, Gopher, Gemini |
| JavaScript | **QuickJS-ng, later milestone** (needs libdom/libcss etc.; no libcurl fetch initially) |
| Dropped | All scripting (Lua, Perl, Python, Ruby, Guile, SpiderMonkey/smjs), SMB, BitTorrent, FSP, finger, FTP, NNTP, curl, CGI, mailcap, interlink master/slave, sixel |

## Prerequisites

- Retro68 built for m68k **with Universal Interfaces 3.4** (from MPW 3.5 GM; user must supply, not redistributable).
  - Prebuilt (fastest): `retro68-m68k-64893d42a-linux-x86_64.tar.7z` in the user's
    `nerdistmonk/GCC-Lite` repo (see its `retro68.md`). Unpack, then
    `toolchain/universal-setup/install-universal.sh <devkit HFS image>`; set `RETRO68` to
    the unpacked `toolchain`. It has no Apple files and builds nothing until that is run.
  - Built here (Dec 2026, upstream 64893d42a): `git clone --depth 1` + `git submodule update
    --init --depth 1`; Universal Interfaces copied from the decoded MPW image into
    `InterfacesAndLibraries/` with the copy loop of `install-universal-interfaces.sh`
    (`hcopy -r`, `-m` for SharedLibraries); `apt-get install libmpfr-dev libmpc-dev texinfo
    libboost-{dev,wave-dev,filesystem-dev,thread-dev,regex-dev,program-options-dev,test-dev}`;
    then `../Retro68/build-toolchain.bash --no-ppc --universal --clean-after-build --ninja`
    (about 2 h on 2 cores). Toolchain in `Retro68-build/toolchain`.
  - The Mac sources do not compile against Multiversal (`Folders.h`,
    `gestaltAppleEventsPresent`); the Universal Interfaces must be in place before building.
    `--skip-thirdparty` only skips GCC when `binutils-build` and `gcc-build` still exist;
    after `--clean-after-build` it silently rebuilds everything.
  - Dec 12 2026 upload `devkit.bz2`: a 1.5 GB plain HFS disk ("Devkit", no NDIF decoding)
    with `:MPW-GM:MPW-GM:Interfaces&Libraries:` (Universal Interfaces 3.4). Copy it with the
    loop of `install-universal-interfaces.sh` after `hmount`, skipping `ConvertDiskImage`.
  - Adding `--disable-libstdcxx-pch` to `target_configargs` in a local copy of
    `build-toolchain.bash` avoids the precompiled headers below (build dir peaked at 3.3 GB).
  - Disk: libstdc++ builds about 530 MB of precompiled headers per multilib (five of
    them) that are never installed. With little free disk, set `pch_build =` in each
    `gcc-build/m68k-apple-macos/**/libstdc++-v3/include/Makefile` once configured and
    delete the `*.gch` already built.
  - Use upstream `autc04/Retro68` (active, GCC 16.1.0 as of Dec 2026). None of its forks
    is ahead in any useful way (checked Dec 2026). Upstream has `install-universal-interfaces.sh`.
  - Supplied: `mpw-gm.img_0.bin` is MacBinary NDIF with ADC-compressed chunks; decode it to
    raw HFS first (hfsutils cannot read it directly). It contains Universal Interfaces 3.4:
    `OpenTransport.h`, `OpenTptInternet.h`, `MacTCP.h`, plus 68k `OpenTransport.o`,
    `OpenTptInet.o` and `OpenTransportApp.o`.
- Test machine: emulator (68030 + FPU, System 7.6.1, Open Transport 1.1.2+) (Basilisk68k; there is no real Mac).
  Always quit via **Special > Shut Down** in the guest; never kill the emulator.
  - Supplied: `IICI.rom` (512 KB) and `Q650.rom` (1 MB, Quadra 650) ROMs, and a 1.5 GB
    bootable Mac OS 7.6.1 disk (`system7c`) with Open Transport, TCP/IP and CFM-68K installed.
  - Dec 12 2026 upload `SYSTEM7.bz2`: a 512 MB disk (volume "untitled", same software).
    Its Special menu is shorter: run the scripts with `SHUTY=391`.
- Native tests need `-DELINKS_TEST=ON` (off in the presets); `ctest --test-dir build-macos-min`.
- BearSSL source (MIT) vendored in `third_party/bearssl/` (upstream master 7bea48e,
  2026-04-06, via the `status-im/BearSSL` mirror; bearssl.org does not resolve here).
- Linux build of the default options needs NetSurf libcss/libdom (+ libwapcaplet,
  libparserutils, libhubbub), which Ubuntu does not package; build them from source
  (github.com/netsurf-browser) or configure with `-DELINKS_LIBCSS=OFF`.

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
   - CA trust anchors: generated C file (`brssl ta`) from the full Mozilla bundle
     (113 roots, about 55 KB; pruning not worth the breakage), overridable by a PEM
     file named in `connection.ssl.trusted_ca_file` (prefs folder on the Mac).
   - Gemini: no certificate checking (user decision).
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
7. **Memory**: `SIZE` resource preferred 16 MB / minimum 8 MB; tune cache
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

Status: done.
- Layout: `CMakeLists.txt`, `cmake/ElinksOptions.cmake` (options: Meson name upper-cased,
  `-`→`_`, `ELINKS_` prefix; `docdir` → `CMAKE_INSTALL_DOCDIR`),
  `cmake/ElinksHelpers.cmake`, `ElinksSystemChecks`, `ElinksDependencies`,
  `ElinksFunctionChecks`; per-directory `CMakeLists.txt` add sources with
  `target_sources(elinks …)`. `config2.h.in` now uses `#cmakedefine`.
- Verified against Meson (reference worktree) for default, near-maximal, minimal, JS
  (mujs + external gettext + libevent) and static option sets: identical `config.h`,
  source lists, `NEEDED` libraries, feature lists and test results; default install
  tree identical including docs and `.mo` files.
- Warning fixes needed for "warning-free in every config": `vernum.c` (`-Wdate-time`),
  `download.c` (unused label), `options.c` (const), `kbd.c`/`sixel2.cpp` (unused),
  test programs get the same `-Wno-address`/`-fno-strict-aliasing` as `elinks`.
- Bugs found and fixed: libev + memcount did not compile (`select.c` guard);
  `withdebug` did not link (`protocol/map.cpp` include order); mujs `URLSearchParams`
  wrote into the engine's string (`qs_parse` on a `const` buffer, confirmed in gdb).
- Remaining non-code warnings: doxygen messages, and glibc's static-NSS linker notes in
  `ELINKS_STATIC` builds (same under Meson).
- Windows/DOS build infrastructure (`cross/`, `docker/win*`, `docker/djgpp`,
  `contrib/win32`, `doc/tools/elinks_{wine,dos}.py`) deleted; `src/osdep/{dos,win32}`
  sources kept. Docs cannot be built when cross-compiling (Mac build uses `ELINKS_DOC=OFF`).

### M1 — Trimmed feature profile (Linux)
- Feature list lives in one cache file, `cmake/profiles/macos.cmake`, loaded by the Linux
  `macos-min` preset (`CMakePresets.json`) now and by the Retro68 preset in M3, so the
  two cannot drift.
- Agreed profile (every other `ELINKS_*` feature option OFF):
  - ON: `BEARSSL` (from M2), `DATA`, `GOPHER`, `GEMINI`, `CSS` (built-in engine), `COOKIES`, `BOOKMARKS`,
    `GLOBHIST`, `FORMHIST`, `MARKS`, `MOUSE`, `UTF_8`, `256_COLORS`, `URI_REWRITE`,
    `SMALL`, `ZLIB`.
  - OFF: `LIBCSS` (NetSurf libs deferred to M8), `LIBCURL`, `SFTP`, `FTP`, `BITTORRENT`,
    `OPENSSL`, `GNUTLS`, `MAILCAP`, `MIMETYPES`, `GPM`, `IPV6`, `IDN`, `TRE`, `XBEL`,
    `NLS`, `BACKTRACE`, `LEDS`, `CODEPOINT`, `TERMINFO`, `DOC`, `TEST_JS`, all JS and
    scripting.
  - `file:` and `about:` are always built in. Gemini needs TLS (`need_ssl`), so it
    compiles here but is exercised from M2.
- Fix any code that does not compile/link with those options off.
- Exit: Linux binary in that profile browses HTTP, Gopher, `file:`, `about:`, `data:`;
  build warning-free (including an ASan/UBSan build); tests pass; clean ASan/UBSan run
  over those protocols.

Status: done (not yet committed).
- `ELINKS_PROFILE=macos` loads `cmake/profiles/macos.cmake` ahead of the defaults;
  `CMakePresets.json` preset `macos-min` sets it (binary dir `build-macos-min/`).
- New option `ELINKS_INTERLINK` (default ON, so other builds are unchanged): interlink was
  previously forced on whenever `sys/un.h` exists. The profile sets it OFF.
- `CONFIG_SCRIPTING` stays defined: it is only the hook framework, with no languages.
- Compiled and linked with the profile off-set without source changes. Binary links only
  libz, libstdc++, libm, libc. 4/4 tests pass (normal and ASan/UBSan builds).
- Checked under ASan/UBSan: HTTP (pages, tables, forms, gzip), Gopher menus and text,
  `file:` files and directories, `about:`, `data:` (plain and base64); interactive
  session in tmux (links, form submit, Go to URL, quit dialog) exits 0 with no
  reports; all 172 HTML files under `test/` dump cleanly. FTP correctly unsupported.
- UBSan bugs fixed in `document/html/renderer.c` (present in every build):
  `put_chars` computed `&part->document->tags` with no document (table width pass);
  `line_break` called `memset(NULL, 0, 0)` before any line buffer existed.
- Default build re-checked: interlink still on, warning-free, 7/7 tests pass.
- Gopher text files (type 0) now stop at the line with a dot by itself (RFC 1436), as
  directories already did; partial lines wait for more data, and a bare final `.` before
  close is dropped. `..` lines are left as sent (many servers do not dot-stuff). Checked
  under ASan with CRLF, LF, no terminator, bare dot, terminator split across reads with
  trailing junk, leading dots, and a 300 KB file (byte-identical).
- `-O2` builds (profile and default) are warning-free too. Fixed: `bfu/inpfield.c`
  (`-Wdangling-pointer`, static pointer to a caller's local, now compared as
  `uintptr_t`), `intl/gettext/localealias.c` (`-Wuse-after-free`: rebased map pointers
  with the freed pool after `realloc`; now malloc + copy + rebase + free, checked in
  gdb with the system `locale.alias`), `cookies/parsetst.c` (unchecked `fgets`).
- `mailcap-cache` test leaked its handlers under LeakSanitizer (default config); fixed.
- Default config under ASan reports a 29-byte leak in libp11-kit's own constructor
  (pulled in via libcurl/GnuTLS); system library, not ELinks. The profile does not
  link it.

### M2 — BearSSL backend (Linux)
- Implement and test BearSSL on Linux first (real sockets), HTTPS + Gemini.
- Exit: HTTPS and Gemini sites load with cert verification; bad-cert sites rejected.

Status: done (not yet committed).
- BearSSL vendored in `third_party/bearssl/` (see `ELINKS-VENDOR.txt`), built as a static
  library by its own `CMakeLists.txt`; warning-free with `-Wall -Wextra` at `-O0`/`-O2`.
- `ELINKS_BEARSSL` (default OFF; configure fails if combined with OpenSSL or GnuTLS);
  the `macos` profile turns it on. `CONFIG_SSL` is set for any of the three backends.
- Trust anchors: `src/network/ssl/bearssl-ta.c`, generated by `contrib/mk-bearssl-ta.sh`
  (builds `brssl` from the vendored source) from curl's Mozilla extract as of
  2026-12-09 (bagder/ca-bundle mirror; curl.se does not resolve here). 113 roots.
- Backend (`network/ssl/ssl.c`, `network/ssl/socket.c`):
  - Options: `cert_verify` (default on), `https_by_default`, `trusted_ca_file` (PEM
    file replaces the built-in roots; unreadable file = nothing trusted). No client
    certificates.
  - SNI and the name check both use the DNS (A-label) host. IP-literal hosts fail when
    verifying (BearSSL matches only DNS names); fine with `cert_verify` off.
  - `cert_verify` off and Gemini use a validator that only decodes the server key.
  - Non-blocking record pump; handshake waits for readability or writability.
    `ssl_write` returns 0 while records are unsent and reports the bytes once they
    are; `ssl_read` treats close_notify and a bare TCP close as end of data.
  - `network/socket.c`: after `read_select` delivers data, plaintext still held by
    BearSSL is delivered at once if the reader still waits (guarded by the
    socket weak-ref list); OpenSSL/GnuTLS paths unchanged.
  - `random_nonce`: HMAC-DRBG seeded from BearSSL's system seeder.
- Tested under ASan/UBSan against local Python servers with a test CA:
  - accepted: RSA and ECDSA chains; with `cert_verify` off also self-signed, expired
    and IP-literal. Rejected with the expected BearSSL error (checked in gdb): wrong
    name (56), expired and not-yet-valid (54), self-signed and unknown CA (62),
    IP literal, missing CA file.
  - 10 MB download byte-identical; 20 MB multipart upload received intact. Both again
    with a throwaway stress build (reads capped at 100 bytes, every other record write
    forced to would-block, including the handshake): identical, no reports.
  - Gemini: self-signed, wrong name, expired, IP literal and a 20000-line page.
  - This sandbox intercepts TLS with its own mkcert CA: rejected with the built-in roots,
    accepted when `trusted_ca_file` is the system bundle (github.com, 710 lines).
- Regression: profile, default (OpenSSL), GnuTLS, and default-with-BearSSL builds at
  `-O0` and `-O2` are warning-free and pass their tests; docs build.
- Not done here: session resumption and Mac entropy/time (M6). A certificate failure is
  retried `connection.retries` times, as with the other backends.

### M3 — Retro68 toolchain + headless Mac build
- Retro68 toolchain file, `-m68030 -m68881`, Rez resources (`SIZE`, `vers`, `BNDL`,
  icons, `MENU`), `.APPL`/`.dsk` output via Retro68's `add_application`.
- `src/osdep/macos/` skeleton: virtual fd layer, stubs, confdir.
- Exit: application launches on System 7.6.1 and shows a window; quits cleanly.

Status: done.
- CMake: `CMAKE_SYSTEM_NAME` Retro68 sets `CONFIG_OS_MACOS`, `-m68030 -m68881`, Retro68's
  `add_application` (creator `ELNK`), resources from `src/osdep/macos/elinks.r.in`
  (`SIZE` 16/8 MB, high-level-event aware; `vers`; `MBAR`/`MENU` Apple, File, Edit; About
  `ALRT`). Preset `macos-68k` (needs `RETRO68`; MinSizeRel; `build-macos-68k/`).
  pkg-config is pointed at the toolchain so host libraries cannot leak in. CMake
  cannot read sizes from Retro68's linked test programs: `CMAKE_SIZEOF_VOID_P` is set
  to 4 and the type-size checks compile static libraries. `fork`/`kill` are Retro68
  stubs and are forced off. Tests and docs cannot be built for the Mac.
- Icons: `BNDL`, `FREF` and owner resource `ELNK` in `elinks.r.in`; `ICN#`, `ics#`,
  `icl4`, `ics4`, `icl8`, `ics8` in `src/osdep/macos/icons.r`, generated by
  `contrib/mk-mac-icons.py` (pixel art: a System 7 window holding a chain, after the
  public-domain Links icon in `contrib/LinksOS2Icon.zip`; `--preview` renders it).
  Retro68 writes Finder flags 0, so `set-bundle-bit.py` (Python 3, run after
  `add_application`) sets hasBundle in `elinks.bin`'s MacBinary header and its CRC;
  `elinks.dsk`/`.APPL` stay without it. Checked in the Finder in black and white, 16 and
  256 colours, large and small icons.
- zlib 1.4 vendored in `third_party/zlib/` (Mac only; Linux uses the system zlib).
- `src/osdep/macos/`: Mac files include Toolbox headers, `macos.c` ELinks headers, joined
  by `macintern.h` (plain C):
  - `include/`: `sys/socket.h`, `netinet/in.h`, `arpa/inet.h`, `netdb.h`, `dirent.h`,
    `utime.h` (newlib lacks them); first on the include path, so the header checks
    find them and shared code is unchanged.
  - `vfd.c`, `files.c`, `sys.c` replace every symbol of Retro68's `syscalls.o`
    (`_open_r`, `_read_r`, ... `_exit`), so newlib's stdio goes through them too.
    Descriptors: 0 console in, 1-2 console out (dropped until M4), pipes, files.
    `select()` handles Mac events while it waits.
  - Files: POSIX paths `/Volume/Folder/file` <-> HFS `Volume:Folder:file` (HFS `/` is POSIX
    `:`); relative paths against an own cwd (initially the app folder); `/` lists the
    volumes; full HFS paths up to 255 bytes. stat, open (O_CREAT/EXCL/TRUNC/APPEND),
    mkdir, rmdir, unlink, rename (replaces the target; FSSpec calls, since `HRename`
    rejects a plain new name with a full old path, bdNamErr), utime, access, chdir,
    getcwd, opendir/readdir. New files are `TEXT`/`ttxt`. Mac errors mapped to errno.
  - `net.c`: socket calls fail (`ENETDOWN`) until M5; `inet_aton/addr/ntoa/pton/ntop`
    complete.
  - `app.c`: Toolbox start-up, menus, required Apple events (Quit from the Finder's Shut
    Down), window sized for 80x25 Monaco 9 (measured in the window's own port;
    measuring in the Window Manager port changed every application's menu font),
    About alert, desk accessories, close box and File > Quit set `program.terminate`.
  - Config dir: `ELINKS_CONFDIR` = `System Folder:Preferences:ELinks` (FindFolder).
- Shared code: `termios` use made conditional on `HAVE_TERMIOS_H` (kbd.c, itrm.h,
  osdep.c/h); `osdep.c` Mac branches (pipes, `start_thread` as DOS, own init and terminal
  size); `found_dns()` used `AF_INET6` without `CONFIG_IPV6`; `charsets.c` label only used
  with iconv; ctype calls on `char` cast to `unsigned char` (newlib warns; signed char
  is undefined behaviour) in conv.h, uri.c, color.c, document.h, task.c, bfu/text.c.
- Build: warning-free, 1.2 MB application (MinSizeRel).
- Checked on Basilisk68k (IIci ROM, System 7.6.1, `claude/mac/run-mac.sh` +
  `mac-shutdown.sh`): launches from Startup Items and shows its window; Apple menu
  (About, desk accessories), About alert, File > Quit, close box and the Finder's Shut
  Down with ELinks running all quit cleanly; `Preferences:ELinks` is created and
  `bookmarks` is saved through the secure-save rename. Found and fixed on the way:
  `fdopen()` failing (descriptors now keep their access mode for `F_GETFL`) and the
  `HRename` error above, both shown by a temporary log written with raw File Manager
  calls.
- Linux: profile, default, GnuTLS builds at `-O0`/`-O2` warning-free, tests pass; the
  terminal settings are restored on exit.
- Notes for later: `malloc` is one `NewPtr` per block (Retro68); expect heap
  fragmentation (M7). Retro68's Rez turns `\n` into LF; Mac text needs `\r`.

### M4 — Console window
- ANSI interpreter, colour grid, keyboard, resize, menus, mouse, clipboard.
- Exit: `about:` pages, option manager, bookmarks, and `file:` browsing fully usable.

Status: done (not yet committed).
- `src/osdep/macos/console.c` (Toolbox side, `console.h` for `app.c`): the window is a grid
  of cells in Monaco 9, sized from the font in the window's own port; starts at 80x25,
  minimum 20x5. ELinks' output on descriptors 1-2 goes through `mac_console_output()`:
  a VT100/ECMA-48 interpreter (CUP, cursor moves, ED, EL, SGR incl. `38;5`/`48;5`, bold,
  italic, underline, strike, reverse; `ESC ( 0`/`ESC ) 0` with SO/SI for line drawing;
  DECSC/DECRC; delayed wrap; private modes and OSC titles ignored). Dirty rows are redrawn
  in runs of equal rendition after each write; edge cells also paint the margins. Line
  graphics are drawn with QuickDraw lines; bold is overstruck (QuickDraw's bold is wider
  than a cell). Colours are ELinks' own palettes (`get_term_color16/256`, passed in by
  `init_osdep`); on a 1-bit screen each cell becomes black/white by luminance.
- Input is fed back as the terminal sequences `terminal/kbd.c` already decodes: keys by
  Mac key code (arrows, Home/End/PgUp/PgDn, forward delete, Help as Insert, F1-F12, Delete
  as backspace, keypad Enter); Option characters arrive as Mac Roman bytes. Mouse: SGR
  1006 (`ESC [ < b;x;y M/m`), drags polled while the button is down, Control-click is
  the right button (link menu). `handle_mouse()` etc. only switch reporting on and off.
- Resize: grow box and zoom box; the window snaps to whole cells and the resize callback
  runs from a 0 ms timer (`mac_terminal_resized()` + `mac_app_wake()`, which makes
  `select()` return so the main loop runs it).
- Clipboard: Edit > Copy sends Ctrl-Insert (ELinks' copy-clipboard), Edit > Paste
  sends the TEXT scrap as a bracketed paste. `set_clipboard_text()` also writes the scrap
  and `get_clipboard_text()` reads it first (osdep.c), so ELinks' own Ctrl-V and the
  Mac menu agree. CR <-> LF converted. Edit menu: Copy/Paste for the ELinks window,
  everything for desk accessories.
- Terminal defaults on the Mac (`config/options.inc`): `TERM=macos` (set in
  `init_osdep`), type 1 (VT100 frames) and colours 3 (256); other platforms unchanged.
  The "System" charset is Macintosh (`intl/charsets.c`; newlib's `nl_langinfo` says
  ASCII).
- Bugs found and fixed:
  - `document/html/renderer.c` `set_hline()` (all platforms, unibyte terminal charsets):
    `schar->data = *chars` sign-extended frame characters, so `<hr>` (BORDER_DHLINE 0xCD)
    skipped the frame table and went out raw (VT100: 0xCD inside SO/SI). Confirmed in gdb
    on Linux (`data=4294967245`); now `qqq…`.
  - `osdep/macos/files.c`: `opendir()` of a full path kept `ioVRefNum` 0, so `readdir()`
    listed the default volume's root instead of the folder. The volume now comes from
    `FSMakeFSSpec`.
  - `bfu/msgbox.c`: `-fsanitize=undefined` at `-O1` warned "null format string" (UBSan's
    nonnull check gives fortify a NULL path); `msg_text_do()` now returns NULL for a NULL
    format.
- Checked on Basilisk68k, IIci (1-bit and 256 colours) and Quadra 650 (`modelid 30`,
  colour): welcome dialog, Go to URL, `about:`, `file:///untitled/` and folders (Mac Roman
  names), link clicks, Page Down, ELinks menus by mouse and arrows, Setup > Terminal
  options, option manager, add bookmark and bookmark manager, Option-e e / Option-u o
  give é ö, Control-click link menu, grow and zoom, Edit > Copy/Paste and Cmd-C/Cmd-V,
  clipboard both ways with SimpleText, ELinks' quit dialog, File > Quit; every run shut
  down from the Special menu.
- Emulator notes: Basilisk68k swaps Option and Command by default (`swap_opt_cmd`), so
  under xdotool Alt is Command and Super is Option. The guest's colour depth is set in
  Monitors and kept in PRAM (`displaycolordepth` did not change it). The test disk gives
  focus to the window under the pointer (focus follows the mouse): park the pointer over
  the ELinks window before sending keys, or they go to whatever window is under it.
- Linux: profile at `-O0` and `-O2` and an ASan/UBSan (`-O1`) build are warning-free,
  5/5 tests pass; an interactive ASan/UBSan session (`<hr>` page, directory listing, Go to
  URL, quit) exits 0 with no reports.

### M5 — Open Transport networking
- OT socket shim, async DNS, integration in `mac_select`.
- Exit: HTTP and Gopher pages load on the guest; downloads to HFS work.

Status: done (not yet committed).
- `src/osdep/macos/ot.c` (Toolbox side, plain-C API in `macintern.h`): TCP endpoints and
  DNS on Open Transport. Linked against MPW's `OpenTransport`, `OpenTransportApp` and
  `OpenTptInet` with `-Wl,-gc-sections` (as Retro68's LaunchAPPL does): their XTI and C++
  parts need MPW's runtime (`t_errno`, `__SLM11*`) and are dropped as unused.
  - Endpoints: non-blocking and asynchronous. A synchronous `OTConnect` waits for the
    answer even on a non-blocking endpoint and freezes the Mac (found with a blocked
    address: guest stack read from the host showed `mac_sock_connect` after
    `OTCONNECT`); now it returns at once, T_CONNECT reaches the notifier and
    `OTRcvConnect` completes it. State comes from `OTLook`; an orderly release is
    taken only after all data is read. OT errors map to errno by name (Open
    Transport's BSD error numbers differ from newlib's).
  - Notifiers only set flags and `WakeUpProcess`; `select()` sleeps at most 30 ticks while
    sockets or lookups exist, and not at all if a notifier fired since the last check.
  - DNS: `OTInetStringToAddress` on an asynchronous internet services provider;
    `network/dns.c` (Mac branch) gets a pipe whose answer is written in its own async
    format, so `async_dns_reader()` is unchanged. `gethostbyname()` is a synchronous
    lookup. IPv4 only.
  - Open Transport is opened on first use and closed by `atexit` and in `_exit()`.
- `net.c`: BSD sockets on `ot.c`; sockets are `vfd.c` descriptors (`MAC_FD_SOCKET`), so
  `read`, `write`, `close`, `fstat` and `select` work. `getsockopt(SO_ERROR)`,
  `getsockname`, `getpeername`, `shutdown`; `bind`/`listen`/`accept` give EOPNOTSUPP
  (active FTP only); `setsockopt` is accepted and ignored.
- Bug fixed: BearSSL was built with `POSITION_INDEPENDENT_CODE` on the Mac too. 68k PIC
  calls are `bsr.l`, which break between Retro68 code segments: HTTPS crashed with "CHK
  error" in `br_hmac_drbg_generate` calling `memcpy` (gdb stub breakpoint on the CHK
  vector; the faulting return was inside BearSSL's code). Now PIC only off the Mac; the
  Mac binary has no `bsr.l` left.
- Checked on Basilisk68k (IIci, `ether slirp`; guest TCP/IP default settings, slirp gives
  10.0.2.x, host at 10.0.2.2): HTTP pages, links, form GET, Gopher menus, submenu and text
  file, 1 MB download saved to `/untitled/big.bin` byte-identical (copied off with
  hfsutils), Gopher text saved; DNS of `raw.githubusercontent.com` (test app); a blocked
  address shows "Making connection" while the Mac stays usable; HTTPS now fails cleanly
  with "SSL error" (no entropy source on the Mac yet: M6).
- Test notes: slirp makes guest connections appear from 127.0.0.1 on the host. This
  sandbox blocks most outside addresses and resolves few names, so test against local
  servers (`python3 -m http.server`, a small Gopher server, a TLS server). Downloads
  default to ELinks' folder, which is Startup Items on the test disk: save elsewhere, or
  the Finder opens them at the next boot. The gdb stub (`gdb-port`) with
  `gdb-multiarch` and a breakpoint on an exception vector finds Mac crashes;
  `/proc/<pid>/mem` of the emulator gives guest memory at `MEMBaseDiff`.
- Linux: profile at `-O0`/`-O2` and ASan/UBSan warning-free, 5/5 tests; an ASan/UBSan
  session over HTTP, Gopher and HTTPS (local servers) exits 0 with no reports.

### M6 — TLS on Mac
- BearSSL on the OT shim, Mac entropy, CA store in resources/prefs.
- Exit: HTTPS and Gemini work on a IIci-class guest; handshake time measured.

Status: done (not yet committed).
- Entropy (`osdep/macos/sys.c`): a 256-byte pool fed with `Microseconds` + `TickCount`
  samples at start-up (with the date, free memory and a stack address), on every Toolbox
  event (the whole `EventRecord` too) and on every network notifier wake-up.
  `os_seed_random()` (`macos.c`, as DOS) hands it to ELinks.
- `network/ssl/ssl.c` (BearSSL): one HMAC-DRBG for nonces and TLS. Where BearSSL has no
  system seeder (the Mac), every new connection reseeds it from the pool and injects 32
  bytes into the BearSSL engine; without real entropy nothing is injected, so the
  handshake fails (BR_ERR_NO_RANDOM) instead of running on a guessable seed.
- Seed file (user decision): `random_seed` (32 bytes) in the config folder
  (`Preferences:ELinks`), mixed in at first use and rewritten at once, then rewritten at
  quit after a reseed. Mac only; Linux has `getrandom`.
- Time: BearSSL's certificate dates use `time()` only on systems it recognises; the Mac
  build defines `BR_USE_UNIX_TIME` (newlib's `time()` there is UTC, `files.c`).
- CA store: unchanged (built-in Mozilla roots, or `connection.ssl.trusted_ca_file`, a POSIX
  path such as `/untitled/ca.pem`). No CA folder.
- Bug fixed: `document/gemini/renderer.c` leaked its HTML buffer on every Gemini page
  (LeakSanitizer, 19200 bytes for a 2000-line page; `render_html_document()` does not
  keep the buffer). All platforms.
- Handshake times (emulator with the speed limit on; ECDHE-RSA 2048 for Gemini, ECDHE-ECDSA
  P-256 through the sandbox's TLS proxy for HTTPS):
  - IIci, 25 MHz: Gemini ~15 s from Return to the request; HTTPS (full chain verified)
    ~30 s to "Getting headers". A 2000-line (70 KB) Gemini page took ~2 minutes more.
  - Quadra 650, 33 MHz: Gemini 3.1 s; HTTPS ~10 s to the page.
  - Basilisk68k's speed limit (`cpulimit`, `cpuspeed`) matches the IIci and Quadra 650, so
    these are the machines' times. There is no real Mac to compare with.
- Checked on Basilisk68k (`ether slirp`): Gemini (page, 51 error, long page) and verified
  HTTPS of `raw.githubusercontent.com` (the sandbox's mkcert CA as `trusted_ca_file`) on
  the IIci and Quadra 650 ROMs; without that file the same site fails ("SSL error") and
  "Retry without verification" loads it. A test CA with four servers named `localtest.me`
  (an OT `Hosts` file in the System Folder, `localtest.me A 10.0.2.2`, mapped the name):
  good certificate loads; wrong name, expired and self-signed are rejected; self-signed
  loads after the retry. `random_seed` changed between two runs; a 1 MB download in the
  second run was byte-identical.
- Test notes: the Finder rebuilds the desktop file on many fresh boots; press Stop.
  `cpulimit true` with `cpuspeed 25` (IIci) or 33 (`modelid 30`) for timing. The
  emulator's `/proc/<pid>/mem` must be read unbuffered (`buffering=0`), or repeated reads
  return stale data.
- Linux: profile at `-O0`/`-O2`, ASan/UBSan, and ASan/UBSan with BearSSL's system seeders
  off (`-DBR_USE_URANDOM=0 -DBR_USE_GETENTROPY=0 -DBR_RDRAND=0`, as on the Mac):
  warning-free, 5/5 tests. Sanitizer sessions: verified HTTPS, Gemini (long page,
  index, 51 error), and the four test certificates (good accepted, others rejected),
  all exit 0 with no reports; the no-seeder build fails TLS cleanly.

### M7 — Polish and release
- Memory/cache tuning, performance pass, docs (build + install), `.sit`/`.dsk` release.

Status: in progress.
- Test page: 165 KB generated HTML (60 sections of text, link lists and tables), served
  by `python3 -m http.server` and loaded over slirp. Idle ELinks uses about 1 MB of its
  15.6 MB heap.
- **Out of memory (fixed).** The page used up the whole heap; ELinks then looped in
  `patience()` retries (3 s `sleep` each) and parser assertions for many minutes. Cause
  (upstream, commit faff6b9b): `set_hline()` in `document/html/renderer.c` reserves
  `charslen * 20` cells per line for ASCII replacements, and lines keep that allocation.
  The replacements exist only with `CONFIG_CODEPOINT`, which we don't build, so the
  20x reserve is now limited to that option. Linux peak (massif) fell from 50.6 MB to
  7.2 MB with byte-identical `-dump` output; on the Mac the page now peaks at 6 MB.
- **Slow render (fixed).** At IIci speed (25 MHz) the page took about 22 minutes, almost
  all after the download finished. About 80% of PC samples were in the Memory Manager
  (System patches near 0x71318 and ROM) under `malloc`, with 9+ MB still free. The page
  makes about 62,000 allocations (valgrind on Linux); Retro68's `malloc` is one `NewPtr`
  per block and `NewPtr` walks the heap from the bottom, so cost grows with the number
  of live blocks. More RAM does not help.
  - Fix: dlmalloc 2.8.6 (CC0, `third_party/dlmalloc`, unmodified) built by
    `src/osdep/macos/heap.c`, which replaces Retro68's `malloc`/`_malloc_r` family.
    Its "mmap" is `NewPtr` (64 KB segments; requests of 256 KB or more get their own
    block), "munmap" is `DisposePtr`, "mremap" is `SetPtrSize` in place (shrinking
    always succeeds, so a segment tail is never passed to `DisposePtr`).
  - `select()` calls `mac_heap_trim()` before sleeping, if anything was freed, so
    empty segments go back to the Memory Manager for the Toolbox.
  - Checked: Linux ASan/UBSan stress test of the same glue with a stub Memory Manager
    (3 million random malloc/realloc/free, with trims; no corruption, no partial
    `DisposePtr`); Retro68's `malloc.o` is no longer linked; build warning-free.
  - Result, uncached load of the test page: IIci 57 s, Quadra 650 14 s (was 22 min on
    the IIci). File > Flush all caches raised free memory from 4.6 to 6.4 MB, so
    trimming returns memory.
- Docs: `README.md` (replaces upstream's; requirements, install, build with the GCC-Lite
  toolchain, emulator testing, third-party code). Release (user): `elinks.dsk` and
  `elinks.bin`, no `.sit`, kept in `release/` and linked from `README.md` (agents cannot
  create GitHub releases). Version 0.1 is tag `v0.1-m7` (commit `d3c2730c`), built from a
  clean clone with 0 warnings and smoke-tested in the emulator.
- **Memory with two copies of the page cached:** 11 MB used of 15.6 MB. ELinks keeps up
  to 5 formatted documents (`document.cache.format.size`) and 10 MB of raw data
  (`document.cache.memory.size`); one formatted copy of this page is about 4 MB on the
  68k (16-byte `struct screen_char` per cell). Decided (user): keep the default cache
  settings.
- Not a bug: the `g` seen in the Go to URL field. On first use, dismissing the Welcome
  box opens Go to URL by itself (`session/session.c`, `first_use`), so the test's `g`
  was typed into the field. Linux does the same.
- Out-of-memory recovery is poor: after failed allocations, `kill_html_stack_item()`
  loops in `parse_html()` and `done_html_parser_state()` spin on the immortal root
  element, and redraws keep failing; avoiding OOM is the practical fix.

### M8 — JavaScript (later)
- Port libdom/libcss/libparserutils/libwapcaplet/libhubbub + QuickJS-ng under CMake
  for Retro68; JS without libcurl fetch.
- Exit: simple DOM-scripted pages work within IIci memory.

Status: in progress (works on Linux and the Mac; not committed).
- Vendored (see each `ELINKS-VENDOR.txt`): `third_party/netsurf` (libparserutils 0.2.5,
  libwapcaplet 0.4.3, libhubbub 0.3.8, libcss 0.9.2, libdom 0.4.2: the versions upstream
  ELinks' Docker builds use; from the netsurf-browser GitHub mirrors, as
  download.netsurf-browser.org does not resolve here) and `third_party/quickjs-ng`
  (v0.18.0, library only).
  - NetSurf's generated sources (parserutils aliases, hubbub entities and gperf element
    table, libcss's 119 property parsers) were made once with NetSurf's buildsystem 1.10
    and are vendored, so builds need no perl, gperf, python or host-compiled tool.
    `third_party/netsurf/CMakeLists.txt` has the exact source lists of that build
    (libdom without its unused expat binding).
  - QuickJS-ng local patch (`elinks68k.patch`): `PRIu32`-style format macros (Retro68's
    `uint32_t` is `unsigned long`; 37 -Wformat warnings) and `(void)` for three
    assert-only variables. Always built with NDEBUG (as upstream's release builds; no
    dump code). On the Mac `__DJGPP` selects QuickJS-ng's no-threads configuration
    (no pthreads, `gettimeofday`, no Atomics), which is what Mac OS lacks.
  - Linking: on the Mac always the vendored copies; on Linux pkg-config first, else
    vendored (Ubuntu packages neither). Test programs get the dependencies' include
    directories.
- ELinks fixes found on the way: LED calls in `viewer/action.c` and an unused
  `interpreter` in `js/quickjs/localstorage.c` without `CONFIG_LEDS`; curl-only
  `write_data` in `js/quickjs/xhr.c` without `CONFIG_LIBCURL`.
- ASan: QuickJS read past the built-in `fetch.js` module (`JS_Eval` needs
  `buf[len] == '\0'`; `xxd -i` arrays have no terminator). `fetch.h` is now generated
  by CMake in the build directory with a terminating zero (no xxd needed).
- Checked: `macos` profile + `-DELINKS_QUICKJS=ON` on Linux, plain and ASan/UBSan: 0
  warnings, 5/5 tests; a page using `document.write`, `getElementById`/`textContent` and
  `createElement`/`appendChild` renders the scripted result, with no sanitizer reports.
  NetSurf libraries and QuickJS-ng cross-build for the Mac with 0 warnings.
- `localStorage` without sqlite (user's choice): `js/localstorage-file.c`, the same
  interface as `localstorage-db.c` over a plain file (`Preferences:ELinks:elinks_ls.db`,
  records `<key len> <value len>\n<key><value>\n`, rewritten via a temporary file and
  rename). Used on the Mac; Linux keeps sqlite. Unit test `js/test` (ctest, also ASan).
- Mac-only changes:
  - QuickJS-ng with `DIRECT_DISPATCH=0`: the computed-goto table in `JS_CallInternal`
    holds code addresses with offsets, which Retro68's multi-segment linker rejects
    (Elf2Mac "Invalid ref ... dispatch_table"). Local patch: `DIRECT_DISPATCH` may be
    predefined.
  - libparserutils with `WITHOUT_ICONV_FILTER` (no iconv). Its own codecs lack
    Macintosh, so `document/libdom/doc.c` converts non-UTF-8 pages to UTF-8 with ELinks'
    tables before libdom parses them.
  - `js/quickjs/input.c` (ELinks' copy of `cutils.h`) with `__DJGPP`, as QuickJS-ng.
  - Script time limit: no SIGVTALRM, so the QuickJS interrupt handler compares
    `TickCount()` (`mac_ticks()`) with the heartbeat's start. Wall-clock time did not
    work: the result was off by days on the guest (not understood; ticks are
    monotonic and fine).
- ELinks fixes found on the way (all platforms):
  - `textContent` setter did not set `interpreter->changed`, so the page was not
    re-rendered (also on Linux).
  - The interrupt handler used its `opaque` (the interpreter made last, one per
    runtime) instead of the running context's interpreter.
  - `url.c`: `isalnum` of a plain `char` (-Wchar-subscripts on the Mac), cast as in
    `protocol/uri.c`.
- Mac results (IIci speed limit off, Basilisk68k): application 2.7 MB (1.1 MB without
  JS). `document.write`, `getElementById`/`textContent`, `createElement`/`appendChild`
  work; a 20,000-iteration loop takes 116 ms; `localStorage` keeps a counter across page
  loads and quitting; Mac Roman text reaches scripts; `while(true){}` is stopped after
  5 s with ELinks' message and ELinks stays usable. Scripts are off by default
  (`ecmascript.enable`).
- Leak (fixed): `js/quickjs.c` never freed the value returned by `JS_Eval`/`JS_Call` in
  `quickjs_eval`, `quickjs_call_function(_timestamp)` and `quickjs_eval_stringback/
  boolback`, so every script's final value (e.g. a string built for `textContent`) stayed
  allocated until exit (LeakSanitizer: 50-118 bytes per page). All five now free it;
  11 test pages under ASan/LSan: no reports.
- Clock (found, Dec 12): `gettimeofday` on the Mac returned seconds off by up to
  ±20 days, varying with the call depth. `ReadLocation` (XPRAM 0xE4, 12 bytes) fills
  only its first byte correctly, so `gmt_delta()` used stack garbage. Cause (gdb on the
  ROM's `_ReadXPRam` loop): basilisk68k's `CLKNOMEM` emul op returns with `d0 = 0`, but
  the ROM loop keeps its next XPRAM command in `d0` (the original IIci ROM ClkNoMem at
  0xB1E4 never touches `d0`). Bytes 2-12 are then read from a wrong register.
  Inherited from macemu Basilisk II (`r->d[0] = 0;` in `emul_op.cpp`). ELinks' code is
  correct; the fix belongs in basilisk68k (not done; awaiting the user).
- Measured with JS (IIci speed, 15.2 MB heap): idle 2.3 MB used (1.0 MB without JS);
  a 20,000-iteration loop (116 ms with no speed limit) runs past the 5 s
  `ecmascript.max_exec_time` and is stopped. With libdom/libcss built in, ELinks
  renders every page through the DOM (`document_parse` + `dump_xhtml`), scripts on or
  off (Linux massif, 165 KB page: peak 10.6 MB vs 7.2 MB without). On the Mac, a
  re-render of the 165 KB page triggered by a key ran out of memory (stack:
  do_action > render_document > dump_xhtml > parse_html); not yet explained.
- Out of memory with scripts (investigated Dec 12): a 165 KB page whose script looked up
  its 600 `li` elements filled the Mac heap. Linux massif: QuickJS held 6.7 MB for it.
  Cause, in ELinks' QuickJS glue: `getElement()` and `getText()` copied the whole
  method table (`JS_SetPropertyFunctionList`, 79 entries for elements) onto every
  wrapper object and made each new wrapper the class prototype, about 11 KB per element
  and 2 KB per text node. Fixed: elements use the prototype `js_element_init()` already
  installs; text nodes get one prototype per context on first use (`js_text_init()`
  is never called, and calling it would add a global `Text`). Linux: that page's
  QuickJS memory 6.7 -> 0.37 MB, peak 17.8 -> 11.5 MB (same as a trivial script); a
  walk over all 3,423 elements and 3,484 text nodes, QuickJS 13.7 -> 1.1 MB, peak
  25.5 -> 13.1 MB, 308 -> 61 ms. ASan/LSan, 12 test pages: no reports. Other wrapper
  types (attr, style, input, collections, ...) still copy per instance; they are
  made far less often.
- QuickJS defaults are a 32 MB GC threshold and 128 MB memory limit
  (`ecmascript.quickjs.*`), above the whole Mac heap; with 1 MB / 4 MB the old build
  got through the page too. Defaults unchanged.
- IIci (25 MHz, after the fix, default options): the script page loads in 233 s, its
  `getElementsByTagName("li").length` takes 80 s, 9.5 MB used afterwards. Loading the
  walk page next ran out of memory: the previous page's formatted document and DOM stay
  in ELinks' caches. ELinks only shrinks its caches on a timer and on some events,
  not when an allocation fails.
- Low memory: `patience()` now calls `mem_low_memory_hook` (main.c `low_memory()`,
  `shrink_memory(1)`) before its retries. With scripts on, `do_move()` drops the page
  being left (detaches its document, frees its interpreter, then `JS_RunGC`); Back
  renders it again. Walk page alone on the IIci: 108 s, 9.8 MB used.
- Still out of memory loading the walk page after the script page: upstream leak.
  `getElement()`/`getText()` return `JS_DupValue()` of a new object, so each wrapper
  keeps one reference for good (gdb: 3277 element + 2722 text wrappers alive at exit,
  refcount 3), and the wrappers keep the page's whole DOM. Also `delayed_reload()`
  never unlocks its document ("better a memleak than a segfault"). Fixing needs the
  references released when the interpreter is freed, plus `map_privates` entries and
  DOM event listeners removed in the finalizers (both point at the wrappers).
- The `macos` profile builds QuickJS; scripts stay off (`ecmascript.enable`). Mac
  start page: `http://frogfind.com/` (plain HTTP; `WWW_HOME_URL` in setup.h).
- Quadra 650: script page 48 s.
- Not yet: the wrapper leak, real pages.

## Risks / open items

- **Universal Interfaces availability** is a hard dependency for OT. Resolved: the user
  supplied MPW 3.5 GM with Universal Interfaces 3.4.
- BearSSL handshake speed on a 25 MHz 68030 (RSA-2048 verify, ECDHE) — measure in M6.
- BearSSL has no TLS 1.3; TLS 1.3-only servers will fail.
- Modern pages and memory: ELinks DOM/document size on 8–16 MB machines. See M7:
  `NewPtr`-per-`malloc` makes large pages very slow.
- C++17 sources (`src/protocol/map.cpp`, `src/terminal/map.cpp`, `src/util/memcount.cpp`)
  need Retro68's libstdc++; consider replacing if code size is a problem.
- Upstream merges: upstream ELinks still uses Meson; build changes from upstream must be
  hand-ported to CMake (map new `meson.build` sources and options to the CMake files).
- Retro68 libc gaps (e.g. `select`, `poll`, `sockets`, `mmap`, `getpwuid`, `locale`):
  inventory in M3.
- **JS wrapper leak** (M8): element/text wrappers keep a reference for good, so a
  scripted page's DOM is never freed; two large scripted pages in a row run out of
  memory. The JS build now asks for 32 MB / 16 MB minimum, which hides it for now. Fix
  outline in the M8 notes (release the references when the interpreter is freed; clean
  up `map_privates` and DOM event listeners in the finalizers).
- **Real sites with JS**: only local test pages tested here (no network in the sandbox).
  Big script-built sites (e.g. YouTube) are out of reach; collect crashes/hangs from
  real use. Timings on real pages not measured.
- **JS defaults**: `ecmascript.max_exec_time` 5 s is short for a IIci; QuickJS GC
  threshold 32 MB / limit 128 MB exceed the heap. Left as upstream.
- ELinks can hang after an out-of-memory error instead of recovering.
- Font choice (Monaco 9 now).
- Basilisk68k `CLKNOMEM` clock bug: recorded in basilisk68k `claude/bugs.md`, not fixed.
- Release: consider tagging once M8 is settled.
