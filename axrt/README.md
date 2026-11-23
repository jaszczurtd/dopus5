# DOpus5 on AxRuntime (Linux)

[AxRuntime](https://axrt.org) (AxRT) runs programs written for the Amiga API
as native Linux ELF files. It is built from AROS: Intuition windows become X11
windows, Amiga libraries are shared objects loaded with `dlopen()`, and tasks
are POSIX threads. The `x86_64-axrt` platform builds DOpus5 for it.

The port runs as a native Linux process under X11. Listers, file operations,
drag and drop between listers, xadopus archives, FTP and audio playback work
with the runtime changes described under Build. The limitations listed below
still prevent using it as a complete desktop replacement.

## Build

Requirements: an x86_64 Linux system with the AxRT build dependencies (the
package list is in `build-all.sh`; reference system Ubuntu 24.04 / Linux
Mint 22).

`build-all.sh` performs a clean build from pinned sources:

1. AxRuntime from `deadwood2/AROS`, branch `alt-runtime`, commit
   `02753ed87d22c5431a4c4e3bd12a9c7e62195449`, debug variant
   (`--target=runtimelinux-x86_64 --enable-debug`).
2. xadmaster.library and its headers built from
   `aros-development-team/contrib` (`workbench/libs/xad`, commit
   `a164e1ce270da2e4fda9480d61f7e73f7a11efb6`, `make xadmaster-library`).
3. DOpus5 from this repository: `make x86_64-axrt all AXRT_SDK=<Development>`.
4. `check-symbols.sh`: undefined symbols that neither libaxrt nor the Linux
   libraries it loads provide.

```sh
axrt/build-all.sh --install-deps     # apt packages, then the build
WORK=/path/to/work axrt/build-all.sh  # default work directory: ~/axrt-work
```

The branch is rebased from time to time; when the pinned commit is gone from
GitHub, pass an archive of it made by `git archive <commit>` in any clone
that still has it: `--axrt-archive <file>`. The script checks the commit id
stored in the archive.

Besides the build logs, `$WORK/logs` receives `portssources.sha256` (sources
fetched by the AxRT build) and `versions.txt` (pinned commits, compiler,
system). A local runtime patch is copied to `logs/axrt.patch` with its
SHA-256 in `logs/axrt-patch.sha256`.

DOpus5 does not build against the pinned AxRT as is: its exec.library
skips `Procure()` and `Vacate()`, which DOpus uses to run one environment
load at a time. The two `.skip` lines in `rom/exec/exec.conf` have to become
the function entries that mainline AROS has. For runtime use, AxRT also
needs the requester activation fix (`DoActivateGadget` must pass its
requester to `GetGadgetLeft/Top`), the USERSYS helper fixes (quoted paths,
failure propagation and a `Locale` directory) and the host filesystem date
fix from mainline AROS (without it a date that Copy or Move sets can land
one hour early). The features and fixes of the port that need the runtime:

- exec for real parallel tasks: semaphore, port and list fixes from mainline
  AROS, `Forbid()`/`Permit()` as a global lock with waiters ordered by
  priority, task fixes, the allocator lock;
- `WhichLayer()` on a screen's LayerInfo through X11 (drop targets);
- emul-handler notifications through inotify, file comments and Amiga
  protection bits in extended attributes, dates with ticks, 64-bit file
  sizes and `Seek64()`/`SetFileSize64()`;
- the host time zone in the default locale (archive times);
- no crash when a launched ELF has no `__startup_entry` (`C:Copy`);
- commodities whose input handler cannot deadlock input.device (DOpus
  start-up hung now and then);
- an overlay window in the X11 driver that shows what programs draw into
  the screen's RastPort (the DOpus drag image) and leaves no image behind
  under a compositing window manager, and `RemVSprite()` (and `DrawGList()`
  for a removed Bob) that frees what `AddVSprite()` allocated for the
  sprite;
- files dropped by other X11 programs (XDND) arrive at AppWindows as
  AppMessages, as dropped icons do from Workbench; `SendAppWindowMessage()`
  waits for the application's reply without the Workbench lock;
- commodity hotkeys with Control, Alt or Amiga that also work while
  another X11 program has the focus (grabbed on the X root window);
- memory that `DeletePool()` frees together with its pool (DOpus frees its
  memory handles that way), and windows that free their Layer_Info when
  they close;
- Valgrind support: a linker script whose output section Valgrind accepts
  (otherwise it reads no debug information from AxRT objects), stack
  switches registered with Valgrind, and fixes for the uninitialised reads
  and leaks memcheck found in exec, oop, icon, gfx and dos.

Keep these changes in your AxRuntime checkout and export them against the
pinned base. Some of them are new files; a temporary index takes them into
the diff without touching the checkout's own index:

```sh
cd /path/to/AxRuntime
cp .git/index /tmp/axrt-index
GIT_INDEX_FILE=/tmp/axrt-index git add -A
GIT_INDEX_FILE=/tmp/axrt-index git diff --cached --binary 02753ed87d22c5431a4c4e3bd12a9c7e62195449 > /tmp/axrt.patch
rm /tmp/axrt-index
axrt/build-all.sh --axrt-patch /tmp/axrt.patch
```

The patch applies after unpacking/checking out the pinned source, before
configuration. It can also be combined with `--axrt-archive`. A patch that
does not apply stops the build.

An existing AxRT build can be reused directly:

```sh
cd source
make x86_64-axrt all AXRT_SDK=<axrt build>/bin/runtimelinux-x86_64/AROS/Development
```

Results land in `source/bin.x86_64-axrt`: `DirectoryOpus`, `dopus5.library`,
20 `*.module` files, `DOpusRT5`, `LoadDB`, `viewfont` and `LoadDOpusLib`.

## Run in an X11 session

Prepare a new directory from the matching build and data archive:

```sh
axrt/prepare-run.sh "$HOME/axrt-work" "$HOME/dopus-axrt"
"$HOME/dopus-axrt/run-dopus"
```

The script requires `bsdtar` (`libarchive-tools`) and `rsync`. It copies the
runtime, libraries, modules and default settings; it refuses to overwrite
an existing directory. Build a separate directory to try a new version and
keep your existing settings. The launcher selects the bundled library and
working directory, so it also works when invoked from another directory.
Paths containing spaces are supported.

To start DOpus after logging in:

```sh
mkdir -p "$HOME/.config/autostart"
cp "$HOME/dopus-axrt/dopus5-axrt.desktop" "$HOME/.config/autostart/"
```

Regenerate the desktop file if you move the directory. Remove the copied
file to disable autostart.

DOpus quits as after **Quit** (without the requester) on `SIGTERM`, on
`SIGINT` (Ctrl-C in the terminal that started it) and on `SIGHUP`. Started
from the autostart, `run-dopus` runs DOpus through `session-client.py`,
which registers with the session manager over D-Bus
(`org.gnome.SessionManager`, provided by mate-session and gnome-session;
it needs `python3-gi`). At logout the session manager asks it to end, it
sends DOpus `SIGTERM` and lets the session go on once DOpus has quit.
Without the registration the X server goes away first and DOpus quits on
the lost connection with status 1.

To let DOpus draw the desktop of a MATE session instead of Caja:

```sh
gsettings set org.mate.background show-desktop-icons false
```

The DOpus backdrop then covers the whole screen below the panel and shows
the volume icons. A volume icon snapshot on the desktop keeps its position
in `DOpus5:System/position-info` instead of writing `Disk.info` into the
volume's root (`ROOT:` is the read-only `/`, and media should not get
`.info` files).

