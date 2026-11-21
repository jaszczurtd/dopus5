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
  start-up hung now and then).
- an overlay window in the X11 driver that shows what programs draw into
  the screen's RastPort (the DOpus drag image).

Keep these changes in your AxRuntime checkout and export them against the
pinned base:

```sh
git -C /path/to/AxRuntime diff --binary 02753ed87d22c5431a4c4e3bd12a9c7e62195449 > /tmp/axrt.patch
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
file to disable autostart. This starts an application in the existing
session; configuring DOpus as the session desktop is separate work.

Double-click the DOpus backdrop to open a lister. Linux files are available
through `HOME:` and `ROOT:`. For the main menu, activate an empty area of
the DOpus backdrop and hold the right mouse button. Select **Opus > Execute
Command** to run an internal command prefixed with `+`.

For archives, select the archive in a source lister and execute `+XADOpen`
(a new lister) or `+XADOpenInLister` (the same lister). Browse directories
and use Copy with a destination lister to extract selected entries.
`+XADExtract` extracts the whole archive to the destination. These
commands can also be assigned to buttons or filetypes. The default filetypes
do not associate every archive format with xadopus. Entries whose names would
land outside the destination (a volume or assign such as `ROOT:`, a leading or
doubled `/`, or a `..` component) are neither listed nor extracted.

## Current limitations

- Global shortcuts, desktop ownership beside Caja, and integration with
  Linux applications require further session work. Use the main menu while
  DOpus has focus; its backdrop can be covered by the session desktop.
- ARexx script execution has not been validated. xadopus uses DOpus's
  internal message interface; it does not require a running RexxMast
  interpreter.
- Launching AxRT commands by double-click or from Execute Command runs them
  as Workbench programs; a command without the AxRT start-up entry fails.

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
- `Program/linux_places.c`: the device list shows the volumes, `HOME:`, the
  XDG user directories and mounted media (as assigns), not the runtime's
  internal assigns.
- `Program/lister_proc.c`: a lister watches its directory with
  `StartNotify()` and rereads it after changes by Linux programs.
- `Include/libraries/dopus5.h`, `Library/64bit.c`: file sizes above 2 GiB
  come from the runtime's 64-bit examine data; `join` uses 64-bit sizes.
- `Modules/play/play_host.c`: playback through `pw-play`.
- `Library/config_open.c`: the default lister format hides dot files.
- `Program/buttons_edit.c`, `Program/cx.c`: renames and layer locks that
  `Forbid()` alone no longer excludes.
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
  Options from `TSAN_OPTIONS` and `ASAN_OPTIONS` come after these and win. The address build can go on after an error: with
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
