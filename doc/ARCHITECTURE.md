# How the port works

[Back to README](../README.md)

[AxRuntime](https://axrt.org) (AxRT) is built from AROS and runs programs
written for the Amiga API as native Linux programs. Each program is a Linux
process of its own: Intuition windows are X11 windows, Amiga libraries and
the modules of the file manager are shared objects loaded with `dlopen()`,
and Amiga tasks are POSIX threads. Files come from the Linux file system
through the AROS host file system handler.

## Three layers

- **The dopus5 code** builds with the host GCC through its AROS code paths.
  Code that needs to differ on AxRT is guarded by `DOPUS_AXRT`, so the Amiga
  platforms build as before.
- **The Linux side** lives in `source/Program/linux_*_host.c` and a few
  `*_host.c` files in the library and modules. These files use only Linux
  headers, and the Amiga code calls them through small interfaces: starting
  Linux programs, finding the desktop's applications and MIME types, reading
  the icon theme and the XDG directories, drag and drop with X11 programs,
  signals and the session. `dopus-dialog`, a GTK 3 helper, draws the dialogs
  of the desktop.
- **The runtime** needs changes of its own, kept on the branch
  `alt-runtime-dopus` of AxRuntime (`deadwood2/AROS`), the submodule
  `third_party/AxRuntime` ([Runtime changes](#runtime-changes)).

## Scripts

The scripts live in `axrt/`. `build-all.sh` builds the AxRuntime of the
submodule, the xadmaster library and the file manager, `prepare-run.sh` makes
a run directory with the runtime, the program and its default settings, and
`run-tests.sh` runs the tests. [Build and packages](BUILD.md) and
[Tests](TESTING.md) describe them.

## How the platform is wired

- `source/axrt.mk` holds the compiler and linker settings; every component
  has a short `makefile.axrt` next to its other platform makefiles.
- The host GCC runs with `-specs=axrt.specs`, which defines `__AROS__`,
  `_AMIGA` and `AMIGA`, so the code builds through its AROS paths.
- Programs are dual-run shared objects (`-fPIC`, `-shared`, `axrt.ld`): they
  start both from a Linux shell and from AxRT.
- `dopus5.library` and the modules link like AxRT's own modules
  (`-shared -sharedmodule -nostartfiles`). AxRT finds their `Resident`
  structure through the exported `__get_resident()`
  (`DOPUS_EXPORT_RESIDENT()` in `Include/dopus/lib_macros.h`).
- The modules share one library frame, `Modules/module_libinit.c`: each
  `init/libinit.c` includes it with what its module adds, as the top of that
  file describes.
- The debug variant uses `-g`; `makefile.aros` uses `-gstabs`, which current
  GCC no longer writes.

## Runtime changes

The branch adds `Procure()` and `Vacate()` to exec.library, so DOpus loads one
environment at a time, and takes fixes from mainline AROS. The port relies
on these changes:

- exec for tasks that really run in parallel: semaphore, port, list and task
  fixes, `Forbid()`/`Permit()` as a global lock with waiters ordered by
  priority, the allocator lock;
- X11 windows: `WhichLayer()` for drop targets, `ChangeWindowBox()` and moves
  through the window manager (or straight to the X server without one), an
  overlay window for the drag image, `RemVSprite()` that frees its sprite,
  requester activation;
- input: commodities that cannot deadlock input.device, global hotkeys
  grabbed on the root window, keys released after a focus change, files
  dropped by X11 programs (XDND) as AppMessages;
- text in UTF-8 only: every RastPort draws UTF-8, with Pango for the
  characters a font lacks and U+FFFD for bytes outside UTF-8; string gadgets
  edit whole characters; a keymap built from the X layout; window titles and
  the clipboard without Latin-1; `Stricmp()` and AmigaDOS patterns compare
  Unicode characters without case;
- host files: notifications through inotify, comments and protection bits in
  extended attributes, dates with ticks, 64-bit sizes and
  `Seek64()`/`SetFileSize64()`, the host time zone, the date fix of mainline
  AROS;
- `RAM:` on a host directory shared by the user's programs, and a
  clipboard.device that keeps whole clips when programs share it;
- the Volumes list of file requesters with the places of a Linux file
  manager instead of the runtime's assigns;
- memory: `DeletePool()` frees its memory, windows free their Layer_Info;
- USERSYS helper fixes, no crash for an ELF without `__startup_entry`;
- Valgrind support: a linker script whose sections Valgrind reads, stack
  switches registered with it, and fixes for what memcheck found in exec,
  oop, icon, gfx and dos.

## AxRT-specific code

`DOPUS_AXRT` guards most of the code below; the rest exists only in the
`x86_64-axrt` build. The comments in each file explain the details.

| Area | Files | What changes |
| --- | --- | --- |
| Library frame | `Include/dopus/lib_macros.h` | `__get_resident()` for AxRT; empty elsewhere |
| Parallel tasks | `Include/dopus/common.h`, `Library/ipc.c`, `Library/string_hook.c`, `Program/cx.c` | message sends under `Forbid()`, atomic flags and counters, layer locks, string gadget copies under a semaphore, IPC processes the main process waits for at exit |
| Pictures | `Library/images.c` | PNG, JPEG and true colour icons through datatypes, drawn with alpha on deep screens |
| Places | `Program/linux_places.c`, `Program/function_devicelist.c`, `Program/backdrop_devices.c`, `Program/position.c` | the device list and desktop show Linux places as non-binding assigns; volume positions in `position-info` |
| Selection previews | `Program/lister_preview*.c`, `Program/linux_preview_host.c`, `Library/linux_preview*.c` | the lister copies the selection, handles input and paints the latest frame. Low-priority workers run `dopus-preview` for visible sections. The helper publishes images, muted video or folder statistics through shared memory. Only one folder scan runs at a time across all listers. During a scan the lister repaints only values whose formatted text has changed |
| Icons | `Program/linux_mime.c`, `Program/linux_mime_host.c`, `Program/lister_show.c` | images of the icon theme by MIME type, thumbnails, drive and assign icons |
| Listers | `Program/lister_proc.c`, `Program/function_readdir.c`, `Program/lister_menus.c`, `Library/popup_menus.c` | rereads after Linux changes, a deleted directory, the path field menu, pop-up menus inside the work area |
| Launching | `Program/linux_launch.c`, `Program/linux_launch_host.c`, `Program/file_openwith.c`, `Program/linux_apps_host.c` | Linux programs, Wine, `xdg-open`, Open With, the `Linux` command and shell lines from AmigaDOS instructions |
| Priority | `axrt/run-dopus.sh`, `Library/linux_host_env.c`, `Program/linux_launch_host.c` | `run-dopus` puts DOpus in a systemd user scope with the highest CPU weight: its own scope from the desktop menu, otherwise a new one. Threads and helpers stay there. Programs DOpus starts for the user get their own scopes with the default weight |
| Text | `Program/linux_collate_host.c`, `Program/buffers_sort.c`, `Program/lister_edit.c`, `Library/string_hook.c` | names sort in the order of the session's language; in-place edits and fields move over whole UTF-8 characters and insert what the keymap gives for a key |
| Drag and drop, clipboard | `Program/linux_xdnd.c`, `Program/linux_xdnd_host.c` | XDND with X11 programs on a connection of its own; libX11 loaded at run time |
| Session | `Program/linux_session.c`, `Program/linux_session_host.c` | quit signals through a pipe, ASL requesters aborted at quit, mount table watching |
| Environment | `Program/environment.c`, `Modules/configopus/config_environment*.c`, `Modules/configopus/string_data.c` | first-start defaults on Linux, the Terminal page, options without a meaning on Linux removed |
| GTK dialogs | `Library/linux_dialog*.c`, `Modules/*/*_native.c`, `Modules/icon/icon_amiga_linux.c`, `Modules/icon/icon_metadata_host.c` | requesters, editors and viewers drawn by `dopus-dialog`, including the Workbench icon editor and the ILBM viewer |
| Desktop services | `Program/linux_tray.c`, `Library/linux_dialog_tray.c`, `Library/linux_dialog_update.c`, `Library/linux_update_host.c`, `Library/linux_dialog_udisks.c` | the tray icon (StatusNotifierItem), the check for a new release with its bubble (libsoup, json-glib, `org.freedesktop.Notifications`), new names of media through UDisks2; all in `dopus-dialog` on D-Bus |
| Other | `Library/64bit.c`, `Modules/play/play_host.c`, `Modules/ftp/ftp.h`, `Program/about.c` | 64-bit sizes, playback through `pw-play`, `paplay` or `aplay`, glibc network calls for FTP, the About window of Linux Opus |

`prepare-run.sh` also adapts the stock configuration: `linuxconfig.py` gives
the stock banks and filetypes Linux counterparts of Amiga programs,
`usermenu.py` replaces the LHA and LZX entries of the User Menu,
`envcolours.py` gives the default environments the colours of the package,
and `guide2html.py` turns the AmigaGuide manual into HTML for the help.

## Current limitations

- A hotkey without Control, Alt or Amiga works only while DOpus has the
  focus, and so does the default pop-up key (Control, left Alt and left
  Shift without a key).
- The type-ahead field of a lister is an Intuition requester that AxRT draws
  into the screen bitmap: over the lister only its frame shows, not the typed
  text. When another program destroys a lister's X window (`xdotool
  windowclose`, for example), the lister stays open in DOpus and the field's
  image stays on the screen; closing the lister through the window manager
  or its close gadget works.
- The keymap gives each key the four levels of the X layout: none, Shift,
  Alt and Shift+Alt. Left Alt selects the third level as AltGr does.
  Dead keys and Compose give nothing, and input methods such as IBus do not
  reach AxRT windows.
- No test runs ARexx scripts. xadopus uses the internal message
  interface of DOpus and needs no RexxMast.
- The CPU weight of DOpus counts only among the cgroups of the user. Without
  root, it does not reach virtual machines or system services. Disk access
  gets no priority, because systemd does not delegate the io controller to
  users by default.
- AxRT commands started by double-click or from Execute Command run as
  Workbench programs. An ELF file that is neither an AxRT program (with the
  start-up entry) nor a Linux program, such as a shared library, does not
  start.

## Workarounds

The AxRT build switches off or stubs no DOpus5 code. The remaining
workarounds concern the build:

- `axrt.mk` passes `-Wno-cpp`, because the `#warning` lines are notes for
  developers; every other warning counts. ld prints "axrt.ld contains output
  sections" once per link, because `axrt.ld` goes into the object list as in
  the AxRT build. With `-T` and `INSERT AFTER .data` the note goes, but
  modules then link the fallback `__LIBS_LIST__` of `libautoinit.a` twice.
- `build-all.sh` creates `Development/lib` before `make`: the AxRT rule that
  copies `axrt.ld` there does not create the directory, so a parallel build
  failed now and then. The bundled runtime patch adds the missing `mkdir`.
- `build-all.sh` gives every fetched source file one time stamp. Otherwise a
  generated `configure` can be a few nanoseconds older than its
  `configure.in`, make reruns `autoconf` in AHI without the tool settings of
  AROS, and the build fails now and then.
