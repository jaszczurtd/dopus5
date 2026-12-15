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

`build-all.sh` performs a clean build:

1. AxRuntime from the submodule `third_party/AxRuntime`, the fork of
   `deadwood2/AROS` (branch `alt-runtime`) that holds the changes of the
   port. The script copies its files to `$WORK/AROS` and builds the debug
   variant there (`--target=runtimelinux-x86_64 --enable-debug`); the
   submodule itself stays untouched.
2. xadmaster.library and its headers built from
   `aros-development-team/contrib` (`workbench/libs/xad`, commit
   `a164e1ce270da2e4fda9480d61f7e73f7a11efb6`, `make xadmaster-library`).
3. DOpus5 from this repository: `make x86_64-axrt all AXRT_SDK=<Development>`.
4. `check-symbols.sh`: undefined symbols that neither libaxrt nor the Linux
   libraries it loads provide.

```sh
git submodule update --init --depth 1 third_party/AxRuntime  # once, after a clone
axrt/build-all.sh --install-deps     # apt packages, then the build
WORK=/path/to/work axrt/build-all.sh  # default work directory: ~/axrt-work
```

`bootstrap.sh` in the top directory wraps the whole chain: the missing
packages of `build-all.sh --print-deps` (apt through sudo, after a
question; `--yes` skips it, `--deps-only` stops there), the submodule,
`make-deb.sh` and a portable `linux-opus-<version>.tar.gz` of the
`prepare-run.sh` directory, all in `<work>/packages`.

In a git checkout without the submodule, `build-all.sh` runs that
`git submodule update` itself. Besides the build logs, `$WORK/logs`
receives `portssources.sha256` (sources fetched by the AxRT build) and
`versions.txt`: the commit of the submodule (with "with local changes" when
its files differ from it), a checksum of its files, the AROS-Contrib commit,
the compiler and the system. `--reuse-runtime` keeps the runtime that
`$WORK` holds when it comes from the same files; `--install-missing`
installs only the packages that are missing. Neither option lets apt remove
a package (`--no-remove`): a conflicting one, such as a cross gcc with
`gcc-multilib`, stops the build until it is removed by hand.

The fork adds `Procure()` and `Vacate()` to exec.library so DOpus
can run one environment load at a time. It also fixes requester activation
(`DoActivateGadget` must pass its
requester to `GetGadgetLeft/Top`), the USERSYS helper fixes (quoted paths,
failure propagation and a `Locale` directory) and the host filesystem date
fix from mainline AROS (without it a date that Copy or Move sets can land
one hour early). The features and fixes of the port that need the runtime:

- exec for real parallel tasks: semaphore, port and list fixes from mainline
  AROS, `Forbid()`/`Permit()` as a global lock with waiters ordered by
  priority, task fixes, the allocator lock;
- `WhichLayer()` on a screen's LayerInfo through X11 (drop targets);
- `ChangeWindowBox()` that moves and sizes the X window through the window
  manager, as `MoveWindow()` does (a button bank grows with a larger font),
  and moves, resizes and closes that go straight to the X server when no
  window manager runs;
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
- keys whose release went to another X11 program are released on the next
  focus change (after Alt+Tab of the window manager, Alt stayed held and
  letters came out as Alt characters);
- the Volumes list of a file requester shows the places a Linux file
  manager shows: the volumes (ROOT:, RAM Disk), HOME: and the non-binding
  assigns DOpus makes for the XDG user directories and the media, not the
  assigns of the runtime (C:, LIBS:, DEVS: ...);
- `RAM:` as an emul-handler volume "RAM Disk" on a directory of the host
  that the AxRT programs of the user share (`AXRT_RAM_DIR`, else
  `/dev/shm/axrt-ram-<uid>`; `ram-handler` when the directory is not safe
  to use), C stdio paths into it, and a clipboard.device that keeps whole
  clips when several programs share its directory;
- memory that `DeletePool()` frees together with its pool (DOpus frees its
  memory handles that way), and windows that free their Layer_Info when
  they close;
- Valgrind support: a linker script whose output section Valgrind accepts
  (otherwise it reads no debug information from AxRT objects), stack
  switches registered with Valgrind, and fixes for the uninitialised reads
  and leaks memcheck found in exec, oop, icon, gfx and dos.

To test a modified runtime, change the files in `third_party/AxRuntime`
and run `build-all.sh`: it builds the submodule as it is, local changes
included. To keep a change, commit it in the fork (branch `alt-runtime`),
push it, and commit the new submodule commit in this repository:

```sh
git -C third_party/AxRuntime commit -a -m "fix(...): ..."
git -C third_party/AxRuntime push origin HEAD:alt-runtime
git add third_party/AxRuntime
```

To take a commit pushed to the fork from another clone:
`git submodule update --remote third_party/AxRuntime`.

An existing AxRT build can be reused directly:

```sh
cd source
make x86_64-axrt all AXRT_SDK=<axrt build>/bin/runtimelinux-x86_64/AROS/Development
```

Results land in `source/bin.x86_64-axrt`: `DirectoryOpus`, `dopus5.library`,
20 `*.module` files, `DOpusRT5`, `LoadDB`, `viewfont` and `LoadDOpusLib`.

## Debian package

`axrt/make-deb.sh` makes `linux-opus_<version>_amd64.deb` in one go and
ends with a status line, `make-deb: PASS <package>` or
`make-deb: FAIL (<step>)`, and exit status 0 or 1:

```sh
axrt/make-deb.sh --work "$HOME/axrt-work"
sudo apt install "$HOME"/axrt-work/deb/linux-opus_*_amd64.deb
linux-opus
```

The script runs `build-all.sh`: apt installs the build packages that are
missing (through `sudo`), AxRuntime gets built from the submodule (a
runtime that `--work` already holds from the same files stays, unless
`--clean-runtime`), and DOpus5 is built clean. Then it packages the run
directory of `prepare-run.sh` and checks the package. `--out` chooses the
output directory (default `<work>/deb`); a new package replaces the old ones
there. `DEB_MAINTAINER` ("Name <address>") sets the maintainer.

The version comes from `axrt/version` and the release tags
`linux-opus-v<version>`: `0.1-1` on the commit tagged `linux-opus-v0.1`,
`0.1+3.g1234abc-1` three commits later, `0.0+git.1234abc-1` before the
first release, with `.dirty` for uncommitted changes, so each build
upgrades the one before. A tag that does not match `axrt/version` stops the
script.

A release takes one command, `axrt/make_release.sh` (or
`axrt/make_release.sh 1.0` for a version of your choice): with a clean
tree it raises the revision in `axrt/version`, commits it, tags the commit
`linux-opus-v<version>` and pushes the branch and the tag to origin. The tag
starts the GitHub workflow `linux-opus-deb` (`.github/workflows`), which
runs `make-deb.sh` on Ubuntu 24.04 and publishes the package as a release;
the workflow also runs by hand (Actions, "Run workflow") and then keeps the
package as an artifact. While the fork is private, the workflow fetches the
submodule with a read-only deploy key of the fork (its private half in the
repository secret `AXRUNTIME_DEPLOY_KEY`) or with a token that may read the
fork (secret `AXRUNTIME_TOKEN`), so `make_release.sh` first checks that
the fork's origin has the submodule commit. It caches the AxRuntime build
until the submodule commit or `build-all.sh` changes.

The package installs the program, the runtime and the default settings in
`/usr/lib/linux-opus`, the command `linux-opus`, a menu entry, an icon and a
manual page; apt brings the libraries it needs (GTK 3, libarchive, X11,
pango). The binaries keep their symbols, so stack traces stay readable.

The X11 driver opens `libXxf86vm.so.1` at startup. The Debian package
requires `libxxf86vm1` explicitly. For a portable installation, make sure
the system provides this library too.

Both packages carry the build system's JPEG library and its notices in
`lib/jpeg/`. Only `jpeg.datatype` searches that directory. A build from
Mint with `libjpeg.so.8` can therefore open JPEGs on Debian with
`libjpeg.so.62`. Rebuild the packages to pick up libjpeg updates.

`prepare-run.sh` checks that the ELF stack in `exec.library` is read/write.
If the check fails, rebuild AxRuntime from the current submodule. An older
build can request an executable stack, which prevents startup on glibc 2.41.

