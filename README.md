# Notice: still under active development, this is only an initial build.

# ELinks for 68k Mac OS

ELinks68k supports HTTP, HTTPS (BearSSL), Gopher and Gemini over Open
Transport. The work and its status are recorded in `claude/plan.md`.

![Screenshot of my app](screenshot.png)

## Requirements

- A 68030 or 68040 Mac **with an FPU** (the application is built with `-m68030 -m68881`;
  there is no check at startup, so it will not run on a machine without one).
- System 7 with **Open Transport** and TCP/IP configured. Tested on System 7.6.1 with
  Open Transport 1.1.2; other versions are untested.
- Memory: the application asks for 16 MB and needs at least 8 MB; the JavaScript build
  asks for 32 MB and needs at least 16 MB (Finder's Get Info can change this). Large
  pages need the memory: a 165 KB HTML page takes about 4 MB once formatted.

Timings measured on Basilisk68k, whose speed limit matches the real machines: a 165 KB
page loads in 57 s on a IIci (25 MHz 68030) and 14 s on a Quadra 650 (33 MHz 68040).
An HTTPS connection with certificate checking takes about 30 s to the first response
on a IIci and 10 s on a Quadra 650.

## Install

The [`release`](release) folder has the current build (version 0.1, built after the
`v0.1-m7` tag with the M8 memory fixes; it opens `http://frogfind.com/` at start) in two
forms, holding the same application:

- [`release/elinks.dsk`](release/elinks.dsk): a 1.6 MB HFS disk image holding the
  application `elinks`. Mount it in an emulator and copy the application to your disk.
- [`release/elinks.bin`](release/elinks.bin): the application in MacBinary, for
  transfer by network or other tools; decode it with StuffIt Expander or similar.

A second build with JavaScript (QuickJS-ng with NetSurf libdom/libcss) is
there too, named so that both can be kept side by side; its volume and application are
called `elinks-js`:

- [`release/elinks-js.dsk`](release/elinks-js.dsk): a 3.2 MB HFS disk image.
- [`release/elinks-js.bin`](release/elinks-js.bin): the application in MacBinary.

Scripts are off until turned on in Options (ECMAScript > Enable). Scripts are slow on
these machines, and the memory of pages whose scripts ran is not given back yet, so two
large scripted pages in a row may not fit. Both builds share
`System Folder:Preferences:ELinks`. The JavaScript build has not been tested as much as
the plain one.

SHA-256:

```
dac2d485fa35a6b2b8d86c34752445458c4621f7e828efb3b61007c2203c374d  elinks.bin
d8862ba1069cba08b20da583ff24708552b89fafdf6df96eef3ab2f61b149b3a  elinks.dsk
0152ed4b1717893b202cc74c72047c904d354e3ae2d5ed883f97bf6dd7688f84  elinks-js.bin
aadbd2af4ae10b7db2d636a863df0c1aa0f8bf483f510b67ee31070927d31f35  elinks-js.dsk
```

On first start ELinks creates `System Folder:Preferences:ELinks`, which holds its
configuration (`elinks.conf`), bookmarks, other saved state and `random_seed` (state for
the TLS random generator; delete it if the folder is copied to another Mac).

Notes:

- The window is a terminal of Monaco 9 cells; resize or zoom it to change the number of
  rows and columns. Press Esc for ELinks' menus. The Mac menus have About, Quit
  (Command-Q), and Copy and Paste, which use the Mac clipboard.
- Host names are looked up by Open Transport (DNS, or the `Hosts` file in the System
  Folder).
- HTTPS uses the Mozilla root certificates built into ELinks. To trust another CA, put
  its certificate (PEM) in a file and set `connection.ssl.trusted_ca_file` (Setup >
  Options manager) to its POSIX-style path, such as `/Macintosh HD/ca.pem`, where the
  first part is the volume name. BearSSL has no TLS 1.3, so TLS 1.3-only servers fail.

## Build

The application is cross-compiled on Linux (tested on Ubuntu 24.04, x86_64) with
Retro68.

1. Host packages: `cmake ninja-build hfsutils p7zip-full` and the toolchain's runtime
   libraries (`libboost-filesystem1.83.0 libboost-program-options1.83.0
   libboost-wave1.83.0 libboost-thread1.83.0 libmpfr6 libmpc3 libgmp10 zlib1g`).
2. Toolchain: get `retro68-m68k-64893d42a-linux-x86_64.tar.7z` from
   [nerdistmonk/GCC-Lite](https://github.com/nerdistmonk/GCC-Lite) (see its
   `retro68.md`) and unpack it:
   ```sh
   7z x retro68-m68k-64893d42a-linux-x86_64.tar.7z -so | tar -x -C ~/retro68
   ```
   Or build Retro68 from source (`autc04/Retro68`, `build-toolchain.bash --no-ppc
   --universal`), which takes about two hours.
3. Apple's **Universal Interfaces 3.4** (from MPW 3.5 GM) are required for Open Transport
   and are not redistributable. Install them from your own copy, a raw HFS disk image
   with an `Interfaces&Libraries` folder:
   ```sh
   ~/retro68/toolchain/universal-setup/install-universal.sh devkit.img
   ```
   (A Disk Copy/NDIF image must first be converted to raw HFS.)
4. Configure and build:
   ```sh
   RETRO68=~/retro68/toolchain cmake --preset macos-68k
   PATH=~/retro68/toolchain/bin:$PATH cmake --build build-macos-68k
   ```
   The results are in `build-macos-68k/src/`: `elinks.bin` (MacBinary), `elinks.dsk`
   (HFS image) and `elinks.APPL`.
   This builds JavaScript in; add `-DELINKS_QUICKJS=OFF` to the configure step for
   the plain build.

The build must be free of warnings. For a native Linux build of the same feature set
(useful for testing and sanitizers), use the `macos-min` preset; add
`-DELINKS_TEST=ON` and run `ctest --test-dir build-macos-min` for the tests.

## Testing in an emulator

`claude/mac/run-mac.sh` starts Basilisk68k (IIci ROM, System 7.6.1) from a copy of
the test disk with the application in Startup Items, and `claude/mac/mac-shutdown.sh`
shuts the guest down. Always quit
the guest with Special > Shut Down; killing the emulator damages the disk image. In the
emulator's preferences, `ether slirp` gives the guest network access (the host is
10.0.2.2), and `cpulimit true` with `cpuspeed 25` or `33` gives IIci or Quadra 650 speed.

## Third-party code

- `third_party/bearssl`: BearSSL (MIT).
- `third_party/dlmalloc`: Doug Lea's malloc 2.8.6 (CC0), used as `malloc` on the Mac.
- `third_party/zlib`: zlib (zlib licence).

ELinks itself is under the GNU GPL version 2 (see `COPYING`).
ELinks has a long development history (see `CREDITS`).
