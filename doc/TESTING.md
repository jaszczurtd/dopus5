# Tests

[Back to README](../README.md)

This page describes the tests of the Linux build and the diagnostic builds.
Every test script and probe starts with a comment that lists what it checks;
the overview below helps you pick the right one.

## Running the tests

`axrt/run-tests.sh` tests an existing build, from `build-all.sh` or the
incremental make ([Build and packages](BUILD.md)). `build-all.sh --test`
installs the extra packages (`xvfb`, `xdotool`, `x11-apps`, `x11-utils`,
`procps`, `shared-mime-info`, `librsvg2-common`, `elfutils`,
`libxdamage-dev`, `libxtst-dev`) and runs the
tests after the build;
`DOPUS_GUI_TESTS` limits it to a list of GUI tests.

```sh
axrt/run-tests.sh                                  # all parts, own Xvfb display
axrt/run-tests.sh --axrt-work /path/to/work --only probes,gui
axrt/run-tests.sh --only gui --wm marco            # GUI tests under marco
axrt/run-tests.sh --only gui --gui-tests scenario,mimeicons
```

| Option | Effect |
| --- | --- |
| `--axrt-work <dir>` | AxRT work directory with the runtime build (default `~/axrt-work`) |
| `--work <dir>` | test work directory, emptied first (default `${TMPDIR:-/tmp}/dopus5-axrt-tests`) |
| `--display <:n>` | X display to use; default: a new 1280x800 Xvfb display |
| `--wm marco` | run the GUI tests under marco, the window manager of MATE |
| `--only <list>` | parts to run: `probes`, `gui`, `quit`, `memcheck`, `fonts` (default all) |
| `--gui-tests <list>` | GUI tests by the name of `tests/gui-<name>.sh`, in their usual order |
| `--copy-rounds <n>` | rounds of `gui-copy-stress.sh` (default 1) |
| `--sanitize thread\|address` | GUI tests on that sanitizer build; with `--only gui` only |
| `--deb <package>` | test a package of `make-deb.sh` instead of the current build |

The exit status is 0 when every part passed. The run directory, the test
files and the logs stay in the work directory until the next run, and every
failing GUI step leaves a screenshot in `logs/shots`.

### Conditions

- The GUI tests click at fixed positions of the default environment on a
  1280x800 screen, so they run with the fonts of AxRT: the script turns
  **Fonts of the Linux Desktop** off and sets `dopus/LinuxFonts` to 0. On a
  desktop display, keep other windows out of the middle of the screen.
- After a click the tests wait for the requester or the result on disk, not
  for a fixed pause: a command that arrives while a lister rereads its
  directory runs only after that reread.
- The run gets its own `HOME` and XDG directories, with the icon theme
  fixture of `tests/theme.py` as its only theme. AxRT still takes `HOME:`
  from the passwd entry, so two runs of the same user must not overlap.
- The run also gets its own session bus (`dbus-daemon`, with the services
  of the system), so the icon of the DOpus under test stays out of the
  panel of the desktop, and a system bus of its own without them, so no
  test renames a real disk through UDisks2.
- `DOPUS_UPDATE_URL` is empty in the run, which turns the check for a new
  version off; only `gui-update.sh` points it at `update-fake.c`, with
  `DOPUS_UPDATE_DELAY` in place of the minute after the start.
- The probes and the GUI tests need the runtime of the submodule, the
  branch `alt-runtime-dopus`; AxRT without the changes of that branch fails
  some of them.

## Parts