The installation is read-only, while DOpus and the runtime write into the
directory they run from. So on its first start `linux-opus` makes the
user's run directory, `${XDG_DATA_HOME:-$HOME/.local/share}/dopus5`:
links to the runtime and the library directory in `/usr/lib/linux-opus`,
and copies of everything under `DOpus5`, of `USERSYS` and of the icon sets.
AxRT does not load a module through a link inside its path, and `DOpus5:`
is the directory of the program itself, so these are copies. A new version
of the package replaces the program, its libraries, modules and help in that
directory; the settings (button banks, filetypes, environments, `USERSYS`)
belong to the user and stay. The default Environment stays in
`~/.config/dopus5`, shared with run directories of `prepare-run.sh`. To
start again from the default settings, quit Linux Opus and remove
`~/.local/share/dopus5`.

Each Linux user can run one instance of Linux Opus at a time. The
installed launcher, portable launcher and direct start of DirectoryOpus
share the same lock. Close the running copy before starting another
profile or version.

The installation asks whether Linux Opus starts when a user logs in (no
by default, and without a question in a non-interactive installation). Yes
puts the menu entry into `/etc/xdg/autostart`, which starts it in the
session of every user; `sudo dpkg-reconfigure linux-opus` asks again. A
user decides for themselves with **Start at login** on the Startup tab of
Session in the Environment editor in GTK. The option writes the user's entry,
`~/.config/autostart/linux-opus.desktop`, which wins over that of the
system: a copy of the menu entry when it is on, a copy with `Hidden=true`
when it is off and the system starts Linux Opus, and no entry when neither
starts it. A user who never changes the option follows the system. The
startup programs of the desktop (Startup Applications of MATE) work with
the same entries: turned off there, the option shows it off too.

`sudo apt remove linux-opus` takes the system autostart entry away and
leaves the user directories in place; the menu entry has
`TryExec=linux-opus`, so a user's autostart entry left behind starts
nothing. `sudo apt purge linux-opus` also forgets the answer.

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

`run-dopus` loads and saves the default Environment at
`${XDG_CONFIG_HOME:-$HOME/.config}/dopus5/Environment/default`. Builds
launched by the same user share the Environment settings and the layout
saved with them. On first launch, the launcher copies the default from
the selected run directory. Launch your existing build with the updated
launcher and binary, or copy its `DOpus5/Environment/default` to the profile
before launching a new build. Button banks, filetypes and AxRT preferences
continue to use the run directory. Set `DOPUS_PORTABLE=1` to keep the
Environment there as well. You can also pass `ENVIRONMENT=<AmigaDOS path>`
to select a specific file.

On a normal exit, Linux Opus remembers the open listers for the current
Environment, including their directories and window sizes. Closing every
lister before quitting starts the next session with the desktop alone.
**Settings / Save Layout** saves the layout that **Load Environment** opens.
**Default Lister Size** sets the size of new listers.

The bundled runtime opens local file and folder choosers in GTK by default.
Ctrl+L opens the location field. Save asks before overwriting an existing file.
When a requester offers a **Pattern** field, use **Apply** or press Enter
in that field to update the filter using AmigaDOS pattern syntax.

Copy, Move and the Environment file actions accept absolute Linux paths up
to 4095 bytes, including the file name. Copy and Move also need room to add
the file name to the destination. The chooser checks the receiving field's
capacity before closing. ASL handles font and screen mode selection,
AmigaDOS-only locations and file requests that need ASL event hooks.

To start DOpus after logging in, turn on **Start at login** on the Startup
page of the Environment editor in GTK. It copies `dopus5-axrt.desktop` of
the run directory into `~/.config/autostart/`; turned off, the copy goes.
The entry names the run directory by its absolute path; `run-dopus` writes
it again when the directory has moved, so turn the option off and on after
moving it. The option needs `run-dopus`,
which tells DOpus the entry: DOpus started some other way leaves the
Startup tab out.

DOpus writes with the fonts of the Linux desktop. Before the runtime
starts, `run-dopus` runs `linuxfonts.py`: it reads the interface font and
the fixed-width font of the desktop (gsettings of Cinnamon, MATE or GNOME,
otherwise fontconfig's `Sans` and `Monospace`), finds their files with
`fc-match` and writes AxRT outline fonts for them into the run directory,
`USERSYS/Fonts/Linux Desktop.font` and `Linux Monospace.font`, which point
at the font files of the host. The font preferences of the runtime then name
them: Linux Desktop for the title bars, menus, requesters and the bars of
the listers, Linux Monospace as the system font. The size follows the point
size of the desktop at its DPI, a variable font comes in the named instance
the desktop asks for, and the glyphs map through ISO-8859-2, so the Polish
letters show. A change of the desktop fonts applies at the next start.

The scroll bars in the window borders look like those of the GTK theme of
the desktop and stay on the screen. Before the runtime starts, `run-dopus`
has `dopus-dialog --scrollbar-theme` draw the bar, its slider (normal,
pressed, in an inactive window) and the corner between the two bars as GTK
draws a scroll bar that does not overlay the content, into a copy of the
AxRT skin in `~/.cache/dopus5/skins`; the runtime takes that copy from
`AXRT_THEME`. The bars are a little thinner than the borders of the AxRT
skin (20 pixels instead of 24), the borders take their width and the bars
fill them, the slider is never shorter than the theme allows, and arrows
show only with a theme that has stepper buttons. The size gadget is the
corner between the bars with the resize grip GTK draws in the colours of
the theme. The bar between the panels of a dual lister looks the same. A new
theme applies at the next start. With an `AXRT_THEME` of its
caller, or when the copy fails, `run-dopus` leaves the skin of AxRT.

The file list, the icons, the button banks and the Start menus follow
**Fonts of the Linux Desktop** on the Fonts and Frames tab of Appearance in
the Environment editor. A new configuration has it on (DOpus turns it on once
for an environment): they write with the screen font, Linux Desktop, and
the fonts the configuration names for them wait for the option to go off.
A change applies after Use or Save, to the Start menus when they open
again (at the latest at the next start). With the option off, the **Font**
field on the Lister Display page picks the lister font from the outline
fonts of Linux, as the icon fonts do. At startup, `run-dopus` reads
the switch from the shared Environment. In portable mode it reads
`USERSYS/Prefs/Env-Archive/dopus/LinuxFonts` in the run directory. With the
switch off, the next start uses AxRT fonts for title bars, menus and
requesters too.

In a text lister, hold the right mouse button over a file or directory
and choose **Copy Path** to copy its absolute Linux path. Drag across text
in an Opus field to select it. **Ctrl+C** and **Ctrl+V** use the Linux
clipboard. **Ctrl+A** selects the whole field. To paste a mouse selection
into another Opus field, focus the field and click the middle button.
Hold the right mouse button over the path field of a lister for **Select
All**, **Copy** (the text you selected while editing the path) and **Copy
Path** (the Linux path of the drawer).

Linux names hold UTF-8, and the file list, the lister titles and the path
field show them that way. An in-place edit of a name (middle button on the
entry) and the path field move over and delete whole characters, and a key
beyond ASCII goes in as the character the font shows for it.

A name longer than its column breaks into rows (**Name rows** on the Lister
Display page of the Environment), a name with no space or punctuation at
the end of the column. **Sizes in units** on the same page shows the Size
column in KB, MB, GB and TB of 1024 bytes (2.6MB, 1.5GB) instead of bytes.
**Show hidden files and folders**, also there and off by default, shows
names starting with a dot. Their text and icons have the **Opacity (%)**
beside the option, 30 percent of their colour by default, in name and icon
listers; at 0 only the background shows, and a selected one has full
colour. Another opacity only draws the listers again, so their selection
stays. On Linux this setting replaces the Hidden filter of a lister
format.

Many windows open as dialogs of the desktop, drawn by `dopus-dialog`, a GTK
3 helper in the run directory: the Environment editor (**Other pages...**
opens the classic editor for the settings it does not show yet), the File
Types, User Menus, Hotkeys and Scripts lists, Function Editor, Key Finder,
About, Disk Info, Protect, Select, Search, Execute Command, the Settings
clock, progress and status windows, simple requesters and selection lists.
Requesters can ask for text or an integer, recall previous entries or include
a file chooser. A selection list can include a directory field and switches.
Without the helper, DOpus can use its own windows. Alt and the underlined
letter press a button. When two buttons of a dialog mark the same letter,
the first keeps it.

Read, ANSIRead, HexRead and SmartRead use a GTK text viewer for local
files up to 16 MiB. Ctrl+F searches the displayed text, F3 repeats the
search and Shift+F3 searches backwards. The Hex switch changes the display
to byte offsets, hexadecimal values and printable characters. Show opens
PNG, JPEG and other formats that GdkPixbuf can decode and provides zoom
and fit controls. The original viewer can open IFF pictures and ANIM
animations. Configure opens the List Format editor in GTK.

With **Linux desktop frames** on, standalone button banks and icon groups
open in GTK. Drag the grip at the top of a bank to move it. Click the pencil
at the right end to edit that bank in the classic layout. Right-click the
grip or press Shift+F10 to open the Actions menu. Bank buttons keep their
configured colours and have raised edges that reverse when pressed.
**Borderless buttons** removes the edges. Empty cells show the desktop.
A compact bank grows to fit its labels and rows. If the full bank fits
within the monitor work area, it opens without scrollbars.
A button can run its function on several dropped files
from one directory. Drop files from different directories separately.
An icon group accepts local files as shortcuts and opens them with a double-click.
Its Actions menu can snapshot the window or remove selected shortcuts.
**Arrange Icons** brings up the classic group layout for manual placement.

The FTP address book, connection and site forms, default and custom options,
lister format, and permissions editor open in GTK. The **Address book action**
list includes import, export, sorting, moving or duplicating a site, and
connecting in the source lister. Dragging FTP sites onto the desktop or
into editors is available in the classic address book.

The Environment editor opens at 900 by 700 pixels, or smaller to fit within
90% of the monitor's work area. Its page list holds groups: Lister,
Appearance, Icons, Desktop, Devices and Places, Files, Programs and
Session show their pages as tabs, Locale and Miscellaneous come last on
their own. **Ctrl+Page Down** and **Ctrl+Page Up** switch the tabs of the
group shown, also from the page list. The page list and the settings each
show a scrollbar whenever their contents extend beyond the window. The
scrollbar stays visible while the pointer is elsewhere. The search field
under the page list (**Ctrl+F**) of this and other dialogs with pages keeps
the pages and settings whose names, or the name of their group, contain
the typed text.

Listers, the functions that work in them and the windows these open always
run at priority 19, the highest in DOpus. The Priority page of the
Environment sets only the main process, at most 18.

In **Project -> Key Finder**, press a shortcut to see where it is assigned and
which instructions it runs. The shortcut is captured while the finder has
focus. To enter a shortcut by name, select **Type shortcut** and press Enter
after typing it. Tab moves from capture to **Type shortcut**. Modified Tab,
Enter and Escape can be looked up like other shortcuts.

In **Settings -> Scripts**, select an event and choose **Edit** to open the
Function Editor. Choose **Linux shell command** to run an instruction through
`/bin/sh`, or **DOpus command** for an internal command. **AmigaDOS script**
runs through AxRT's `Execute`. For **Workbench program**, keep the AxRT
executable and its Tool icon in a regular Linux directory accessible
through `ROOT:`. AxRT's loader rejects executables on `RAM:` (DOS error
305). ARexx instructions require an installed `RX` interpreter. Disk events
marked **AxRT disk** come from the runtime's disk notifications. Mounting a
Linux file system does not trigger those events.

