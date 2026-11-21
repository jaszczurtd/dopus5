# DOpus5 on AxRuntime (Linux)

[AxRuntime](https://axrt.org) (AxRT) runs programs written for the Amiga API
as native Linux ELF files. It is built from AROS: Intuition windows become X11
windows, Amiga libraries are shared objects loaded with `dlopen()`, and tasks
are POSIX threads. The `x86_64-axrt` platform builds DOpus5 for it.

The port runs as a native Linux process under X11. Listers, basic file
operations and xadopus archive browsing/extraction are available. Runtime
limitations listed below still prevent using it as a complete desktop replacement.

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
one hour early). Keep these changes in your AxRuntime checkout and export
them against the pinned base:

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

- The pinned runtime uses signed 32-bit DOS file sizes. Sizes from 2 GiB
  appear incorrectly and larger files can wrap; large-file operations are
  unsupported until the runtime and DOpus size interfaces are extended.
- Drag-and-drop lacks correct window lookup and a visible drag image.
  Some context menus also depend on that window lookup.
- Changes made by Linux applications do not notify DOpus listers. Reread
  the directory to see them. File comments are not supported by the host
  filesystem handler.
- Archive listers show entry times in UTC, not in local time.
- The runtime's task synchronization still needs work. Stress tests and
  use as a daily desktop remain outside the verified functionality.
- Global shortcuts, desktop ownership beside Caja, and integration with
  Linux applications require further session work. Use the main menu while
  DOpus has focus; its backdrop can be covered by the session desktop.
- FTP, audio playback and ARexx script execution have not been validated.
  All modules still build. xadopus uses DOpus's internal message interface;
  it does not require a running RexxMast interpreter.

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
- `Modules/ftp/ftp.h`: includes `<arpa/inet.h>` and `<unistd.h>`. AxRT
  programs use the Linux network stack directly and its `bsdsocket.library`
  only provides the AROS-specific calls (`CloseSocket()`, `WaitSelect()` and
  others), so `inet_addr()` and `gethostname()` come from glibc.

## Workarounds

Every place where the AxRT build switches off, stubs or bypasses code is
listed here with its reason.

- DOpus5 code: none. No component is disabled or replaced by a stub.
- AxRuntime build: `build-all.sh` creates `Development/lib` before `make`.
  The AxRT rule that copies `axrt.ld` there does not create the directory
  (the `axrt.specs` rule next to it does, `arch/all-runtime/axrt/mmakefile.src`),
  so a parallel build fails now and then with `cp: cannot create regular file
  .../Development/lib/axrt.ld`. The local AxRuntime changes applied with
  `--axrt-patch` add the missing `mkdir` to that rule. The script keeps the
  step because it also builds the pinned commit without a patch.