- **probes**: small AxRT programs in `tests/probes/*.c`, each checking
  runtime behaviour that DOpus relies on: exec lists, messages, signals and
  `Forbid()`, timers, file metadata and 64-bit positions, Linux names with
  `:` (`colonnames.c`), change
  notifications, datatypes, icons with ARGB images saved and read back, the
  clipboard, `RAM:`, `ChangeWindowBox()`, the modules of the run directory,
  the start watchdog, UTF-8 text with bytes outside it (`utf8text.c`),
  comparisons and AmigaDOS patterns without case (`utf8compare.c`),
  dopus5.library after a failed open or launcher setup (`libopen.c`),
  undelivered IPC commands and replies of zero (`ipc.c`), programs that end
  before the launcher has started them completely and programs that the
  launcher does not take (`launch.c`), the patched DOS functions
  (`dospatch.c`, which turns them on for itself, as DOpus leaves them out on
  Linux), buffered files with long lines and on a full disk, and disk access
  to devices that are no disks (`fileio.c`), removal of one of two
  subscriptions while a sender waits (`notify.c`), copies of path
  lists (`pathlist.c`), 64-bit numbers in formatted text
  (`numberformat.c`), inaccessible and missing directories (`cleanup.c`),
  extraction after an interrupted archive read (`xadreader.c`), the
  progress of FTP transfers with a clock of the test (`ftpprogress.c`),
  messages for errors of an FTP server and PASV addresses (`ftperrors.c`),
  the file of an icon in a program group (`groupfile.c`), the record of an
  AppIcon with a long name (`appiconlabel.c`), an abort while Get Sizes
  counts entries (`getsizes.c`), a toolbar that changes while a lister opens
  or its bank loads another file (`toolbar.c`),
  the process that wakes a lister when its helper sent something (`wake.c`),
  `WaitSelect()` with timeouts and signals (`waitselect.c`) and the text,
  memory, list and edit functions of dopus5.library with full buffers and
  sizes out of range (`limits.c`).
  `run-tests.sh` builds every `.c` file there as a probe; shared code lives
  in `probe.h` and `probe-memory.h`, which counts the memory a call keeps.
  Two of them type with the `pl` layout of X. `keyboard.c`,
  which `run-tests.sh` runs itself, must get `aąĄ` in a string gadget, and
  the title of its window must reach X in UTF-8. `requester.c` opens the
  Intuition requester that is used without the GTK dialogs, clicks each of
  its buttons and types into its fields. Xvfb resets its keymap when its
  last client leaves, so a client holds the display while the layout
  changes. On a server that does not take the layout, the probes leave out
  the keys and print a SKIP.
  The part also builds and runs the host tests, plain Linux programs that
  check the `*_host.c` code in fixtures: starting programs (`launch-host.c`), the
  desktop's applications (`apps-host.c`), sound playback (`play-host.c`),
  links copied as links and two paths of one file (`copy-host.c`),
  the colours of files kept by path (`file-colours-host.c`), Linux paths in
  the path field of a lister (`path-text-host.c`), the check for a new
  version (`update-host.c`), start at login
  (`autostart-host.c`), the Information window and preservation of
  NewIcons image data when saving Workbench icons
  (`icon-info-host.c`), the scroll bar skin (`scrollbar-theme.c`),
  thumbnails (`thumbnail-queue.c`, `thumbnail-content.c`), selection previews
  (`preview-host.c` checks frames, seeking, pausing, cancellation, text,
  permissions, special entries, folder counts, recursive sizes and contents
  handed over without a name.
  `preview-remote.c` simulates a slow folder scan and the **Never** policy
  on a share), Today and
  Yesterday in the date column (`date-host.c`), the order of names in the
  language of the session (`collate-host.c`), Select by size and kind
  (`select-host.c`), the places of GTK bookmarks, GVfs and Recent
  (`places-desktop-host.c`), the places on network shares and automount
  points that DOpus does not look into (`places-host.c`), the text of a
  simple requester, with room for its arguments
  (`simplerequest-host.c`), the Trash, the
  free space it keeps, the age of the files it keeps, the trashes that hold
  items, the trashes of network shares, which only the thread looks into,
  Empty Trash with its progress and Delete in the Trash view, the count of
  finished changes that an open view follows
  (`trash-host.c`), the icons of network shares, copied by a
  thread (`share-host.c`),
  directories and commands from other programs and FileManager1
  (`remote-host.c`), checksums (`checksum-host.c`) and the
  speed, time left and total size of the progress window
  (`progress-host.c`), the names with `:` that DOpus hands to the GTK
  helper and takes back from it (`dialog-host.c`), the heights of rows in a
  GTK lister (`namecell-host.c`), and the Linux
  permissions of the Access column and the Protect windows, with their
  set-ID and sticky bits (`mode-host.c`).
- **gui**: the GUI tests below, driven with `xdotool` on a fresh run
  directory. At the end `SIGTERM` must make DOpus quit with status 0.
- **quit**: `gui-quit.sh` sends a file to an ARexx script, which nobody
  takes without RexxMast, and leaves three file requesters open. `SIGTERM`
  must end DOpus within 30 s; then DOpus starts again and again and gets
  `SIGTERM` at a random moment of its first 2.5 s, as at a logout right after
  login. `gui-quit-dialog.sh` quits with a GTK dialog open.