Applying an unrecognised DOpus command switches the instruction to **Linux
shell command**. Clearing an instruction removes its row. **Export text**
asks before replacing an existing file. **Environment / Terminal / Max. line
length** limits the expanded command in bytes. At the default of 512, an
instruction that expands beyond 512 bytes stops the function. Increase the
limit to run longer commands.

While you drag a lister's sizing corner or window border, its title shows
the current size in pixels, for example **(800 x 600)**. Releasing the
mouse restores the usual title.

Information on a file or drawer of the Linux file system (the pop-up menu
of a lister or a desktop icon) opens a dialog of the desktop as well. It
shows what Linux knows of the object: its type, location, size, dates,
owner, group, file system, free space and permissions. For a drawer it
checks a budget of one and a half seconds between entries. It says "at
least" when the time runs out or part of the drawer cannot be read. Three
choices there set the access of the owner, the group and others, and OK
writes the new permissions. For a selected disk, **Icons -> Information**
shows its Linux device, file system, location, capacity, used and available
space, and access mode. Choose **Edit icon...** there to edit the disk's
`Disk.info` in the root of the selected volume. Files and drawers with their own `name.info` open directly in
the icon editor.

DOpus quits as after **Quit** (without the requester) on `SIGTERM`, on
`SIGINT` (Ctrl-C in the terminal that started it) and on `SIGHUP`. File
requesters still open then end as with Cancel, and no new one opens, since
nobody can answer them at a logout. Started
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
the volume icons and, like the desktop of a Linux session, the files of the
XDG desktop directory (`XDG_DESKTOP_DIR` in `user-dirs.dirs`, else
`~/Desktop`): DOpus makes it the desktop folder the first time it runs on
Linux, unless the environment names another one. A volume icon snapshot on
the desktop keeps its position
in `DOpus5:System/position-info` instead of writing `Disk.info` into the
volume's root (`ROOT:` is the read-only `/`, and media should not get
`.info` files).

Desktop files show the previews used by the Linux file manager. Linux Opus
reads valid freedesktop thumbnails and asks the system thumbnailer to create
missing previews in the background. This includes photos and, with a PDF
thumbnailer installed, PDF pages. It follows the file manager's preview
preferences. A readable Workbench `.info` with a valid icon takes
precedence. If it is damaged or unreadable, Linux Opus shows the preview.

In a lister, choose **Lister > View As > Icon** from the screen menu, or
right-click the directory background and choose **View As > Icon**. New
listers include files without `.info` icons by default. **Show All** switches
between all files and files with icons. The first icons appear as the lister
loads them. It arranges files by name and keeps icons you have positioned
yourself.

Photos show the image, movies show a frame, and text files show their first
characters. The Debian package installs `ffmpegthumbnailer` for video
previews. Listers can sample a frame on a mounted network share even when
desktop previews are set to local files only. The desktop's **Never**
setting also turns off lister previews. A valid `.info` takes precedence,
and files without a preview keep their usual icons. Choose **View As >
Name** to return to the file list.

Double-click the DOpus backdrop to open a lister. Linux files are available
through `HOME:` and `ROOT:`. `RAM Disk:` is a directory in the memory of
Linux, `/dev/shm/axrt-ram-<uid>` (or the directory in `AXRT_RAM_DIR`): the
AxRT programs of the user share it, Linux programs see its files, and it
empties when the computer restarts. The runtime takes only a directory of
the user with mode 0700 that is not a link, inside a directory that other
users cannot change (or one with the sticky bit, as `/dev/shm`), and makes
it when it is missing; otherwise `RAM:` stays memory of each program and the
device list and the desktop hide it. With the default `RemoveIPC=yes` of
systemd-logind, logging out of the last session of the user empties it too.
DOpus works in your home directory: a file requester that has no drawer of
its own opens there (the directory DOpus starts in holds the files of the
runtime). Its Volumes list shows the same places as the device list of a
lister.

The Linux taskbar uses the classic orange Opus icon for DOpus windows.

For the main menu, activate an empty area of the DOpus backdrop and hold the
right mouse button. Select **Opus > Execute Command** to run an internal
command prefixed with `+`.

Type `help me eliza!` in Execute Command and Eliza, the psychotherapist
hidden in the CLI of Directory Opus 5, answers in a console window of her
own. Type after the `>` prompt and press Enter. She stops talking when you
tell her to shut up, `help me eliza!` wakes her again and `quit` closes the
console.