Double-click the DOpus backdrop to open a lister. Linux files are available
through `HOME:` and `ROOT:`. For the main menu, activate an empty area of
the DOpus backdrop and hold the right mouse button. Select **Opus > Execute
Command** to run an internal command prefixed with `+`.

A double-click on a file that no DOpus filetype claims opens it the way a
Linux file manager does: a Linux program, or a script starting with `#!`,
that you may run starts as a Linux process in the file's drawer; anything
else goes to `xdg-open`, which starts the desktop's program for its type.
Pictures and sounds that datatypes recognise (PNG, JPEG, MP3 ...) open the
same way, while the Amiga formats (ILBM, ANIM, 8SVX) stay with DOpus's
Show and Play. **Run** on a Linux program starts it as a Linux process too.
Files outside the Linux file system (`RAM Disk:`) open in the text viewer
as before. `prepare-run.sh` moves the default "Picture" filetype into
`DOpus5:Storage/filetypes`, because it opens pictures with MultiView, which
AxRT does not have. Programs started this way get the session's values of
the variables that `run-dopus` sets for DOpus (`LC_ALL`, `LD_LIBRARY_PATH`;
it keeps them in `DOPUS_HOST_*`), and none of the files DOpus has open.

Files dragged from a lister or off the desktop onto the window of a Linux
program go to it as a Linux file manager drops them (XDND, `text/uri-list`):
a text editor opens them, a file manager copies them. Files dragged from a
Linux file manager or browser onto a lister arrive like icons dropped from
Workbench: the lister copies them, or moves them within one volume, as a
drag between listers does (default filetype "All").