- **memcheck**: `gui-scenario.sh`, `gui-mimeicons.sh`, `gui-drag.sh`,
  `gui-images.sh` and `gui-banks.sh` under `valgrind --tool=memcheck` with
  `--fair-sched=yes`, then a leak check. `tests/memcheck.supp` holds the
  suppressions for the runtime, each with its reason, and
  `tests/memcheck-report.py` separates errors in DOpus code from errors in
  the runtime. The part passes when Valgrind counts no errors, definite leaks
  included. Running `--only memcheck` builds the same clipboard, drag and
  drop, and pixel counting tools as a full run.
- **fonts**: `tests/linuxfonts-test.py` checks `linuxfonts.py` with stand-ins
  for gsettings, fontconfig and xrdb; then DOpus starts through `run-dopus`
  with fixed fonts, and `probes/fonts.c` and screenshots check what the
  runtime and the listers get. It runs last, as it changes the font
  preferences of the run directory.

## GUI tests

The tests run in this order and share one DOpus: most of them continue from
the two listers `gui-scenario.sh` opens, so keep `scenario` first in a subset
and add the test that precedes the one you check.

| Test | What it checks |
| --- | --- |
| `startup` | desktop visibility during the first drive icon lookup, the tiled background and drive icons (runs on its own) |
| `lister-session` | open listers come back after a restart (runs on its own) |
| `scrollbars` | scroll bars of a GTK theme in the lister borders and in an icon group (starts through `run-dopus`) |
| `lister-look` | the look GTK drawn by DOpus with `DOPUS_GTK_LISTER=opus`, with a light and a dark theme: row height, clicks on the middle, the first and the last line of a row, the space before an entry (in both lists of a dual lister), the mark of the keyboard selection, the status text after a resize, the preview separator; the colours of rows, field titles, path field and scroll bar; a change of the theme and of Look of listers while DOpus runs, also in the view by icon and the dual lister (starts through `run-dopus`) |
| `update` | the check for a new version against a fake GitHub: the request, one bubble per release closed after 30 s, a click opening the release page, the ETag and 304 after a restart, an hour between checks, the Environment option (starts DOpus itself) |
| `priority` | DOpus, its threads and helpers in a scope of the user's systemd with the highest CPU weight, from a shared cgroup and from a scope of its own; a program of the user in a scope of its own (starts through `run-dopus`; skipped without the user's systemd) |
| `scenario` | a second lister, copy with dates, delete (also of names with `:`), makedir, tar and LHA extraction with dates and permissions, comments longer than a file can have, Skip and Skip All, Replace All over a read-only file, conflicting file and folder names, preservation of existing files after a cancelled ZIP password prompt or an encrypted 7z error, an entry opened from an archive beside a file of its name in `/tmp`, the type-ahead field |
| `replace` | the replace requester and its keys, Keep Both, Replace If Newer, Pause and Resume in the progress window |
| `dialog` | requesters as GTK dialogs over their lister |
| `rename` | renaming with and without the `.info` file |
| `stress` | scrolling 400 files, a lister moved over another |
| `mimeicons` | previews and theme icons in icon listers, the mouse wheel there, also with Ctrl |
| `iconkeys` | a lister in icon mode: selecting an icon by typing its name (the same letter again, spaces, Backspace, Polish letters) and opening it with Return |
| `autosnapshot` | Auto snapshot icon windows: off by default; a moved or resized icon window stored when it closes, is iconified (a double-click on its icon opens it again), shows another directory or changes to names, and opened there again; nothing written for an untouched or zoomed window or the change to Icon Action; a dragged icon stored in its `.info` with its picture unchanged or, on the desktop, in the position list, never in a new `.info` and not from the Cache List; the places of other directories, also of one whose name differs only in case, and one record for an icon of a program with a long name |
| `copy-stress` | a background copy of 968 files while shell commands change both directories |
| `devlist` | the device list shows the places of a Linux file manager and the capacity of volumes |
| `open` | double-click, Open With, Copy Path, the path field with Linux paths (`/`, `~`, `..`, history), Wine, pop-up menus above a panel |
| `ramdisk` | `RAM Disk:` as a host directory shared with Linux programs |
| `desktop` | the XDG desktop directory on the DOpus desktop; a file there opened by typing its name; the view of a lister opened from a desktop folder: names, the choice of the Environment, and the view Save Layout stored for the directory |
| `themeicons` | icon theme images on the desktop for objects without an icon |
| `media` | a medium mounted under `/mnt`: hidden from the Environment, its Information and GTK icon editor with the image of the desktop, its menu and Eject (needs user and mount namespaces) |
| `label` | a new name for a medium under `/media/<user>/` through UDisks2, Volume to read for a disk under `/mnt` (needs user and mount namespaces) |
| `preview` | stable panel geometry, empty and unsupported previews, distinct icons beside unselected EXE files, Windows bitmap icons with Wine available, wrapped file types, folder icons and details, X11 DAMAGE checks for redraws of changed folder values only, mixed selections with images and named pipes, resizing and resetting the last column, MP4 playback, pause, seek, a file menu during writes, a paused movie whose file grows, scrolling, divider, narrow mode, live Environment changes, Move of a folder Preview is still counting (no requester), and the entries of an LHA and a 7z archive: an image, a movie, a folder with the counts it has on the disk, an encrypted entry without a password prompt, and a file system that blocks archive previews |
| `images` | PNG and JPEG in the toolbar, in Show and as icons, ILBM decoding (`dialog-ilbm.c`), actual size, zoom, fit and fullscreen in Show |
| `gone` | directory removal, redundant reads, unnecessary redraws of the status row and collapsed preview button, a growing file size without redrawing the other rows, menu access during continuous writes and the final file size |
| `execute` | Execute Command, the Terminal button, the `Linux` command, NewShell |
| `eliza` | the Eliza console |
| `menus` | file menus after selection and slight pointer movement, clock, Dual Lister, Print and Format, the Lister menu open while Use of the Environment changes the listers, the directory of a lister in the terminal and in VSCode from its background menu, after a separator |
| `resize` | the size gadget and the size in the title |
| `wrap` | long names broken into rows |
| `longnames` | Linux names beyond 107 characters; UTF-8 names with the `pl` layout: AltGr+a in an in-place edit and in the path field, sorting without case, Copy Path to a clipboard without `STRING`. An X server that ignores the layout skips the AltGr steps |
| `copy-tree` | Copy of directory trees with Linux names: case, AmigaDOS pattern characters, long and deep names, UTF-8 and Latin-1, links, 3000 files, names with `:` |
| `copy-safe` | Copy and Move of a link onto the file it leads to, drawers whose names differ only in case, a file of `/sys`, the memory a large file takes, a copy and a script of a button bank that do not fit on the disk (needs user and mount namespaces) |
| `hidden` | hidden files and their opacity, Ctrl+H and `Set HIDDEN` |
| `select` | Select by size and kind, Today, Yesterday and Tomorrow in the date column, Back and Forward of a lister |
| `checksum` | the Checksums window: the sums, Compare and Copy |
| `trash` | Delete into the Trash, its `.trashinfo`, `RAM Disk:` and the option for permanent deletes, the Trash in the device list, the Trash icon on the desktop (empty and full image, open, drop, Empty Trash with its progress bar over the icon), the Trash view (a list of names, View As Icon kept for the next view, sections per disk sorted on their own, Select All, Restore Selected Items with Keep Both, Delete of the selected items after a question while another lister is the source, and of that lister's file once it is active, Delete with the name of a file while an item is selected there, the Empty Trash button, an open view emptied by Empty Trash of the desktop and showing a restored item deleted again in another lister, with its selected item still selected) and the age limit of the Environment. The steps with two sections need a Trash of the user at the top of another mount, made by the administrator (such as `/.Trash-<uid>` with mode 0700), and are skipped without it |
| `remote` | directories, files and commands from `run-dopus` and `gio launch`, Open directories of other programs, FileManager1 |
| `sort` | directories kept A to Z while the files sort by date, also after a reread, a new entry and in the List Format editor; hidden entries above, below or mixed with the others, also in a reversed list and for a new file |
| `colours` | colours of files: set and cleared on one and several files, after a reread, a restart, Rename, Move and Delete, in a second lister and from the pop-up menu |
| `info` | Get sizes and the Information dialog, the space of a disk as a pie, Cancel, Save and reopen in the GTK editor for Amiga icons |
| `access` | Linux permissions in the Access column: in-place edits with digits, `s`, `t`, Escape and Backspace, and the Protect window (Special, All users); a date with a long rest of the line in DateStamp |
| `shell` | shell lines made from AmigaDOS instructions, with names quoted for the shell (also names with `:`) |
| `shell-batches` | selections split over several shell commands |
| `filereq` | the GTK file chooser |
| `drag` | drag and drop with Linux programs (`tests/xdnd-peer.c`), directories of another lister opened by a resting drag |
| `hotkey` | a global hotkey while another program has the focus |
| `focus` | the lister with the X focus is active and takes the keys, also when the focus comes while a title is held or a path field is open |
| `dialog-input` | keys and text in the GTK helper, values shown as text, the disk pie, the name of a disk through UDisks2 |
| `windows` | listers among other X11 windows, which stay in front when a tooltip, a menu or another lister closes behind them (only with `--wm`) |
| `frames` | the look Mixed: window frames of the desktop; icon windows in them stored by Auto snapshot only when the user moved them, never maximised (only with `--wm`) |
| `gtk` | GTK listers, row selection by click (also on the first and the last line of a row), the time DOpus takes to answer a click (`tests/click-latency.c`), clicks that draw nothing in its hidden window, a click while DOpus sorts the list, sweep and frame, sorting, history after repeated visits, Parent and cancelled clicks on the left edge, Copy Path after the helper changes or the lister closes, file clipboard menus, cut icon opacity, keys, menus, requesters, file colours, wrapped names and editing, visible picture and folder previews, individual EXE icons in the list, PNG icons in Windows executables, wrapped file types, Trash buttons, drag between lists, return to a DOpus window for icons and without the helper, then the looks Mixed and Amiga |
| `places` | the Device List editor, directories with `:` in their names, GTK bookmarks and updating Recent on entry |
| `environment` | the GTK Environment editor, saving and reloading the preview setting, Terminal page, colours and fonts switch, the three looks of listers, Set... of Default Format, the codes of Status Text, Test of a sound, the option Auto snapshot in environments saved by earlier versions, on AROS and since then |
| `banks` | the GTK editors of banks and file types; an icon group as a GTK panel and as a window of DOpus, with typed names, the mouse wheel and a dragged icon stored while the window of the group keeps its place |
| `ftp` | the FTP bank and its GTK windows |
| `ftp-transfer` | Copy of a 48 MB file from and to an FTP server (`tests/ftp-server.c`) whose replies come 50 ms late, Try Again after a refused data connection in both directions, Move of a directory with an empty file both ways, also when Skip leaves that file out, `FTPQuit`, also for a lister of the root directory of the server and for one that has lost its connection, with and without "Retry lost connections", the saved options in the first connection, Move to a full disk, after a lost connection and after a reset one, which keep the file on the server, and `FTPQuit FORCE` in the middle of a Move, which keeps the source in both directions |
| `scripts` | the GTK Scripts editor; the Function Editor of `EditCommand`, also the Intuition one, which opens again after an environment is loaded |
| `clipboard` | Cut, Copy, Paste (from clipboard), selection opacity, file URIs and images (`tests/clipboard-peer.c`) |
| `dual` | a dual lister opened without listers, a Linux path typed into a panel and shown in both path fields, a directory made in its other panel going in by name, the Empty Trash button of the Trash view in a panel, and that view showing a file the other panel deletes, an archive opened in one of two panels with the same directory, and Save Layout with both panels |
| `tray` | the icon in the tray of a panel that comes up later and again: its picture and menu, New Lister, Environment..., About..., Quit... with Cancel, a click on the icon with listers (behind another window with `--wm`) and with none (runs last) |

Helpers: `lib.sh` holds the shared steps, `windows.sh` finds DOpus windows,
`xwdlines.c` measures rows and colours in screen dumps, `damage-watch.c`
counts redraws, `tray-watcher.c` plays the tray of a panel on the session
bus, `udisks-fake.c` plays UDisks2 on the system bus of the run,
`update-fake.c` plays GitHub's list of releases on 127.0.0.1 and the
bubbles of the desktop on the session bus, `ftp-server.c` serves
a directory by FTP on 127.0.0.1, and
`bank.py`, `lha.py`, `pictures.py`, `theme.py` and `mountns.py` make
fixtures.

## Sanitizers and packages

`--sanitize thread` or `--sanitize address` with `--only gui` runs the GUI
tests on the sanitizer build of that name ([Diagnostics](#diagnostics)); any
sanitizer report fails the run. In thread tests only, `tests/tsan-pango.c`
annotates successful GLib trylocks in Pango and their matching unlocks so
ThreadSanitizer can track access to the shared text shaping buffer.
`tests/tsan.supp` covers the Pango font thread and glibc's private
`tzset_internal` lock.

`--deb <package>` unpacks the package read-only and runs DOpus from the
directory that `linux-opus` makes for the user, reachable as `run` in the
work directory. To remove that work directory by hand, make it writable
first (`chmod -R u+w`).

`tests/deb-chroot.sh <package> <new work directory>` installs a package on a
clean Ubuntu 24.04 without root, in an ubuntu-base chroot inside a user
namespace. It starts Linux Opus on Xvfb, checks `dpkg --verify`, an upgrade
that keeps the user's settings, lintian, every way of answering the autostart
question, and that removal takes the files away. Results go to `results` and
logs to `logs` in the work directory.

## Copied code

`tests/cpd.sh` looks for copied code with PMD CPD 7.26.0 (downloaded into
`.build/tools/pmd` and checked by SHA-256; needs Java): C at 100 tokens,
Python at 50, production code and tests scanned apart, `.c` files only and
`third_party` skipped. It lists the duplicate groups and the share of
duplicated tokens per area, keeps XML reports in `.build/cpd` and exits with
1 when it finds a group. A change should add no group.

## Diagnostics

- `make x86_64-axrt all AXRT_SDK=... SANITIZE=thread` (or `address`) builds
  into `bin.x86_64-axrt-thread` (or `-address`).
  `SANITIZE=thread axrt/prepare-run.sh <AxRT work> <new directory>` prepares
  a run directory from it; its `run-dopus` preloads the sanitizer runtime and
  starts DOpus through `setarch -R`, because the ThreadSanitizer of GCC 13
  cannot map its shadow memory with 32 bits of mmap randomisation.
  ThreadSanitizer runs with `detect_deadlocks=0` (the runtime's start-up
  reports two lock order inversions in every program), AddressSanitizer with
  `detect_leaks=0`; `TSAN_OPTIONS` and `ASAN_OPTIONS` come after these and
  win. `ASAN_OPTIONS=halt_on_error=0` reports every error of a run.
- `DOPUS_IPC_WATCHDOG=<ms>` makes every synchronous IPC command that waits
  longer print the chain of DOpus processes waiting for each other and
  whether it closes into a deadlock. It polls every 100 ms, so DOpus slows
  down.
- `AXRT_FORBID_DIAG=<ms>` (a change of `alt-runtime-dopus`) prints
  `Forbid()` sections held or waited for longer than that, with the calling
  address.
- `AXRT_START_WATCHDOG=<ms>` (a change of `alt-runtime-dopus`; default
  60000, 0 turns it off) watches the start of every AxRT program. When the
  program has not reached its own code after that time, the runtime writes a
  report to stderr and to `$XDG_STATE_HOME/axrt/start-<program>.txt`
  (`~/.local/state/axrt` without `XDG_STATE_HOME`), and the program keeps
  running. The report names how far the start got: the kickstart module
  being loaded or initialised, the DOS boot, or the preparations before the
  program. It lists the holder of the `Forbid()` lock, every task with the
  signals or the semaphore it waits for, and every thread with its system
  call and the code addresses on its stack, as module+offset for
  `addr2line`. Those addresses come from a frame pointer walk over the
  stack, so a stale value can now and then show up as a frame.
- `run-tests.sh` sets the watchdog to half of the start limit. When DOpus
  shows no lister in time, `tests/hang-dump.sh` writes the state of its
  threads, their stacks from `eu-stack` and the memory map to
  `<log>-hang.txt`, and copies the watchdog report next to it. On Ubuntu a
  process may trace only its own descendants (`kernel.yama.ptrace_scope=1`),
  so the script runs `eu-stack` through `sudo` when sudo asks no password.
- Helgrind sees the runtime's semaphores and spinlocks through annotations
  when the runtime was built with `valgrind/helgrind.h` (`valgrind` is in the
  package list of `build-all.sh`).