A double-click on a file that no DOpus filetype claims opens it the way a
Linux file manager does: a Linux program, or a script starting with `#!`,
that you may run starts as a Linux process in the file's drawer; anything
else goes to `xdg-open`, which starts the desktop's program for its type.
A Windows program (a PE executable such as `setup.exe`, with or without the
execute bit) starts with Wine in its drawer when `wine` is in `PATH`;
without Wine it opens like any other file.
When the desktop has no program for the type, DOpus asks what to do, as it
does on the Amiga about a file it cannot identify: **Open With...**,
**Read** (the text viewer) or, with the Filetype Sniffer on in the
environment settings, **Sniff!**. DOpus identifies only the files it may
read, so a file you may not read gives an error requester instead.
Pictures and sounds that datatypes recognise (PNG, JPEG, MP3 ...) open the
same way, while the Amiga formats (ILBM, ANIM, 8SVX) stay with DOpus's
Show and Play. **Run** on a Linux program starts it as a Linux process too.
**Play** on a Linux video such as an MP4 opens it with the desktop's player.
For audio, **Play** opens the DOpus sound player.
Files of `RAM Disk:` open the same way, with their path in the directory of
`RAM Disk:`; when `RAM:` is memory of DOpus, they open in the text viewer as
before. `prepare-run.sh` leaves active only the filetypes whose commands
DOpus runs itself on files and devices of DOpus or the Amiga (All, All
Directories, the XAD archives, fonts, Version, themes, group items, icons,
the device menu) and moves the other ones `basedata.lha` installs (text,
pictures, sounds, documents ...) into `DOpus5:Storage/Filetypes`, so that
those files open with the programs of the Linux desktop; the "Picture"
filetype goes there as "Picture, MultiView", because it opens pictures with
MultiView, which AxRT does not have. Programs started this way get the
session's values of the variables that `run-dopus` sets for DOpus
(`LC_ALL`, `LD_LIBRARY_PATH`; it keeps them in `DOPUS_HOST_*`), and none of
the files DOpus has open.

**Open With** on a file of the Linux file system works as in a Linux file
manager: it lists the applications the Linux desktop has for the file's
type (the default one first, from `mimeapps.list` and the `mimeinfo.cache`
files) and **More applications...**; for a file of no known type, or after
**More applications...**, it lists all the applications that open files,
sorted by name and with none selected. The chosen one starts on the file
through `gio launch` and joins the Open With menu under its name.
**Other...** opens the file requester in `ROOT:usr/bin/`; a Linux program
chosen there starts as a Linux process.

Drag files between a lister and another X11 application, such as a Linux file
manager. When dragging out of Linux Opus, hold **Shift** to request a move
from the destination file manager. Incoming files follow the lister's
drag-and-drop filetype settings.

After copying or cutting files in a Linux file manager, choose **Paste from
Clipboard** at the bottom of the **User Menu** or the lister's background
menu. Linux Opus copies or moves the files into the current lister's folder.
An image on the clipboard, such as a screenshot copied in the desktop's
screenshot tool, becomes a new PNG file there: `Clipboard.png`, then
`Clipboard-2.png` and so on, never over an existing file. With no lister
open, the User Menu pastes into the desktop folder. The entry is an
ordinary one of the User Menu, after a separator: **Settings > User
Menus** shows it, and once you remove it and save the menu it stays away.

Hotkeys of the hotkey bank marked global work while another program has
the focus, if they use Control, Alt or Amiga (the Super key); a key
combination that another program has taken (such as a shortcut of the
window manager) stays with that program.

Double-click an archive recognized by the default Archive, XAD filetype
to browse it in the same lister. Double-click its directories to enter them
and use Copy with a destination lister to extract selected entries. Parent
at the archive root returns to the directory that holds the archive.
ZIP, LHA and LZX use XAD's readers. The Linux build uses libarchive for
7z, RAR and TAR, including compressed TAR archives such as `.tar.gz`
and `.tar.xz`. A standalone compressed stream such as `.gz` shows one
file to extract. Encrypted entries read through libarchive are unavailable.
**View archive** in the User Menu runs `XADOpen` to open a separate lister.
`+XADExtract` extracts the whole archive to the destination. These
commands can also be assigned to buttons or filetypes. The default filetypes
do not associate every archive format with xadopus. Entries whose names would
land outside the destination (a volume or assign such as `ROOT:`, a leading or
doubled `/`, or a `..` component) are neither listed nor extracted.

## Tests

`run-tests.sh` tests an existing build (from `build-all.sh` or the
incremental make): runtime probes, GUI tests driven with `xdotool`, quitting
during the start, DOpus under Valgrind's memcheck, and the fonts of the
Linux desktop. `build-all.sh --test` installs the extra
packages with the others (`xvfb`, `xdotool`, `x11-apps`, `x11-utils`,
`procps`, `shared-mime-info`) and runs the tests after the build.

```sh
axrt/run-tests.sh                            # all parts, own Xvfb display
axrt/run-tests.sh --axrt-work /path/to/work --only probes,gui
axrt/run-tests.sh --only gui --wm marco      # GUI tests under marco
axrt/run-tests.sh --only gui --gui-tests scenario,mimeicons
axrt/build-all.sh --install-deps --test
```

`tests/cpd.sh` looks for copied code with PMD CPD, using the same settings
as the JaszczurHAL gate: PMD 7.26.0 (downloaded into `.build/tools/pmd` and
checked by SHA-256, Java needed), C at 100 tokens, Python at 50, with
production code and tests scanned apart. It skips `third_party`, so the
AxRuntime submodule is not scanned. It lists the duplicate groups and the
share of duplicated tokens per area, keeps the XML reports in `.build/cpd`,
and exits with 1 when it finds a group. Every change runs it and adds no
group; as in JaszczurHAL, it scans `.c` files, not headers.

`--gui-tests` picks GUI tests by the name of `tests/gui-<name>.sh` for the
GUI and memcheck parts. Every failing GUI step leaves a screenshot in
`logs/shots` of the work directory.

`--wm marco` starts marco, the window manager of the MATE session, on the
test display; the GUI tests then run with window management and keyboard
focus as in the desktop session. A typed command goes only to a window of
the X class `AxRT_Window`. With a window manager `tests/gui-windows.sh`
runs too: a lister next to `xlogo` carries its title and the program name
in its X window, takes the focus and comes to the front on a click, is
drawn again after `xlogo` covered it, comes back after being minimised, and
Alt+Tab switches between the two; a path typed into the lister afterwards
arrives without Alt. The borderless button bank is an ordinary
window that an active `xlogo` covers and that stays off the panel and the
pager, while an Intuition menu stays a dock.

- Probes (`tests/probes/*.c`): small AxRT programs, each checks runtime
  behaviour that DOpus relies on: exec lists, messages, timers and
  `Forbid()`, `Forbid()` waiters by priority, `CheckSignal()` against
  `Signal()` from another task, `GetSysTime()` that never goes back, file
  metadata and 64-bit positions through the emul-handler, reading a file
  without a change notification for its drawer, the read protection of a
  file and a drawer the user may not read, `MODE_NEWFILE` on a file the
  user may not write, the task count, re-laying
  out a PNG icon, the picture datatypes on a PNG with and without alpha and
  a JPEG (the size from `DTM_FRAMEBOX` with a FrameInfo alone, as Show asks,
  and the ARGB pixels), starting a process whose parent's current
  directory was deleted, `GetVar()` on a variable that opens but cannot be
  read (an error, not the copy in ENVARC:), and a clip that
  `dopus5.library` writes short, which must still release the clipboard
  unit for the next writer. `probes/modules.c` opens every module of the
  run directory twice through their library frame
  (`Modules/module_libinit.c`), with `Module_Identify()` giving its name.
  `probes/exnext-delete.c` deletes each entry `ExNext()` gives, as Delete
  walks a tree, and expects the whole tree gone; `run-tests.sh` runs it
  once more on a ramfs in a user namespace, which counts directory
  positions as CIFS does. Two scans of one lock keep their own positions,
  and a scan skips entries deleted after it read them ahead.
  Code that several probes share is in `tests/probes/probe.h`, since
  `run-tests.sh` builds every `.c` file there as a probe.
  `probes/windowbox.c` moves and resizes a borderless window without a
  size gadget with `ChangeWindowBox()`, as
  DOpus does with its button banks, and keeps it open while `run-tests.sh`
  measures the X window: on the bare display and once more with the atoms
  of a window manager on it but none running, as after one quit (`xlogo`
  holds the display, `xprop` creates the atom). `probes/ramdisk.c` checks `RAM:` on the directory of the
  run (`AXRT_RAM_DIR`): files written through AmigaDOS, the host and C
  stdio, links inside it and to `ROOT:`, and the clipboard. `run-tests.sh`
  also starts its roles as separate programs: a file of one program in
  `RAM:` reaches the next one and `ls`, two programs take turns on the
  clipboard and write it at the same time without a broken clip, a missing
  directory is made with mode 0700, and a directory of another user, with
  other permissions, a link, a path with `~` or a directory in one that
  others may change leaves `RAM:` private. After the probes no temporary
  script of `Execute` (`S:Startup-Sequence` runs `S:User-Startup`) is left
  in `T:`, the `/tmp` of the host.
