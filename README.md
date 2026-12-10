# Linux Opus

> **Work in progress.** The features and limitations below describe the
> current state of the port.

Linux Opus is a fork of [dopus5](https://github.com/BlitterStudio/dopus5),
the maintained continuation of Directory Opus 5 Magellan II for AmigaOS 3,
AmigaOS 4, MorphOS and AROS. It adds the `x86_64-axrt` platform, which runs
the file manager on Linux through AxRuntime.

The goal is the deepest integration with the Linux desktop that the program
allows, while it keeps the look and feel of AmigaOS. Listers, button banks,
menus, requesters, filetypes and the Amiga way of working with files stay as
they are; underneath, Linux Opus opens files with Linux programs, exchanges
files with them by drag and drop, shows the Linux file system and can be the
desktop of a Linux session.

The Amiga platforms still build from the same tree. For them, see the
[upstream README](https://github.com/BlitterStudio/dopus5#readme);
[`README.legacy`](README.legacy) holds the notes of the original 2012 APL
release.

## The name and the licence restriction

"Directory Opus" is a registered trademark of GP Software. Directory Opus 5
was released under the AROS Public License, and its trademark licence
allows the name only on Amiga-like platforms (AmigaOS, MorphOS, AROS and
compatible systems); it rules out Linux by name. That is why the Linux port
is called Linux Opus. The licence of the code is not affected: everything
here stays under the APL 1.1, and the Amiga platforms built from this tree
are still Directory Opus 5.

The interface of the Linux build still shows the original name in places,
for example in requester titles and in the quit message. The full licence
and trademark notice is at the end of this README.

## How the port works

[AxRuntime](https://axrt.org) (AxRT) is built from AROS and runs programs
written for the Amiga API as native Linux programs. Each program is a Linux
process of its own: Intuition windows are X11 windows, Amiga libraries and
the modules of the file manager are shared objects loaded with `dlopen()`,
and Amiga tasks are POSIX threads. Files come from the Linux file system
through the AROS host file system handler.

The port has three layers:

- **The dopus5 code** builds with the host GCC through its AROS code paths.
  Code that needs to differ on AxRT is guarded by `DOPUS_AXRT`, so the Amiga
  platforms build as before.
- **The Linux side** lives in `source/Program/linux_*_host.c`. These
  files use only Linux headers, and the Amiga code calls them through small
  interfaces: starting Linux programs, finding the desktop's applications
  and MIME types, reading the icon theme and the XDG directories, drag and
  drop with X11 programs, signals and the session.
- **The runtime** needs changes of its own: exec with tasks that really run
  in parallel, X11 window handling, global hotkeys and drag and drop, host
  files with comments and protection bits, a RAM Disk and clipboard shared
  with other programs, and many fixes. They are kept in a fork of AxRuntime
  (`deadwood2/AROS`, branch `alt-runtime`), the submodule
  `third_party/AxRuntime`.

`axrt/build-all.sh` builds the AxRuntime of the submodule, the xadmaster
library and the file manager. `axrt/prepare-run.sh` makes a run
directory with the runtime, the program and its default settings.
`axrt/run-tests.sh` runs probes of the runtime, GUI tests that drive the
program with xdotool under Xvfb, and a memcheck run.
[`axrt/README.md`](axrt/README.md) describes the build, the tests and each
change the port makes for AxRT.

## Features

The port runs on x86_64 Linux under X11. The reference systems are Linux
Mint 22 with MATE and Ubuntu 24.04.

- Linux Opus runs as a native Linux program. It can draw the desktop of a
  MATE session, with volume icons and the files of the XDG desktop folder,
  start after login and quit cleanly when the session ends.
- The Linux file system appears as volumes: `ROOT:` is `/` and `HOME:` the
  home directory. The device list and the desktop also show the XDG user
  directories, mounted media and the RAM Disk.
- A double-click opens a file the way a Linux file manager does. Linux
  programs and scripts run as Linux processes, and documents open in the
  desktop's program for their type (`xdg-open`). For a type that no Linux
  program opens, it asks as Directory Opus does on the Amiga: Filetype
  Sniffer, Open With or its text viewer. Amiga formats such as ILBM, ANIM
  and 8SVX stay with its own viewers.
- Open With lists the applications the Linux desktop has for the file and
  starts the chosen one through `gio launch`.
- Execute Command runs command lines of the Linux shell in the directory
  of the source lister, in the background or in a terminal, and NewShell
  opens the terminal of the desktop. The AmigaDOS instructions of buttons,
  menus and filetypes are command lines of the Linux shell, with the
  selected files as host paths quoted for the shell; the `Linux` command
  hands them over as arguments. The User Menu packs them as tar.gz,
  tar.xz, zip, 7z or lha.
- Files move by drag and drop between listers and Linux programs in both
  directions (XDND).
- Global hotkeys that use Control, Alt or Amiga (the Super key) work while
  another program has the focus.
- `RAM Disk:` is a directory in `/dev/shm`. All AxRT programs of the user
  share it and Linux programs see its files; it empties when the computer
  restarts and when the user's last session ends.
- Files without an Amiga icon show the image that the session's icon theme
  has for their MIME type. Long names break into lines under the icon.
- Buttons and toolbars take PNG and JPEG pictures and PNG icons in full
  colour with transparency, and Show displays PNG and JPEG pictures.
- Over the windows of Linux Opus the mouse pointer is the cursor of the
  desktop, as over any other window.
- XAD archives open in listers through xadopus, for browsing and
  extraction.
- Text on the clipboard of AxRT programs is shared between them and with
  the X11 clipboard.

## Limitations

- It is a work in progress and does not yet replace a Linux file manager
  in every respect.
- Only x86_64 Linux with X11 is supported; Wayland is not.
- The desktop keeps the screen size the program started with; after a
  change of the resolution, restart it. With two monitors the desktop spans
  the X screen as it was at start, and AxRT has a known problem with menus.
- Hotkeys without Control, Alt or Amiga, and the default pop-up key, work
  only while Linux Opus has the focus.
- The type-ahead field of a lister shows its frame but not the typed text.
- ARexx is outside the scope of the port and has not been tested.
- The protection bits a lister shows (`rwed`) are the owner's permissions
  of the Linux file, not the permissions of the current user.
- The FTP and audio playback modules build, but the tests do not cover them
  yet.
- An ELF file that is neither an AxRT program nor a Linux program (a shared
  library, for example) does not start.
- An AxRT program occasionally hangs at start-up before it opens its first
  window (in one test loop, one start out of 24). The cause is not known
  yet.

## Building and running

On Ubuntu 24.04 or Linux Mint 22 one command does it all:

```sh
./bootstrap.sh
```

It lists the build packages that are missing and asks before it installs
them with apt; sudo runs only `apt-get update` and `apt-get install`. Then it
fetches the submodule, builds AxRuntime and DOpus5, and leaves the Debian
package and a portable `.tar.gz` (unpack it, start `LinuxOpus/run-dopus`)
in `~/axrt-work/packages`. `./bootstrap.sh --help` lists its options.

The steps one by one: you need an x86_64 Linux system with the build dependencies of AxRuntime;
`build-all.sh` installs them with `--install-deps` on Ubuntu 24.04 and Linux
Mint 22. The program needs the runtime of the AxRuntime fork, the submodule
`third_party/AxRuntime`:

```sh
git submodule update --init --depth 1 third_party/AxRuntime
axrt/build-all.sh --install-deps
axrt/prepare-run.sh "$HOME/axrt-work" "$HOME/dopus-axrt"
"$HOME/dopus-axrt/run-dopus"
```

The first command fetches the runtime sources, the second builds into
`~/axrt-work`, the third makes the run directory `~/dopus-axrt`, and the
fourth starts the program there. `axrt/make-deb.sh` makes a Debian package
instead, and the tags `linux-opus-v*` of `axrt/make_release.sh` make GitHub
build and publish it. Starting
it after login, letting it draw the MATE desktop and running the tests are
described in [`axrt/README.md`](axrt/README.md).

## License and trademarks

Directory Opus 5 is released under the **AROS Public License (APL) version
1.1**; see [`COPYING`](COPYING).

Optional builds may include or link third-party components. In particular,
the FTP module's SFTP support uses libssh2 and zlib; see
[`THIRD_PARTY_NOTICES.md`](THIRD_PARTY_NOTICES.md) for the relevant license
texts.

"Directory Opus" is a registered trademark of GP Software. The APL trademark
licence limits use of the mark to Amiga-like platforms (AmigaOS, MorphOS,
AROS, and compatibles); use on Windows, macOS, Linux, etc. is **not**
permitted.

The release of Directory Opus 5 under the APL does **not** affect the
commercial status of *Directory Opus for Windows*. See
<https://www.gpsoft.com.au> for that product.

## Credits

- **Jonathan Potter / GP Software**: original Directory Opus 5 / Magellan II
  (1993-2012)
- **DOPUS5 Open Source Team**: initial post-APL GCC ports and platform work
  for OS3 / OS4 / MorphOS / AROS (2012-2013)
- **Dimitris Panokostas** ([@midwan](https://github.com/midwan)): maintainer
  of the upstream dopus5 (2023-present)
- All other contributors listed in [`AUTHORS`](AUTHORS) and the upstream
  [contributor graph](https://github.com/BlitterStudio/dopus5/graphs/contributors)
- The developers of [AxRuntime](https://axrt.org) and AROS, on which the
  Linux port runs

Special thanks to Olaf Schönweiß and the
[power2people.org](https://www.power2people.org) contributors who funded the
original 2012 open-source release.