Hotkeys of the hotkey bank marked global work while another program has
the focus, if they use Control, Alt or Amiga (the Super key); a key
combination that another program has taken (such as a shortcut of the
window manager) stays with that program.

For archives, select the archive in a source lister and execute `+XADOpen`
(a new lister) or `+XADOpenInLister` (the same lister). Browse directories
and use Copy with a destination lister to extract selected entries.
`+XADExtract` extracts the whole archive to the destination. These
commands can also be assigned to buttons or filetypes. The default filetypes
do not associate every archive format with xadopus. Entries whose names would
land outside the destination (a volume or assign such as `ROOT:`, a leading or
doubled `/`, or a `..` component) are neither listed nor extracted.

## Tests

`run-tests.sh` tests an existing build (from `build-all.sh` or the
incremental make): runtime probes, GUI tests driven with `xdotool`, and
DOpus under Valgrind's memcheck. `build-all.sh --test` installs the extra
packages with the others (`xvfb`, `xdotool`, `x11-apps`, `x11-utils`,
`procps`, `shared-mime-info`) and runs the tests after the build.

```sh
axrt/run-tests.sh                            # all parts, own Xvfb display
axrt/run-tests.sh --axrt-work /path/to/work --only probes,gui
axrt/run-tests.sh --only gui --wm marco      # GUI tests under marco
axrt/build-all.sh --install-deps --axrt-patch /tmp/axrt.patch --test
```

`--wm marco` starts marco, the window manager of the MATE session, on the
test display; the GUI tests then run with window management and keyboard
focus as in the desktop session. A typed command goes only to a window of
the X class `AxRT_Window`. With a window manager `tests/gui-windows.sh`
runs too: a lister next to `xlogo` carries its title and the program name
in its X window, takes the focus and comes to the front on a click, is
drawn again after `xlogo` covered it, comes back after being minimised, and
Alt+Tab switches between the two. The borderless button bank is an ordinary
window with the bank's name that an active `xlogo` covers, while an
Intuition menu stays a dock.

- Probes (`tests/probes/*.c`): small AxRT programs, each checks runtime
  behaviour that DOpus relies on: exec lists, messages, timers and
  `Forbid()`, `Forbid()` waiters by priority, `CheckSignal()` against
  `Signal()` from another task, `GetSysTime()` that never goes back, file
  metadata and 64-bit positions through the emul-handler, the task count,
  re-laying out a PNG icon.
- `tests/launch-host.c`: a host program that checks how
  `Program/linux_launch_host.c` tells Linux programs, scripts, AxRT programs
  and documents apart, the environment it gives started programs, their
  working directory and that they do not inherit DOpus's open files.