- `tests/launch-host.c`: a host program that checks how
  `Program/linux_launch_host.c` tells Linux programs, scripts, AxRT programs,
  Windows programs and documents apart, how it finds a program in `PATH`,
  the environment it gives started programs, their working directory and
  that they do not inherit DOpus's open files.
- `tests/apps-host.c`: a host program that checks, in a fixture of XDG
  directories, the applications `Program/linux_apps_host.c` lists for a
  file (order, types a type is a kind of, removed and hidden entries,
  localised names), all the applications that open files, and the desktop
  directory of
  `Program/linux_places_host.c`.
- `tests/host-fixture.h`: the checks and fixture files of the host tests
  below that work in a fixture directory.
- `tests/autostart-host.c`: a host program that checks start at login,
  `Library/linux_autostart_host.c`, in a fixture of XDG directories: which
  autostart entry counts (the user's, then the first system directory),
  the switches that turn an entry off, the copies on and off write, and
  failures that leave no file behind.
- `tests/icon-info-host.c`: a host program that checks what the Information
  window shows, `Modules/icon/icon_info_host.c`, in a fixture directory:
  sizes at the steps between units, what is in a directory and when it
  says "at least", the comment of shared-mime-info, permissions with
  set-id and sticky bits, links and broken links, and setting the mode.
- `tests/scrollbar-theme.c`: a host program that runs
  `dopus-dialog --scrollbar-theme` on a fixture skin with two GTK themes of
  its own, one with stepper buttons: the images of each state of the bar,
  the slider, the corner with its resize grip and the arrows, the
  thickness of the bars, the tiles and keys it writes into
  `System/Config` (the shortest slider too), the case of the names of the
  source skin, the files it keeps, the cache of skins and its failures.
- GUI tests (`tests/gui-*.sh`) on a fresh run directory: copy with dates,
  Delete All, makedir, `+XADExtract` on a tar and an LHA archive (written
  by `tests/lha.py`), the type-ahead field of a lister
  closed by another window, scrolling 400 entries, a lister
  window moved over another, theme icons in icon mode, a background copy of
  968 files while shell commands change both directories, and the device
  list, which may show only `ROOT:`, `HOME:`, `RAM Disk:`, the user's XDG
  directories and mounted media (`tests/xwdlines.c` counts its rows on the
  screen), with the theme's icons of drives and assigns. `gui-ramdisk.sh` copies a file from a lister to `RAM Disk:`,
  finds it in the directory of the run, and opens it and a file a Linux
  program wrote there with the recording `xdg-open`.
  `gui-scrollbars.sh` starts DOpus through `run-dopus` with a GTK theme in
  colours of its own: the bars fill the right and bottom borders, 20
  pixels thick, without arrows, the corner is the junction of the theme
  with the stripes of the resize grip, and the knob is as long
  as the shortest slider of the theme, takes its pressed colour while held,
  follows a drag, moves a page on a click into the bar and takes the
  backdrop colour in an inactive window; the bar between the panels of a
  dual lister has the same colours, width and knob.
  `gui-open.sh` double-clicks a text file, a PNG, a Linux program and
  scripts with and without the execute bit, with a recording `xdg-open`
  first in `PATH` and the run's desktop application for text and PNG; a
  binary file, whose requester leads to the Filetype Finder, the text
  viewer, the Open With list or nothing; a file the user may not read,
  which gives an error requester; and Open With (a recording `gio`): the
  list of all applications for a file of no known type, the entry the
  application then gets in the Open With menu, and the list for plain text
  with its default. It then checks Copy Path, the path field (text selection,
  the Linux clipboard, its right-button menu) and a Windows program and DLL
  without and with a recording `wine` in `PATH`, and a pop-up menu that
  keeps above a panel set through `_NET_WORKAREA`. `gui-desktop.sh` copies a file into the
  XDG desktop directory and back out, watches its icon on the desktop and
  double-clicks it (the file has no icon of its own, so it opens as in a
  lister, through `xdg-open`). `gui-media.sh` mounts a medium under `/mnt`
  (`tests/mountns.py`; `run-tests.sh` starts DOpus in a user and mount
  namespace of its own when the system gives one to a user, otherwise the
  test does not run), watches its disk icon on the desktop, hides it from
  the Desktop page of the classic editor and with a right-click and Shift,
  takes it off the list again and unmounts it while DOpus runs.
  `gui-images.sh` checks pictures in other
  formats than IFF ILBM: before DOpus starts, `run-tests.sh` puts the
  pictures of `tests/pictures.py` into the lister toolbar (a PNG with an
  alpha channel, a JPEG and a PNG icon); the test finds each on the screen
  in full colour, the transparent pixels showing the toolbar and the
  partly transparent ones blended with it, opens the PNG and the JPEG with
  Show and compares the window with the picture, and finds a PNG icon of
  a file in a lister in icon mode. `gui-gone.sh` deletes the directory a
  lister shows, also an empty one, and waits for the lister to show the
  directory above it; it also counts the drawing into the status row of a
  lister during a reread (`tests/damage-watch.c`, through the X DAMAGE
  extension, which sees a part drawn again with the same pixels) and opens
  a second lister while the first rereads 6000 files: one ends as the
  source, the other as the destination. It also moves into a drawer and
  back while files on both sides change in ways the list does not show
  (access time, the same mode again): the list is drawn once each way.
  `gui-resize.sh` drags the size gadget of a lister: the title shows both
  dimensions while the button is down and the usual title after the
  release, also for a lister without a path and while the button is held
  in another lister; without a window manager the outline of the drag
  leaves no pixels on the title bar. Under a window manager it drags the
  size gadget of a lister of `ROOT:usr/bin` out, in and out again and dumps
  the screen on the way: no column or row of the window may be all white
  or all black, and the bottom of the window may hold no more black lines
  than at rest, so the border of the path field stays only at its current
  place (`tests/xwdlines.c`); the title has to come back within two
  seconds of the release. Then it stops DOpus (`SIGSTOP`) and has the
  window manager resize the window, so the screen shows what the X server
  does alone: the old part of the window keeps its pixels and the new
  strip has one colour, not white. 60 more sizes queue up while DOpus is
  stopped; after `SIGCONT` input.device has to handle them in less than 10
  ticks of CPU time (not under sanitizers or Valgrind), as Intuition
  handles only the last size of a window.
  `gui-shell.sh` loads a button bank of `tests/bank.py` with AmigaDOS
  instructions and checks the shell lines they make: names and paths with
  characters of the shell, `{s}`, `{d}`, `{o-}`, a terminal with wait for
  close, CD destination, output to a file. `gui-filereq.sh` checks
  opening and cancelling the chooser from the Environment editor, Copy
  to a folder in the home directory, and open, save and folder requests
  with paths containing spaces. `gui-hidden.sh` turns on Show hidden files
  and folders in the GTK Environment editor while the lister shows the
  drawer above; back in the drawer, kept in the buffer cache, it shows names
  with a dot, their text exactly 30 percent of the colour of the entries
  beside them, their icons within rounding of it (`tests/xwdlines.c` counts
  the colours of a row); Opacity (%) 70 and Use draws them at 70 percent,
  0 in the background colour, then 30 again; a selected one has the colours
  of a selected file,
  and an icon lister with Show All draws the hidden folder and its label
  the same way, its selected icon staying selected at another opacity; off again, both open listers leave them out. `gui-info.sh` runs Get sizes from the
  pop-up menu of a drawer of 40000 files; the bar of the progress window,
  measured in window dumps (`tests/xwdlines.c`), has to fill step by step.
  Then it opens Information on a drawer, reads the fields of the dialog
  through the clipboard, gives others read only access there and checks the
  mode of the drawer; a drawer with an icon of its own has to keep the icon
  information.
  `gui-places.sh` drives the Device List tab with its keys: a place added
  there (its directory typed with `//` and `.`) appears last in the device
  list after Use and opens its directory, moved up it comes before the
  place above it, and HOME removed goes from the list. Save writes the
  cleaned-up directory, Defaults brings the system layout back,
  LoadEnvironment of the saved environment brings the list of the user
  back without a damaged place added to the file, Show mounted media off
  hides a medium from the device list but not from the desktop, a medium on
  `/mnt/c` stays out of the device list, and Cancel changes nothing. The
  Hidden disks and media tab controls the same medium's desktop icon.
  The editor refuses a place `Fonts` and takes `HOME` with `HOME:`, which the
  device list shows; Defaults and Save at the end leave no list of its
  own.
  `gui-environment.sh`, last, sets a terminal of its own and keep open off
  on the Terminal tab of the Environment editor, checks that Execute
  Command's Terminal button uses it, checks the groups and tabs the editor
  gets, the white lister background of the package's colours and Striped
  Rows in `f3f3f3`, compares the colours of the Lister
  Colours tab in GTK with the background the lister draws (a colour
  follows its pen number; custom on shows the custom colour, which Use
  with custom off keeps), opens Information on a file, turns
  Fonts of the Linux Desktop on and off again on the Lister Display page
  (the button bank must grow with the screen font and shrink back, and
  `dopus/LinuxFonts` follow), saves the environment from the Settings menu
  and reads the WBPattern option in the file.
  `gui-execute.sh` runs a command line through Execute Command (it must
  run in the directory of the source lister), then one with the Terminal
  button (also with a syntax error in the line), the Linux command on files
  and a directory whose names hold characters of the shell (they must
  arrive unchanged, nothing may run from them), User Menu Pack tar.gz on
  the same files and NewShell. The terminal is a recording
  `x-terminal-emulator` first in `PATH` that runs the command it gets.
  `gui-eliza.sh` types `help me eliza!` in Execute Command and talks to
  Eliza in her console, reading its whole text through the clipboard: her
  greeting, answers with the rest of a line, a keyword found after a line
  of punctuation only, `joshua`, the end of eliza mode, a second Execute
  Command that keeps one console, and `quit`.
  The icon test also checks that a long name breaks into lines under its
  icon.
  `gui-drag.sh` drags a file into the other lister, onto a
  Linux program's window and from a Linux program onto a lister; the Linux
  side is `tests/xdnd-peer.c`, a host program that acts as XDND target (an
  ordinary window, framed under a window manager) or source.
  `gui-clipboard.sh`, before the last test, puts a PNG picture on the
  clipboard with `tests/clipboard-peer.c` and pastes it with the lister's
  background menu and the User Menu: the files must have its pixels and
  alpha, the second one a new name. A copied file pastes through the User
  Menu too, and with all listers closed the picture goes to the desktop
  folder. Save As of the User Menus editor must write the entry last,
  after a separator.
  `gui-hotkey.sh` presses a global hotkey while `xlogo` has the focus (the
  run directory gets one global hotkey: the first button of the default
  hotkey bank, Shift+Alt+R); `xev` on the `xlogo` window shows that a plain
  key reaches it and the hotkey does not. The run
  gets its own `HOME` and XDG directories with the icon theme fixture of
  `tests/theme.py` as its only theme; the icon test counts the colours of
  the fixture icons on the screen. AxRT still takes `HOME:` from the user's
  passwd entry, so two runs of the same user must not overlap. At the end
  `SIGTERM` has to make DOpus quit with status 0.
- quit: `tests/gui-quit.sh` leaves three file requesters open, of the
  Environment editor, of Copy without a destination lister (its source
  lister busy) and of Settings/Buttons/Load..., and `SIGTERM` then has to
  make DOpus quit within 30 s; then 50 starts of DOpus that get `SIGTERM`
  at a random moment of their first 2.5 s, as at a logout right after the
  login; every one has to end within 60 s.
- memcheck: the scenario, the icon test, the drag test and the picture
  test (Show closes its own screen) under `valgrind --tool=memcheck`
  with `--fair-sched=yes` (otherwise a thread spinning on a runtime
  spinlock can hold up the others for seconds), quit through `SIGTERM`,
  leak check. `tests/memcheck.supp` holds the
  suppressions for the runtime, each with its reason.
  `tests/memcheck-report.py` groups the reports and separates errors in
  DOpus code (source files under `source/`) from errors in the runtime;
  frames Valgrind could not resolve it resolves with the process maps saved
  during the run. The part passes when Valgrind counts no errors, definite
  leaks included.
- fonts: `tests/linuxfonts-test.py` checks `linuxfonts.py` with stand-ins
  for gsettings, fontconfig and xrdb: Pango descriptions, the schemas of each
  desktop, the face and instance from `fc-match`, the size for the em of the
  desktop, the nominal width, the tags of the `.otag` file, the changed
  `font.prefs` and the switch. Then DOpus starts through `run-dopus` with
  `gsettings`, `fc-match` and `xrdb` scripts first in `PATH` that answer
  Open Sans and Bitstream Vera Sans Mono 10 at 96 DPI, both from the run
  directory, so the fonts of the host do not matter; `probes/fonts.c` checks
  what a program of the runtime gets: the system and screen fonts the
  preferences name, at their sizes, fixed cells in the one, a nominal width
  near the mean letter in the other, glyph 0xA1 as the capital A with
  ogonek and capitals of the right height. DOpus starts there with an
  environment that has never had Fonts of the Linux Desktop: it must turn
  the option on and set `dopus/LinuxFonts` to 1, the file list must show
  one to four rows of text in a band where the fonts of AxRT give at least
  six, and
  the button bank must be at least 1.3 times as high (`tests/xwdlines.c`
  counts the rows on a screenshot). With the option off and the variable
  at 0 the program must get the fonts of AxRT. The part runs last, as it
  changes the font preferences of the run directory.

`--sanitize thread` (or `address`) with `--only gui` runs the GUI tests on
the sanitizer build of the same name (see Diagnostics); any sanitizer report
fails the run. `tests/tsan.supp` drops the reports ThreadSanitizer makes
for the font thread of Pango: glib passes its requests and results through
futex locks, which ThreadSanitizer does not see.

`--deb <package>` runs the tests on a package of `make-deb.sh` instead of
the current build: the package unpacked and made read-only, and DOpus run
from the directory that `linux-opus` makes for the user. The tests reach
that directory as `run` in the work directory. The next run removes the
read-only installation; to remove the work directory by hand, make it
writable first (`chmod -R u+w`).
`tests/deb-chroot.sh <package> <new work directory>` installs a package on
a clean Ubuntu 24.04 without root: an ubuntu-base chroot in a user
namespace, where apt brings the dependencies, with yes to start at login
given ahead. Linux Opus then starts twice on Xvfb and quits on `SIGTERM`
with status 0, `dpkg --verify` finds the installed files unchanged, a
simulated new version copies the program again and keeps a setting of the
user, and lintian reports no errors. The script checks the system autostart
entry after each answer (given ahead, `dpkg-reconfigure`, typed at the
question of a new installation after a purge), and that removal takes the
files and the entry away (`results` in the work directory, logs in `logs`).

The GUI tests click at fixed positions of the default environment on a
1280x800 screen, so they run with the fonts of AxRT: the script turns Fonts
of the Linux Desktop off in the environments it gives them
(`tests/envflags.py` reads and sets the flags of an environment file) and
sets `dopus/LinuxFonts` to 0, as under a sanitizer DOpus starts through
`run-dopus`. After a click they wait for the requester window or the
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
- The modules share one library frame, `Modules/module_libinit.c`: each
  `init/libinit.c` includes it with what its module adds (its own function
  vector or catalog, extra libraries), as the top of that file describes.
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
- `Library/images.c`, `Library/images.h`: a button image that is no IFF
  ILBM is read through datatypes (PNG, JPEG and the other picture types of
  the runtime), and a true colour icon (`.info` with PNG imagery) keeps its
  ARGB pixels besides the planar stand-in of icon.library. On a screen
  deeper than 8 bits these images are drawn with their alpha channel
  (`WritePixelArrayAlpha()`), scaled and cropped like planar images; a
  screen with a palette gets a planar copy (a colour cube of six levels per
  gun, transparent pixels as pen 0).
- `Library/launcher.c`, `Library/wb.c`: an `AppEntry` is freed after all
  receivers replied to its removal, not after five seconds.
- `Program/linux_places.c`, `Program/function_devicelist.c`,
  `Program/backdrop_devices.c`: the device list and the desktop show the
  Linux file system (`ROOT:`), `HOME:`, the XDG user directories and mounted
  media (as assigns; the desktop shows media as disk icons), and `RAM Disk:`
  when the runtime has it on a directory of the host (a volume of
  emul-handler, like `ROOT:`). The runtime's devices (`EMU:`, `RAM:`) and
  assigns (`C:`, `LIBS:` ...) stay hidden, and so does a `RAM Disk:` that is
  memory of the DOpus process. Assign paths in the full list are shown by
  volume (`ROOT:...`). The assigns are non-binding (`AssignPath()`): an
  assign to a lock keeps its directory open in emul-handler, and the
  kernel would refuse to unmount the medium while DOpus runs. In the GTK
  Environment editor, select Devices and Places and open its Hidden disks and
  media tab to hide disk icons on the desktop. Shift-right-clicking a selected
  disk icon also hides it.
  On the first tab, Device List, you can edit assign names and directories
  in place and reorder them by dragging or with the move buttons
  (`Modules/configopus/config_environment_native.c` and
  `Library/linux_dialog_helper.c`). The list initially follows the system's
  home and XDG user directories. Defaults restores that layout.
  In a lister, drives show the drive icon of the icon theme and assigns its
  folder icon with the theme's `emblem-symbolic-link` in the bottom right
  corner (`Program/lister_show.c`, `Program/linux_mime.c`; the folder alone
  when the theme has no such emblem). The names of both start after the
  icons, and the detail columns align across both kinds of entry.
  The device list keeps the order of the list, HOME: first, and shows the
  mounted media after it unless Show mounted media is off; the desktop
  shows them either way. A place named like an assign of the runtime shows
  that assign only when its directory is the assign itself (`HOME` with
  `HOME:`); the editor refuses such a name for another directory, and a
  medium of such a name (`/mnt/c`) stays out of the device list. The editor
  cleans up a typed Linux directory (`~`, `.`, `..` and repeated slashes,
  which AmigaDOS reads as the parent). A list of the user is saved in the
  environment file (`PLCE` chunks); loading it leaves out a damaged place,
  whose name has a colon, a slash or a control character.
- `Program/desktop.c`, `Modules/configopus/config_environment_desktop.c`:
  the name of a hidden disk is copied through a pointer into its
  allocation, not through the 4-byte field it runs past (a fortified
  `strcpy()` stopped DOpus when a disk was hidden). A disk hidden with a
  right-click and Shift gets the size of its data, not of the list node
  too, and the list changes under an exclusive lock.
- `Program/linux_launch.c`, `Program/linux_places_host.c`: the host path of
  a file of `RAM Disk:` for Linux programs (opening, drag and drop) comes
  from `AXRT_RAM_MOUNT`, which the runtime sets while `RAM:` is on a
  directory of the host.
- `Program/linux_mime.c`, `Program/linux_mime_host.c`: a file or drawer
  without its own `.info` shows the image that the session's Linux icon
  theme has for its MIME type (shared-mime-info type, icon names and theme
  selection by GTK, including scalable icons). The icon keeps its type and
  default tool. Linux Opus caches native-size theme PNGs in
  `~/.cache/dopus5/mime-icons` and keeps rendered icons in memory. The desktop and icon
  listers share the file manager's thumbnail cache. Linux Opus releases
  the scaled copy when it removes the icon.
- `Program/linux_session.c`, `Program/linux_session_host.c`: `SIGTERM`,
  `SIGINT` and `SIGHUP` reach a DOpus task through a pipe, and the task
  sends the main process the quit command. A process waiting in an ASL
  requester does not read its quit message, and the main process waits for
  each one: a patch of `AslRequest()` lists the requesters while they are
  up. After a quit signal, the task ends ASL windows with
  `AbortAslRequest()` every 20 ms and the GTK chooser stops its helper.
  The same task waits for changes of the
  mount table (`/proc/self/mounts`) and then updates the places and the
  disks on the desktop.
- `Program/buttons_window.c`, `Program/buttons_proc.c`: a borderless button
  bank opens with its drag gadget and the bank name as window title. AxRT
  makes a borderless window with a drag gadget an ordinary X window that
  stays off the panel and the pager, like a tool palette (other borderless
  windows, such as menus, are docks); Intuition draws no title bar without
  a border.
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
  is free, unless it has moved to another directory meanwhile. Such a
  reread first compares the entries (names, sizes, dates, protection bits,
  comments, owners) with the last read and stops when nothing changed, so
  a new access time or the same mode set again leave the list as it is
  (`Program/function_readdir.c`). A function started during either reread
  still takes that lister as its source or destination
  (`lister_busy_for_function()`), waits for
  the reread and then runs, instead of finding no lister. A reread that
  finds changes draws the list and the selection info once; the title bar
  and the status row stay as they are, also when the reread takes long: the
  lister keeps the colours of SRCE or DEST rather than turning grey, and a
  lister opened meanwhile takes the free role. When the directory is gone
  (deleted or moved by another program), the lister shows the nearest directory
  above it that exists and makes that its current directory, so the
  functions it starts can run. Linux reports the deletion of a directory
  that a process still has open, as the lister does, only to its parent at
  once: the emul-handler watches the parent of each watched directory too.
- `Include/libraries/dopus5.h`, `Library/64bit.c`: file sizes above 2 GiB
  come from the runtime's 64-bit examine data; `join` uses 64-bit sizes.
- `Modules/play/play_host.c`: playback through `pw-play`, `paplay` or
  `aplay`, the first two at the volume of the sound event.
- `Library/config_open.c`: the default lister format hides dot files.
- `Program/environment.c`, `Program/linux_places_host.c`: the first time on
  Linux the desktop folder becomes the XDG desktop directory, then long
  icon labels break into lines under the icon, also inside a word
  (Environment, Desktop: split and force split labels), as in the icon
  view of a Linux file manager, and the WBPattern prefs go off, so that the
  background pictures of DOpus show (the runtime has neither those prefs
  nor their editor). `env_pad_15` records each step, so a later choice of
  the user stays.
- `Program/misc_proc.c`, `Program/linux_launch.c`,
  `Program/linux_launch_host.c`: Execute Command takes command lines of the
  Linux shell (`/bin/sh -c`) and runs them in the directory of the source
  lister (the home directory without a source lister; nothing when the
  source lister shows no host directory, such as an FTP site): OK in the
  background, the Terminal button (instead of CLI) in the terminal of the
  desktop, which shows the exit status and stays open until Enter, also
  after a syntax error. A line that starts with `+` stays a DOpus command.
  NewShell opens the terminal of the desktop there: `x-terminal-emulator`
  (which Debian-based systems point to the desktop's terminal), else
  `xdg-terminal-exec` or a known terminal.
- `Modules/configopus/config_environment_data.c`,
  `Modules/configopus/string_data.c`, `Program/linux_launch.c`: the
  Environment page CLI Launching is the page Terminal: a terminal command
  of its own (a program and its option that runs a command, such as
  `xterm -e` or `gnome-terminal --`; empty for the terminal of the
  desktop), whether the terminal stays open after a command, and the
  maximum length of a command line. Every terminal of the Linux commands
  uses it; the output windows of AmigaDOS programs stay `CON:`, so the
  settings of the CON: window and the stack are gone from the page. The
  editor's texts for Linux replace the built-in ones of the same numbers
  (`string_data.c`, with new numbers in `config_linux.h`).
- `Modules/configopus/config_environment*.c`, `Library/libinit.c`: the
  Environment editor shows no options without a meaning on Linux. The
  page WB Emulation is gone (its two options for Linux, Prefer Datatypes
  for Showing Pictures and 'Create Shortcut' in desktop icon menus, are on
  the page Desktop), and so are DOS patches (listers follow every change of
  their directory; the library never installs the patches), Hide Bad Disks,
  the hidden list of bad disks, NewIcons (icon.library reads them) and the
  WBPattern prefs. The page Display is gone too: DOpus is always on the
  Linux desktop (an own screen of the runtime looked the same), and
  Information always opens the information window of DOpus (the
  Workbench information of the runtime opened nothing); `environment.c`
  sets both at every load. The palette has no presets for the system pens
  of an own screen. The options about positions in `.info` files and the
  More tool have Linux descriptions, the hidden list of the Desktop page
  lists the mounted media with the disks, and the editor window is wider
  for the fonts of the desktop.
- `Program/function_data.c`, `Program/linux_launch.c`: the internal
  command `Linux [TERMINAL] <command line>` runs a command line of the
  Linux shell in the source directory, in the background or (`TERMINAL`)
  in the terminal of the desktop. The selected files are the arguments of
  the command line: `"$@"` for all of them, `"$1"` for the first, by their
  names in that directory (`./` before a name that starts with `-`), and
  `$DOPUS_SOURCE` and `$DOPUS_DEST` hold the host directories of the
  source and the destination (Execute Command sets them too). So no file
  or directory name passes through the shell as text, whatever characters
  it has. DOpus codes such as `{f}`, `{O}`, `{s}` or `{d}` in the line put
  in host paths and names quoted for the shell, as in the AmigaDOS
  instructions below. `axrt/usermenu.py`, which `prepare-run.sh`
  runs, gives the stock User Menu archive entries for Linux: View archive
  and Extract archive through XAD (which reads LHA and LZX too), Pack
  tar.gz, tar.xz, zip, 7z and lha with `Linux TERMINAL ... "$@"` (the
  archive goes into the source directory under the name asked for); the
  AmigaDOS `lha` and `lzx` entries go, as Linux has no LZX packer.
- `Program/function_parse.c`, `Program/function_script.c`,
  `Program/linux_launch.c`: an AmigaDOS instruction of a button, a menu,
  a hotkey or a filetype is a command line of the Linux shell. Its codes
  put in host paths (`{f}`, `{F}`, `{s}`, `{d}` ...) and names (`{o}`,
  `{O}`, `./` before a leading `-`), each quoted for the shell where it
  lands, outside quotes, in `'...'` or in `"..."`, and within a command
  substitution (`$(...)`, backquotes) as outside quotes again, so no name
  runs as code. A path names a soft link itself, not its target. `{o-}`
  strips the suffix inside the quotes, and a file chosen in a requester
  goes in as its host path, while typed text stays as it is. A name
  without a host path (RAM Disk: in memory, FTP), a name alone in a
  directory without one, or a line that does not fit the maximum line
  length runs none of the function's lines, with a beep. The lines of a
  function go to a
  shell script in the temporary directory of Linux, which removes itself;
  the flags of the function choose its directory (CD destination, else the
  source), a terminal (output window; wait for close keeps it open with the
  exit status), whether DOpus waits for its end (not run async: then the
  listers are read again and output to a file goes to the text viewer).
  Workbench, script and ARexx instructions stay with AmigaDOS.
  `axrt/linuxconfig.py`, which `prepare-run.sh` runs, gives the stock
  banks and filetypes Linux counterparts of the Amiga programs they call:
  Ed becomes the desktop's text editor, MultiView `xdg-open`, Version
  `file`, newshell `Linux TERMINAL`. `axrt/envcolours.py`, which it runs
  too, gives the environments `default` and `workbench` the colours of the
  package: black text on a white lister background, the user pens and the
  colour of Striped Rows (`f3f3f3`). `environment.c` leaves those colours
  as they are and gives its own colours only to an environment with the
  colours of `basedata.lha`, which an earlier package copied for a new
  user, and to the old factory environment of AROS. `run-dopus.sh` copies the environment of the package only when the
  user has none, so an update keeps the user's colours.
- `Program/about.c`, `Modules/about/about.c`, `Modules/about/about_data.c`,
  `Include/dopus/version.h`: the About window names the program Linux Opus
  (`[Linux-x86_64]`), the author of the Linux port, AxRuntime as the base
  of the port and the port's repository, and is wider, so that the header
  lines fit in the proportional fonts of the desktop. The author of
  AxRuntime, Krzysztof 'deadwood' Smiechowicz, opens the list of the people
  thanked.
- `Program/backdrop_open.c`: a double-click on a desktop icon of a file
  without an icon of its own opens the file as a double-click in a lister
  does (its filetype, then the Linux desktop), not with the default tool of
  the stand-in icon.
- `Program/backdrop_leftout.c`: a desktop shortcut links to the volume
  name of its target (`ROOT:...`), which AxRT stores as the host path, so
  that Linux programs can follow it too.
- `Program/cx.c`: layer locks that `Forbid()` alone no longer excludes.
- `Program/linux_launch.c`, `Program/linux_launch_host.c`,
  `Program/function_show.c`, `Program/function_runprog.c`,
  `Program/filetypes.c`: double-click and **Run** hand files to Linux
  programs (see Run in an X11 session); AxRT programs are told apart from
  Linux ones by the `__startup_entry` symbol that AxRT's `LoadSeg()` runs.
  A file of a type the desktop has no program for gets the requester DOpus
  shows for a file it cannot identify, with Open With added. A Windows
  program (a PE image marked executable, not a DLL, for the Windows GUI or
  console) starts as `wine <file>` while a `wine` is in `PATH`.
- `Library/button_class.c`, `Program/lister_menus.c`,
  `Program/lister_idcmp.c`: the right button over the path field of a
  lister opens a DOpus pop-up menu (Select All, Copy, Copy Path). The string
  gadget of AxRT gives up the field on the right button, so the string
  class keeps its selection with the time of the click
  (`GTCustom_MenuSelection`); the lister gives it back
  (`GTCustom_Selection`) and activates the field again after the menu.
- `Library/popup_menus.c`, `Library/linux_window_host.c`: pop-up menus open
  inside the work area of the desktop (`_NET_WORKAREA` of the root window,
  the screen without its panels), so the menu of a lister moved partly
  below a panel opens above the panel. Without a window manager that
  publishes it, the menus keep to the screen.
- `Program/function_filetype.c`: a double-click on a file DOpus may not
  read (no filetype matches it then) shows the DOS error instead of doing
  nothing.
- `Program/file_openwith.c`, `Program/linux_apps_host.c`,
  `Program/backdrop_popup.c`: Open With lists the applications of the
  Linux desktop for the file and starts the chosen one through `gio
  launch`; Linux programs from the Open With menu or the requester start
  as Linux processes.
- `Program/linux_xdnd.c`, `Program/linux_xdnd_host.c`,
  `Program/file_select.c`, `Program/backdrop_buttons.c`: a drag that ends
  where AxRT finds no window of DOpus (`WhichLayer()` returns no layer)
  goes to the window of the Linux program there through XDND, on a
  connection of its own; libX11 is loaded at run time.
- `Modules/ftp/ftp.h`: includes `<arpa/inet.h>` and `<unistd.h>`. AxRT
  programs use the Linux network stack directly and its `bsdsocket.library`
  only provides the AROS-specific calls (`CloseSocket()`, `WaitSelect()` and
  others), so `inet_addr()` and `gethostname()` come from glibc.

## Git hooks

`.githooks/pre-commit` tidies the lines a commit adds or changes: LF line
ends, no trailing blanks, a newline at the end of the file, ASCII instead of
curly quotes, dashes, the arrow and the ellipsis, and clang-format with the
repository's `_clang-format` for C and C++ sources. Lines the commit does
not change stay as upstream has them. Catalog files (`.cd`, `.ct`) and
patches keep their trailing blanks. The hook fixes the staged version, and
the working tree file only when it has no unstaged changes.
`PRECOMMIT_DRY_RUN=1 .githooks/pre-commit` lists the files it would change.

`.githooks/commit-msg` takes commit messages in the Conventional Commits
form `type(scope): subject` (types feat, fix, docs, style, refactor, perf,
test, build, ci, chore, revert; the scope and a `!` are optional) with a
subject line of at most 100 characters. It turns the same UTF-8
punctuation into ASCII and removes `Co-authored-by:` lines. A merge needs
such a message too, for example `chore(merge): merge upstream master
<commit>`; git's default "Merge branch ..." is refused.

Enable both hooks once per clone:

```sh
git config core.hooksPath .githooks
```

The AxRuntime fork has the same hooks; there pre-commit runs no
clang-format, because AROS has no configuration for it.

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
  .../Development/lib/axrt.ld`. The bundled runtime patch adds the missing
  `mkdir` to that rule. The script also creates the directory for custom patches.
- AxRuntime build: `build-all.sh` gives every fetched source file one time
  stamp. A checkout writes files in no fixed order within a second, so a
  generated `configure` can be a few nanoseconds older than its
  `configure.in`; make then runs `autoconf` and `config.status --recheck`
  in AHI, which drops the tool settings AROS passed to configure (`ar`
  without its flags), and the build fails now and then.