- GUI tests (`tests/gui-*.sh`) on a fresh run directory: copy with dates,
  Delete All, makedir, `+XADExtract`, the type-ahead field of a lister
  closed by another window, scrolling 400 entries, a lister
  window moved over another, theme icons in icon mode, a background copy of
  968 files while shell commands change both directories, and the device
  list, which may show only `ROOT:`, `HOME:`, the user's XDG directories and
  mounted media (`tests/xwdlines.c` counts its rows on the screen).
  `gui-open.sh` double-clicks a text file, a PNG, a Linux program and
  scripts with and without the execute bit, with a recording `xdg-open`
  first in `PATH`. `gui-drag.sh` drags a file into the other lister, onto a
  Linux program's window and from a Linux program onto a lister; the Linux
  side is `tests/xdnd-peer.c`, a host program that acts as XDND target (an
  ordinary window, framed under a window manager) or source.
  `gui-hotkey.sh` presses a global hotkey while `xlogo` has the focus (the
  run directory gets one global hotkey: the first button of the default
  hotkey bank, Shift+Alt+R); `xev` on the `xlogo` window shows that a plain
  key reaches it and the hotkey does not. The run
  gets its own `HOME` and XDG directories with the icon theme fixture of
  `tests/theme.py` as its only theme; the icon test counts the colours of
  the fixture icons on the screen. AxRT still takes `HOME:` from the user's
  passwd entry, so two runs of the same user must not overlap. At the end
  `SIGTERM` has to make DOpus quit with status 0.
- memcheck: the scenario, the icon test and the drag test under `valgrind --tool=memcheck`
  with `--fair-sched=yes` (otherwise a thread spinning on a runtime
  spinlock can hold up the others for seconds), quit through `SIGTERM`,
  leak check. `tests/memcheck.supp` holds the
  suppressions for the runtime, each with its reason.
  `tests/memcheck-report.py` groups the reports and separates errors in
  DOpus code (source files under `source/`) from errors in the runtime;
  frames Valgrind could not resolve it resolves with the process maps saved
  during the run. The part passes when Valgrind counts no errors, definite
  leaks included.

`--sanitize thread` (or `address`) with `--only gui` runs the GUI tests on
the sanitizer build of the same name (see Diagnostics); any sanitizer report
fails the run.

The GUI tests click at fixed positions of the default environment on a
1280x800 screen. After a click they wait for the requester window or the
result on disk instead of a fixed pause: a command that arrives while a
lister rereads its directory runs only after that reread. Without
`--display` the script starts Xvfb with that size;
on a desktop display other windows must stay out of the way. The run
directory, the test files and the logs stay in the work directory
(`--work`, default `${TMPDIR:-/tmp}/dopus5-axrt-tests`) until the next run.
The probes and the GUI tests need the runtime changes described under
Build; the pinned AxRT alone fails some of them.

## Current limitations

- A hotkey without Control, Alt or Amiga works only while DOpus has the
  focus, and so does the default pop-up key (Control, left Alt and left
  Shift without a key).
- The type-ahead field of a lister is an Intuition requester that AxRT
  draws into the screen bitmap. Over the lister only the field's frame
  shows, not the text typed into it. When another program destroys a
  lister's X window (`xdotool windowclose`, for example), the lister stays
  open in DOpus and an open field's image stays on the screen; closing the
  lister through the window manager or its close gadget works.
- ARexx script execution has not been validated. xadopus uses DOpus's
  internal message interface; it does not require a running RexxMast
  interpreter.
- Launching AxRT commands by double-click or from Execute Command runs them
  as Workbench programs. An ELF file that is neither an AxRT program (with
  the start-up entry) nor a Linux program (a shared library, for example)
  still fails to start.

## How the platform is wired

- `source/axrt.mk` holds the compiler and linker settings; every component
  has a short `makefile.axrt` next to its other platform makefiles.
- Host GCC with `-specs=axrt.specs`, which defines `__AROS__`, `_AMIGA` and
  `AMIGA`, so the code builds through its AROS paths. AxRT-specific code
  checks `DOPUS_AXRT`.
- Programs are dual-run shared objects (`-fPIC`, `-shared`, `axrt.ld`): they
  start from a Linux shell and from AxRT.
- `dopus5.library` and the modules link like AxRT's own modules
  (`-shared -sharedmodule -nostartfiles`). AxRT finds their `Resident`
  structure through the exported `__get_resident()`
  (`DOPUS_EXPORT_RESIDENT()` in `Include/dopus/lib_macros.h`).
- The debug variant uses `-g`; `makefile.aros` uses `-gstabs`, which current
  GCC no longer writes.

## AxRT-specific code

Places where AxRT needs different code than AROS, guarded by `DOPUS_AXRT`:

- `Include/dopus/lib_macros.h`: `DOPUS_EXPORT_RESIDENT()` defines
  `__get_resident()`; on other platforms the macro is empty.
- `Include/dopus/common.h`: tasks run in parallel, so `DOPUS_PUTMSG()` sends
  under `Forbid()` to ports that their owners walk under `Forbid()`,
  `DOPUS_ATOMIC_*()` change shared flags and counters atomically, and
  `DOPUS_DAMAGE_LOCK()` takes the layer lock around changes to a layer's
  `DamageList`. Elsewhere they expand to the plain code.
- `Library/ipc.c`: processes on the IPC lists hold the "DOpus Live
  Processes" semaphore until `IPC_Free()`, so the main process waits for
  them at exit instead of sleeping; `IPC_Free()` drops its ports under
  `Forbid()`; `DOPUS_IPC_WATCHDOG` (see Diagnostics).
- `Library/launcher.c`, `Library/wb.c`: an `AppEntry` is freed after all
  receivers replied to its removal, not after five seconds.
- `Program/linux_places.c`, `Program/function_devicelist.c`,
  `Program/backdrop_devices.c`: the device list and the desktop show the
  Linux file system (`ROOT:`), `HOME:`, the XDG user directories and mounted
  media (as assigns; the desktop shows media as disk icons). The runtime's devices (`EMU:`, `RAM:`) and assigns
  (`C:`, `LIBS:` ...) stay hidden, and so does `RAM Disk:`, which is memory
  of the DOpus process that Linux programs never see. Assign paths in the
  full list are shown by volume (`ROOT:...`).
- `Program/linux_mime.c`, `Program/linux_mime_host.c`: a file or drawer
  without its own `.info` shows the image that the session's Linux icon
  theme has for its MIME type (shared-mime-info type, icon names and theme
  search as GIO and GTK do, PNG icons only); the icon keeps its type and
  default tool. The PNGs are copied to `~/.cache/dopus5/mime-icons`. Icons
  read after a change of the theme use the new one.
- `Program/linux_session.c`, `Program/linux_session_host.c`: `SIGTERM`,
  `SIGINT` and `SIGHUP` reach a DOpus task through a pipe, and the task
  sends the main process the quit command. The same task waits for changes
  of the mount table (`/proc/self/mounts`) and then updates the places and
  the disks on the desktop.
- `Program/buttons_window.c`, `Program/buttons_proc.c`: a borderless button
  bank opens with its drag gadget and the bank name as window title. AxRT
  makes a borderless window with a drag gadget an ordinary X window (other
  borderless windows, such as menus, are docks), and the title names it on
  the panel; Intuition draws no title bar without a border.
- `Program/display.c`: the main window in its default position starts at
  the top of the screen; the X screen has no Amiga screen title bar above
  the desktop.
- `Program/position.c`, `Program/backdrop.c`, `Program/backdrop_snapshot.c`:
  snapshot positions of volume icons on the desktop live in the position
  list (`DPOS` chunks of `DOpus5:System/position-info`), not in `Disk.info`.
- `Library/string_hook.c`, `Program/lister_hotname.c`,
  `Program/lister_filter.c`: Intuition writes a string gadget's buffer from
  the input task, so the type-ahead and live filter fields read a copy the
  edit hook makes under a semaphore (`GTCustom_ChangeCopy`,
  `GTCustom_ChangeLock`); built on every platform. `Library/wb.c` reads
  the patch use counters atomically.
- `Program/lister_proc.c`, `Program/lister_activate.c`,
  `Program/function_launch.c`, `Program/function_run.c`: a lister watches
  its directory with `StartNotify()` and rereads it after changes by Linux
  programs. Changes that arrive while the lister is busy are read once it
  is free. A function started during either reread still takes that lister
  as its source or destination (`lister_busy_for_function()`), waits for
  the reread and then runs, instead of finding no lister.
- `Include/libraries/dopus5.h`, `Library/64bit.c`: file sizes above 2 GiB
  come from the runtime's 64-bit examine data; `join` uses 64-bit sizes.
- `Modules/play/play_host.c`: playback through `pw-play`.
- `Library/config_open.c`: the default lister format hides dot files.
- `Program/cx.c`: layer locks that `Forbid()` alone no longer excludes.
- `Program/linux_launch.c`, `Program/linux_launch_host.c`,
  `Program/function_show.c`, `Program/function_runprog.c`,
  `Program/filetypes.c`: double-click and **Run** hand files to Linux
  programs (see Run in an X11 session); AxRT programs are told apart from
  Linux ones by the `__startup_entry` symbol that AxRT's `LoadSeg()` runs.
- `Program/linux_xdnd.c`, `Program/linux_xdnd_host.c`,
  `Program/file_select.c`, `Program/backdrop_buttons.c`: a drag that ends
  where AxRT finds no window of DOpus (`WhichLayer()` returns no layer)
  goes to the window of the Linux program there through XDND, on a
  connection of its own; libX11 is loaded at run time.
- `Modules/ftp/ftp.h`: includes `<arpa/inet.h>` and `<unistd.h>`. AxRT
  programs use the Linux network stack directly and its `bsdsocket.library`
  only provides the AROS-specific calls (`CloseSocket()`, `WaitSelect()` and
  others), so `inet_addr()` and `gethostname()` come from glibc.

## Diagnostics

- `make x86_64-axrt all AXRT_SDK=... SANITIZE=thread` (or `address`) builds
  with the sanitizer into `bin.x86_64-axrt-thread` (or `-address`).
  `SANITIZE=thread prepare-run.sh <AxRT work directory> <new directory>`
  prepares a run directory from that build; its `run-dopus` preloads the
  sanitizer runtime and starts DOpus through `setarch -R`, because GCC 13's
  ThreadSanitizer cannot map its shadow memory with 32 bits of mmap
  randomisation. ThreadSanitizer runs with `detect_deadlocks=0`, since the
  deadlock detector reports two lock order inversions in the runtime's
  start-up in every program, and AddressSanitizer with `detect_leaks=0`.
  Options from `TSAN_OPTIONS` and `ASAN_OPTIONS` come after these and win.
  The address build can go on after an error: with
  `ASAN_OPTIONS=halt_on_error=0` one run reports all of them.
- `DOPUS_IPC_WATCHDOG=<ms>` makes every synchronous IPC command that waits
  longer than that print the chain of DOpus processes waiting for each
  other and whether it closes into a deadlock. It polls every 100 ms, so it
  slows DOpus down.
- With the runtime changes, `AXRT_FORBID_DIAG=<ms>` prints `Forbid()`
  sections held or waited for longer than that, with the calling address.
- Valgrind's Helgrind sees the runtime's semaphores and spinlocks through
  annotations when the runtime was built with `valgrind/helgrind.h`
  (`valgrind` is in the `build-all.sh` package list).

## Workarounds

Every place where the AxRT build switches off, stubs or bypasses code is
listed here with its reason.

- DOpus5 code: none. No component is disabled or replaced by a stub.
- Warnings: `axrt.mk` passes `-Wno-cpp`, because the `#warning` lines in the
  code are notes for its developers; all other compiler warnings count, and
  the build has none. ld prints "axrt.ld contains output sections" once per
  link: `axrt.ld` goes into the object list as in the AxRT build. With `-T`
  and `INSERT AFTER .data` the note goes, but modules then link the fallback
  `__LIBS_LIST__` of `libautoinit.a` twice.
- AxRuntime build: `build-all.sh` creates `Development/lib` before `make`.
  The AxRT rule that copies `axrt.ld` there does not create the directory
  (the `axrt.specs` rule next to it does, `arch/all-runtime/axrt/mmakefile.src`),
  so a parallel build fails now and then with `cp: cannot create regular file
  .../Development/lib/axrt.ld`. The local AxRuntime changes applied with
  `--axrt-patch` add the missing `mkdir` to that rule. The script keeps the
  step because it also builds the pinned commit without a patch.
- AxRuntime build: `build-all.sh` gives every fetched source file one time
  stamp. A checkout writes files in no fixed order within a second, so a
  generated `configure` can be a few nanoseconds older than its
  `configure.in`; make then runs `autoconf` and `config.status --recheck`
  in AHI, which drops the tool settings AROS passed to configure (`ar`
  without its flags), and the build fails now and then.
