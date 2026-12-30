# Using Linux Opus

[Back to README](../README.md)

This page describes how Linux Opus behaves on a Linux desktop: where it keeps
its settings, how it opens files and runs programs, and what changes against
Directory Opus on the Amiga. The [Directory Opus 5 manual](../documents/DOpus5.guide)
covers everything else.

## Start

The Debian package installs the command `linux-opus` ([Build and
packages](BUILD.md#what-the-package-installs)). From a build, prepare a run
directory and start its launcher:

```sh
axrt/prepare-run.sh ~/axrt-work ~/dopus-axrt
~/dopus-axrt/run-dopus
```

`prepare-run.sh` needs `bsdtar` (`libarchive-tools`) and `rsync`, and
refuses to overwrite an existing directory: prepare a new one to try another
version. `run-dopus` works from any directory and with spaces in paths.

Each Linux user runs one instance at a time. The installed launcher, the
portable launcher and a direct start of `DirectoryOpus` share one lock, so
close the running copy before you start another profile or version.

When a start gets stuck in the runtime, before Directory Opus itself runs,
the runtime writes a report after a minute to
`~/.local/state/axrt/start-DirectoryOpus.txt` (to `$XDG_STATE_HOME/axrt`
when that variable is set) and leaves the program running. Attach that
file to a bug report. `AXRT_START_WATCHDOG=<ms>` in the environment changes
the wait, and 0 turns the report off ([Diagnostics](TESTING.md#diagnostics)).

### Settings and layout

`run-dopus` loads and saves the default Environment in
`${XDG_CONFIG_HOME:-$HOME/.config}/dopus5/Environment/default`, so every
build of the same user shares it, with the layout saved there. The first
start copies it from the run directory. Button banks, filetypes and the AxRT
preferences stay in the run directory. `DOPUS_PORTABLE=1` keeps the
Environment there as well, and `ENVIRONMENT=<AmigaDOS path>` picks a file.

On a normal exit Linux Opus remembers the open listers of the current
Environment with their directories and sizes. Close every lister before
quitting to start the next session with the desktop alone. **Settings / Save
Layout** saves the layout that **Load Environment** opens; **Default Lister
Size** sets the size of new listers.

### Start at login

Turn on **Start at login** on the Startup tab of Session in the GTK
Environment editor. The option writes the user's entry in
`~/.config/autostart`, which overrides the system one:

- with the package, `linux-opus.desktop`: a copy of the menu entry when on,
  a copy with `Hidden=true` when off while the system starts Linux Opus, and
  no entry when neither starts it. A user who never touches the option
  follows the system, and Startup Applications of MATE use the same entries.
- with a run directory, its `dopus5-axrt.desktop`, which names the directory
  by its absolute path. After moving the directory, turn the option off and
  on again. DOpus started without `run-dopus` leaves the Startup tab out.

### The icon in the tray

While it runs, Linux Opus puts its icon in the tray of the desktop panel,
where the panel shows StatusNotifierItem icons, as those of MATE, Cinnamon,
KDE Plasma and Xfce do; GNOME needs the AppIndicator extension. A panel that
starts after Opus shows the icon too. The right button opens a menu with
**New Lister**, **Environment...**, **About...** and **Quit...**, which do
what the items of the same names in the screen menus do, so **Quit...**
asks first unless **Quick quit** is on. A click with the left button brings
the listers to the front, or opens one when none is open. A panel without
such icons shows nothing.

### New versions

A minute after the start and then once a day, Linux Opus asks GitHub for
the list of releases of the project (`api.github.com`, with
`Linux-Opus/<version>` as its user agent). When the newest release of Linux
Opus is newer than the running one, a bubble of the desktop says so for 30
seconds. A click on the bubble, or on its **Open release page** button,
opens the page of the release in the browser; Linux Opus itself downloads
and installs nothing. Each release gets one bubble. `DOpus5:System/update-check`
keeps the time of the last check, the release found and the version of the
last bubble, so a restart within an hour of a check does not ask again.

The check runs in the helper of the tray icon and needs the session bus;
the bubble needs the notification service of the desktop, which MATE,
Cinnamon, Xfce, KDE Plasma and GNOME have. **Check GitHub for new versions**
on the Startup tab of Session in the GTK Environment editor turns it off
and on.

### Quitting

DOpus quits as after **Quit** on `SIGTERM`, `SIGINT` (Ctrl-C in its
terminal) and `SIGHUP`; open file requesters end as with Cancel. Started from
the autostart, `run-dopus` runs DOpus through `session-client.py`, which
registers with the session manager over D-Bus (`org.gnome.SessionManager` of
mate-session and gnome-session; needs `python3-gi`), so a logout waits for
DOpus to quit. Without it the X server goes first and DOpus ends with
status 1.

## Look

- **Fonts.** Before the runtime starts, `run-dopus` runs `linuxfonts.py`. It
  reads the interface and fixed-width fonts of the desktop (gsettings of
  Cinnamon, MATE or GNOME, else fontconfig's `Sans` and `Monospace`) and
  writes AxRT outline fonts that point at them: `Linux Desktop` for title
  bars, menus, requesters and lister bars, `Linux Monospace` as the system
  font. Sizes follow the desktop at its DPI. These fonts hold the letters of
  ISO-8859-2, and Pango draws any other character of the UTF-8 text in the
  same desktop font (in `Sans` or `Monospace` for the other AxRT fonts).
  Font changes apply at the next start.
- **Fonts of the Linux Desktop** (Fonts and Frames tab of Appearance) makes
  the file list, icons, button banks and Start menus use the screen font too.
  A new configuration has it on. With it off, the **Font** field on the
  Lister Display page picks the lister font from the outline fonts of Linux,
  and the next start uses AxRT fonts for title bars, menus and requesters as
  well. A change applies after Use or Save, to the Start menus when they open
  again.
- **Look of listers** (same tab) offers three looks. **Amiga (Intuition)**
  draws every window of Linux Opus with its own title bar and gadgets.
  **Mixed (frames of the Linux Desktop)** puts the windows in the frames of
  the window manager and opens button banks and icon groups in GTK. **GTK
  (widgets of the Linux Desktop)** adds listers built from GTK widgets and
  gives every lister the colours of the desktop theme and the row height of a
  GTK list. A change applies after Use or Save.
- **Options without a use in the GTK look.** While **GTK** is chosen in Look
  of listers, the page **Lister Colours**, **Row spacing (px)** and **Icon to
  name spacing (px)** are greyed out. Their values stay and apply again with
  another look. **Icon Colours** stay available, because icon groups use
  them.
- **A GTK lister** shows a lister in Name mode as a list with sortable
  columns, the lister toolbar with its own button images, the status bar and
  the path field, and its menus are menus of the desktop. Rows have the
  colours of the desktop theme, except files and folders with a colour of
  their own. Long names break into rows as **Name rows** sets. Typing searches
  by name and the other keys work as in any lister; in the device list one
  click opens a disk or an assign. Click the left edge of the lister to go to
  the parent directory. Hold Shift as you click to open the parent in a new
  lister. The path field lists the directories that match what you type. Its
  arrow shows recent directories, most recent first. Right-click the field or
  the arrow and choose **Copy Path** to copy the absolute path of the
  displayed directory. You can still paste a path copied from a row or the
  path field after you close the lister, as long as Linux Opus is running.
  **Striped Rows** uses the colours of the desktop theme.
- **Selecting in a GTK lister** works as in any lister. A click selects a
  row, a second click deselects it and a double click opens it. The left
  button moved over rows gives each row the state of the first, and a frame
  drawn from the free room below the rows selects the rows it covers. The
  selected files leave as a drag once the pointer leaves the list to the
  side, or when the right button goes down while the left one is held.
- **The status bar of a GTK lister.** The status button (SRCE, DEST, OFF)
  opens the lister menu, the down arrow the Lister menu of the
  configuration, and the up arrow the menu with Parent, Root and the
  directories shown before. A click on the status text makes the lister the
  source, with Shift the destination. The padlock locks the format.
- **The preview of a GTK lister** shows the selected files beside the list:
  pictures, films with pause and a position slider, a sample of a text, the
  counts of a folder, and the details of each. Its button in the status bar
  shows and hides it; a window at least 620 pixels wide opens with it. It
  has a section for each of the first 20 selected files, and **Preview
  selected files** of the Environment turns it off.
- **Editing a name in a GTK lister.** F2 opens the name of the row with the
  cursor. The middle button, and the left button held still on a row, open
  it too when the Environment allows them. Return renames the file, Escape
  leaves the name as it was.
- **The Trash view in a GTK lister** has its buttons **Restore Selected
  Items** and **Empty Trash** above the list.
- **Outside the GTK lister.** Linux Opus itself draws the Icon and Icon
  Action views and the Dual Lister, in the colours of the desktop theme. When
  the GTK helper is missing, all listers have the Mixed look.
- **Scroll bars** in the window borders look like those of the desktop's GTK
  theme. `run-dopus` has `dopus-dialog --scrollbar-theme` draw them into a
  copy of the AxRT skin in `~/.cache/dopus5/skins`, 20 pixels thick, with
  arrows only when the theme has stepper buttons and the theme's resize grip
  in the corner. With an `AXRT_THEME` of its own caller, or when the copy
  fails, the AxRT skin stays.
- **A new desktop theme** applies to open listers and scroll bars within a
  few seconds, without a restart of Linux Opus.
- The Linux taskbar shows the classic orange Opus icon for DOpus windows.

## The desktop

To let DOpus draw the desktop of a MATE session instead of Caja:

```sh
gsettings set org.mate.background show-desktop-icons false
```

The backdrop then covers the screen below the panel with the volume icons and
the files of the XDG desktop directory (`XDG_DESKTOP_DIR`, else
`~/Desktop`), which becomes the desktop directory the first time DOpus runs on
Linux. Snapshot positions of volume icons go to
`DOpus5:System/position-info` instead of a `Disk.info` in the volume. A
desktop shortcut stores the host path of its target, so Linux programs can
follow it too. Double-click the backdrop to open a lister.

A double-click on a folder or disk of the desktop opens a lister with a list
of names. **Open folders and disks as** on the Desktop page of the
Environment changes that to **Icon** or **Icon Action**. To keep another view
for one directory, choose it in the lister and use **Settings > Save
Layout**, or **Snapshot > Lister** in its background menu. Save Layout
stores the view and window position of every open lister for its directory,
in `DOpus5:System/position-info`.

**Auto snapshot icon windows** on the Icon Layout page of the Environment (off
by default) does that for icon windows without a command: a lister in the view
**Icon** or **Icon Action** that you moved or resized is stored when it
closes, is iconified, shows another directory or changes to a list of names,
and so is an icon you drag to another place, at once. Zoomed and maximised
windows are not stored. In a lister this needs an icon file: a file without a
`.info` gets none, so its icon is not kept where you put it. On the desktop
and in program groups all icons are kept. An environment file saved by an
earlier version or on another system never turns the option on: if you had it
on there, tick it again and save.

Desktop files show the previews of the Linux file manager: Linux Opus reads
valid freedesktop thumbnails, asks the system thumbnailer for missing ones in
the background and follows the file manager's preview preferences. A
readable `.info` with a valid icon takes precedence. Files without an icon of
their own show the image the icon theme has for their MIME type, cached in
`~/.cache/dopus5/mime-icons`.

### Volumes and places

`ROOT:` is `/` and `HOME:` the home directory. The device list and the
lister title show the root volume as `ROOT (/)`. The device list and the
desktop show them, the XDG user directories, mounted media and `RAM Disk:`;
the runtime's own devices and assigns (`EMU:`, `C:`, `LIBS:` ...) stay
hidden. A file requester without a directory of its own opens in the home
directory, and its Volumes list shows the same places.

- **Devices and Places** in the GTK Environment editor: on the Device List
  tab you edit, add and reorder places (by dragging or with the move
  buttons). Defaults restores the system layout of home and XDG directories,
  **Show mounted media** controls media in the device list, and the editor
  cleans up a typed directory (`~`, `.`, `..`, repeated slashes). A place may
  take the name of a runtime assign only for the assign's own directory
  (`HOME` with `HOME:`).
- The Hidden disks and media tab hides disk icons on the desktop;
  Shift and a right-click on a selected disk icon does the same.
- Places are non-binding assigns, so you can unmount a medium while DOpus
  runs.
- A network share (SMB, NFS, SSHFS) on the desktop shows the image of the
  icon theme at first. A background thread looks for a `Disk.info` at the
  top of the share and copies it into `~/.cache/dopus5/shares`; the icon
  then changes to that copy. The thread looks again whenever the desktop
  takes the icon of the share again. DOpus itself never reads the share
  for the desktop, so a slow or silent share delays neither the start nor
  the other icons. A share also gets no icon from a file type.
- A place on a network share or on an automount point (a share or disk
  that systemd mounts on first use) shows as the mount table gives it.
  DOpus looks into it only when you open it, so a server that does not
  answer delays neither the start nor the device list, and an idle share
  unmounts as usual. On the desktop, an automount point with nothing mounted
  on it shows the image of the icon theme.

After those places the device list shows the GTK bookmarks that name a
local directory, **Recent**, **Trash** once the Trash of the home directory
exists (it opens the Trash view, see [Copying and
deleting](#copying-and-deleting)), and the locations that GVfs has mounted.
Recent holds links to the 50 files the desktop used last
(`~/.cache/dopus5/recent`). When a lister opens Recent, Opus updates the
links if the desktop's list has changed. Each volume row shows how full
the volume is, the free space, the space in use
and the capacity, and **PrintDir** prints the rows of a device list as they
are.

Linux names may contain `:`, which AmigaDOS reads as the end of a volume
name. The runtime hands each `:` of a Linux name to AmigaDOS programs as
the character U+F03A and turns it back into `:` on the Linux side, so DOpus
lists, opens, copies, moves, renames and deletes such files and directories,
for example the GVfs locations `sftp:host=...`. Listers, window titles, the
path field and the GTK dialogs show `:`, and the names that a button puts
into a command line of the Linux shell or that a lister copies to the
clipboard have it too. Limits:

- A name typed in a requester or in a lister still may not contain `:`.
- A Linux name that already contains U+F03A appears with `:` in its place.
- A name of more than 255 bytes when each `:` counts three, as in AmigaDOS,
  appears cut after 107 bytes; a copy gets that shorter name.
- A relative symbolic link whose target starts with a name with `:` (no
  `/` before the `:`) opens as a link to a volume of that name. Copy still
  copies it as a link to the same target.

`RAM Disk:` is a directory in memory of Linux, `/dev/shm/axrt-ram-<uid>` (or
`AXRT_RAM_DIR`): all AxRT programs of the user share it and Linux programs
see its files. It empties when the computer restarts and, with the default
`RemoveIPC=yes` of systemd-logind, when the user's last session ends. The
runtime takes only a directory of the user with mode 0700 that is not a link,
inside a directory others cannot change (or one with the sticky bit);
otherwise `RAM:` stays private memory of each program and the device list
hides it.

## Listers

- The path field shows a directory of the Linux file system as a Linux
  path (`/mnt/nas/` instead of `ROOT:mnt/nas/`), and takes one: type `/x`,
  `~` or `~/x`; `.`, `..` and repeated slashes are cleaned up. Other
  volumes and assigns (`RAM Disk:`, `DOpus5:`) keep their Amiga names. The
  path history and the menu of the parent button show the same paths.
- Right-click a file and choose **Copy Path** for its absolute Linux path.
  You can also hold the right button and release it over a menu item.
  Over the path field the same menu offers **Select
  All**, **Copy** and **Copy Path**.
- Opus fields take **Ctrl+C**, **Ctrl+V** and **Ctrl+A** with the Linux
  clipboard; a middle click pastes the mouse selection.
- Names are UTF-8. In-place editing (middle button on an entry) and the path
  field move over and delete whole characters. A byte that is not part of
  UTF-8, as in names from older systems, shows as � and counts as one
  character. An edit keeps that byte unless you delete it.
- Keys type the characters of the X keyboard layout and follow a switch of
  the layout. AltGr gives the third level of a key, for example ą for
  AltGr+a in the `pl` layout, and left Alt gives the same. Dead keys, Compose
  and input methods type nothing.
- Sort by name follows the session's language (`LC_ALL`, `LC_COLLATE` or
  `LANG`) and ignores case: in `pl_PL.UTF-8`, ą sorts after a, before b.
- The **Access** column shows the Linux permissions, for example
  `rwxr-sr-x`. Edit it in place to change them. **R**, **W** and **X**
  switch that permission for the owner, the group or others, depending on
  the part the cursor is in. **S** switches set-user-ID or set-group-ID
  there, **T** the sticky bit. A digit from 0 to 7 sets the three
  permissions of that part, as in `chmod`, and moves to the next part.
  **Space** switches the letter under the cursor, and **Backspace** sets
  `rw-r--r--` (`rwxr-xr-x` for a directory). FTP listers send the change
  to the server.
- **Protect** asks for the same permissions, on the pages Owner, Group,
  Other, Special and All users. A choice on All users applies to owner,
  group and others at once. The AmigaOS flags hold, script, pure, archive
  and delete stay with the file. Only `Protect` with `SET` or `CLEAR`
  changes them.
- On the Lister Display page: **Name rows** breaks long names into rows,
  **Sizes in units** shows sizes in KB, MB, GB and TB of 1024 bytes, and
  **Show hidden files and directories** (off by default) shows dot files at the
  **Opacity (%)** beside it, 30 by default. This option replaces the Hidden
  filter of a lister format. **Place of hidden entries** below it puts them
  above the other files and above the other directories (the default),
  below them, or mixes them in. Mixed in, a name sorts without its leading
  dot, so `.bashrc` stands among the names with `b`. Above or below, they
  keep that place when the list is reversed. The split into directories and
  files of the list format stays as it is.
- **Ctrl+H** in a lister shows or hides hidden files in every lister, as
  that option does, unless a function of a button bank, the Lister Menu or
  the User Menu has that key. The stock HexRead button no longer has it;
  button banks that an earlier version of the package placed in your
  directory keep it on HexRead until you clear the key in the button editor.
  From a button, `Set HIDDEN on`, `off` or `toggle` changes the option.
- **Alt+Left** and **Alt+Right** go back and forward through the
  directories a lister showed, as in a web browser; opening another
  directory drops the ones ahead. The menu of the parent button starts with
  **Back** and **Forward**. A lister remembers 32 directories.
- The date column says **Today**, **Yesterday** or **Tomorrow** with the
  time, unless the date format of the Environment turns names of days off.
- Drag the right edge of a column heading to change its width. This also
  works on the last column, usually **Access**. Double-click its right
  edge to restore automatic sizing.
- `Select` also picks by size and kind: `SIZEMIN=1.5M`, `SIZEMAX=500K`
  (K, M, G and T in units of 1024, a `B` after them is optional),
  `KIND=image` (`audio`, `video`, `text`, `archive`, `document`), and
  `NOMATCHSIZE` or `NOMATCHKIND` for the rest. The kind comes from the name, as the MIME database of the
  desktop types it.
- **Always sort directories by name** on the Sorting page of the List Format
  editor keeps the directories in A to Z order when the list shows them apart
  from the files (**Directories First** or **Files First**). The key and
  direction you pick in the column titles then sort only the files, so the
  files can go by date below an alphabetical list of directories. **Mix** keeps
  one order for everything. The commands `Set flags +dirsbyname` and
  `-dirsbyname`, and the ARexx keyword `dirsbyname` of `lister set` and
  `lister query` with `flags`, work with the same setting.
- **Set Colour...** in the pop-up menu of a file or directory, below the items
  of its file type, opens a GTK window with a colour button and draws the
  name in the colour you pick; **Clear Colour** takes it away. When the
  entry is selected, both work on all the selected entries, and a selected
  row keeps the colours of the selection. Opus keeps the colours by Linux
  path in `DOpus5:System/file-colours`, so they stay after a reread and a
  restart. A colour follows Rename and Move in Opus and goes away with
  Delete; a file that another program deletes loses it at the next read of
  its directory. A file that replaces another under the same name keeps
  the colour of that name, and a copy gets none. Entries without a Linux
  path, such as those of an FTP site or of a private `RAM:`, have no
  colour. From a button, `FileColour COLOUR=RRGGBB` and `FileColour CLEAR`
  do the same for the selected entries.
- **Lister > View As > Icon** (or the background menu) shows icons. New
  listers include files without `.info` icons; **Show All** toggles them.
  Photos show the image, videos a frame (the package installs
  `ffmpegthumbnailer`) and text files their first characters; the desktop's
  **Never** preview setting turns this off. **View As > Name** returns to
  the list.
- Type the start of a name to select an icon in a lister in icon mode, on
  the desktop or in an icon group of the **Amiga** look. Type the same first
  letter again to go to the next icon with it, Backspace to take a character
  back, and Return to open the icon. After a pause of a second and a half,
  the next letter starts a new name. A key with a function assigned to it
  still runs that function, and `/`, `.`, `*` and the other command keys of
  a lister work as before. Letters such as ą or ł continue a name even when
  their AltGr shortcut has a function: at the start of a name AltGr+a of the
  `pl` layout selects **All**.
- The mouse wheel scrolls icons by the number of lines the Environment sets.
  With Shift it moves by a page and with Ctrl to the first or last icon, as
  in a list of names.
- A lister follows changes that Linux programs make in its directory.
  While a program writes to a file, for example a video encoder, the
  lister updates the size and date of the files in view about once
  a second, and you can still select files and use the menus. New files
  show up during the write too. A list sorted by size or date gets its new
  order about a second after the last write. If the directory disappears,
  the lister shows the nearest parent that still exists.
- Files dragged over a directory of another lister open it there when
  they rest on it for about 0.8 seconds, so one drag reaches a directory a
  few levels down. Dragging past the top or bottom row of a list scrolls it.
  Both need **Drop into sub-directories** on the Lister Options page, which
  Linux Opus turns on once.
- While you drag a sizing border, the title shows the size in pixels, for
  example **(800 x 600)**.
- Sizes of files above 2 GiB show in full.
- Listers, their functions and their windows run at priority 19, the highest
  in DOpus; the Priority page sets only the main process, at most 18.

### Preview selected files

In **Name** view, **Preview** stays to the right of the file list.
Selecting or deselecting entries leaves the column widths and divider in
place. Drag the divider below the header to adjust the panel width.
Click **>** in the header to collapse the panel or **<** to expand it.
A narrow lister starts with the panel collapsed. In a Dual Lister, the
preview follows the active side.

Each selected file or folder has a section in list order. The header
counts these sections. Devices and other special entries have no section.
An empty panel shows **No preview**. Use the wheel over the
panel or its vertical scrollbar to browse these sections independently of
the file list. Long names, file types and paths wrap to fit the panel
in both Intuition and GTK. In Intuition, click any line of the path to
copy it in full. In GTK you can select the path text to copy it.

- Below the folder icon, **Files** and **Folders** count the entries
  directly inside the folder, including hidden ones. **Size** adds up
  regular files in the whole tree in the background. The scan skips
  symbolic links and nested mounts. Three dots indicate work in progress
  and **Partial** means the scan could not read everything.
- A video starts muted and loops. Click the picture to pause or
  resume, and click or drag on the time bar to seek. The details include
  duration, resolution, codec and bitrate when available.
- One visible movie plays per lister, up to two across all listers.
  Click another movie to switch playback. Scrolling a movie out of view
  leaves its position saved while the entry stays selected.
- An image shows its dimensions. A text file shows its opening lines.
  Unsupported files show **No preview** above the available file details.
- With Wine available, the file list shows each visible `.exe` file's own
  icon beside its name, even with the preview panel closed. Select a Windows
  application to see the icon at a larger size in the panel. Linux Opus
  reads it without starting Wine or the application. If there is no readable
  icon, the list keeps the theme icon and the panel shows the file details.
- Previews start automatically, including on mounted shares. A **Never**
  preview setting on the desktop or file system still blocks loading
  file contents and scanning folders.
- For an [archive](#archives), Preview checks the desktop setting and the
  file system that holds the archive before unpacking files or counting
  folder contents. It unpacks each selected file in the background into
  an unnamed temporary file. Folder sizes come from the archive. A file
  above 256 MB shows **No preview**, as does an encrypted file until you
  enter the password to copy it.

To turn previews off in every lister, clear **Environment -> Lister ->
Lister Display -> Preview selected files**. **Use** applies the choice to
the current session and **Save** keeps it for future sessions.

### Archives

Double-click an archive that the default Archive, XAD filetype recognises to
browse it in the same lister; Copy to a destination lister extracts the
selected entries, and Parent at its root returns to the archive's
directory. LHA and LZX use the readers of XAD, while ZIP, 7z, RAR and TAR
(also `.tar.gz` and `.tar.xz`) use libarchive. A single compressed stream
such as `.gz` shows one file. Copying an encrypted entry of a ZIP (ZipCrypto
or AES) asks for the password, and asks again after a wrong one. Encrypted
entries of 7z and RAR archives cannot be read and give an error.

**Replace** and **Replace All** work even when the existing file is
read-only. Linux Opus unpacks the new file before replacing the old one.
If you cancel a password prompt or the archive reader fails, the original
file stays in place. **Skip** keeps one file and **Skip All** keeps all
remaining files that already exist.

**View archive** in the User Menu runs `XADOpen` for a separate lister, and
`+XADExtract` extracts the whole archive. Entries whose names would land
outside the destination (a volume, a leading or doubled `/`, a `..`) are
neither listed nor extracted. Extracted files and drawers keep the date,
permissions and comment of the archive. The umask applies as with tar.
AmigaOS bits never make a file executable.

## Opening files and running programs

A double-click on a file that no DOpus filetype claims opens it as a Linux
file manager does:

- a Linux program, or a script with `#!` that you may run, starts as a Linux
  process in the file's directory; **Run** does the same;
- a Windows program (a PE executable such as `setup.exe`) starts with Wine
  when `wine` is in `PATH`;
- anything else goes to `xdg-open`. When the desktop has no program for the
  type, DOpus asks as on the Amiga: **Open With...**, **Read** or, with the
  Filetype Sniffer on, **Sniff!**. A file you may not read gives an error.

Pictures and sounds that datatypes recognise (PNG, JPEG, MP3 ...) open the
same way, while ILBM, ANIM and 8SVX stay with Show and Play. **Play** on a
video opens the desktop's player; for audio it opens the DOpus player, which
plays through `pw-play`, `paplay` or `aplay`. `prepare-run.sh` keeps only
the filetypes that DOpus handles itself (archives, fonts, icons, themes and
the like) and moves the others to `DOpus5:Storage/Filetypes`, so those files
open in the desktop's programs. Started programs get the session's values of
`LC_ALL` and `LD_LIBRARY_PATH` and none of the files DOpus has open.

**Open With** lists the applications the desktop has for the file's type
(the default first) and **More applications...**; the chosen one starts
through `gio launch` and joins the menu. **Other...** opens the file
requester in `ROOT:usr/bin/`.

### Commands of the Linux shell

- **Opus > Execute Command** in the main menu (hold the right button over an
  empty part of the backdrop) runs a command line of the Linux shell in the directory of the source lister (the home directory
  without one; nothing for a source that is not a host directory, such as an
  FTP site). OK runs it in the background; **Terminal** runs it in the
  desktop's terminal, which shows the exit status and waits for Enter. A
  line that starts with `+` stays a DOpus command.
- **NewShell** opens the desktop's terminal in the directory of the source
  lister (the home directory without one): `x-terminal-emulator`, else
  `xdg-terminal-exec` or a known terminal.
- The internal command `Linux [TERMINAL] <command line>` runs a shell line on
  the selected files: `"$@"` for all of them, `"$1"` for the first, with
  `./` before a name that starts with `-`. `$DOPUS_SOURCE` and `$DOPUS_DEST`
  hold the source and destination directories. The User Menu uses it to
  pack tar.gz, tar.xz, zip, 7z and lha archives.
- An AmigaDOS instruction of a button, menu, hotkey or filetype is a shell
  command line. Codes such as `{f}`, `{s}`, `{d}` and `{o}` put in host paths
  and names quoted for the shell where they land, so no name runs as code;
  `{o-}` strips the suffix. A name without a host path (RAM Disk in memory,
  FTP) or a line longer than the limit runs nothing and beeps. The flags of
  the function choose the directory, the terminal, wait for close and
  whether DOpus waits for the end. Workbench, script and ARexx instructions
  stay with AmigaDOS.
- The stock banks and filetypes call Linux counterparts of Amiga programs:
  the desktop's text editor for Ed, `xdg-open` for MultiView, `file` for
  Version.
- The Terminal page of the Environment sets a terminal command of your own
  (such as `xterm -e` or `gnome-terminal --`; empty for the desktop's),
  whether it stays open and **Max. line length** in bytes. At the default of
  512 a longer expanded command stops the function.

In **Settings -> Scripts**, **Edit** opens the Function Editor for an event.
**Linux shell command** runs through `/bin/sh`, **DOpus command** runs an
internal command and **AmigaDOS script** runs through AxRT's `Execute`. A
**Workbench program** needs the AxRT executable and its Tool icon in a Linux
directory under `ROOT:`, since the loader rejects executables on `RAM:`.
ARexx needs an installed `RX`. Events marked **AxRT disk** come from the
runtime, not from mounting Linux file systems. An unrecognised DOpus command
switches the instruction to a Linux shell command, and **Export text** asks
before replacing a file.

Type `help me eliza!` in Execute Command and Eliza, the psychotherapist
hidden in the CLI of Directory Opus 5, answers in a console window. Type
after the `>` prompt; she stops when you tell her to shut up, the same line
wakes her again and `quit` closes the console.

### Copying and deleting

- When a file of the same name is in the way, the requester of Copy and
  Move also offers **Keep Both**, which gives the new file a free name such
  as `name (2).txt`, and **Replace If Newer**, which replaces each file
  older than the one copied and keeps the others for the rest of the
  operation.
- The progress window of Copy shows the bytes copied of the total, the
  current and average speed and the time left. **Pause** holds the copy
  after the current file or block and **Resume** goes on; **Abort** ends it
  while paused too. Other commands of DOpus, such as Delete, pause after
  their current file; the progress windows of modules (archives, Print,
  Format) have only Abort. On network file systems Copy does not count the total
  first, so the window shows the bytes copied and the speed without the
  time left.
- Delete moves files and directories into the Trash of the desktop
  (freedesktop.org), where file managers show them and can put them back.
  A file on another disk than the home directory goes into the Trash of
  its own disk, `.Trash-<uid>` at the top of that disk, as in file managers.
  The Trashes of the user are that of the home directory and those of the
  mounted disks and network shares (SMB, NFS, SSHFS); a share that the
  system mounts only on access counts once it is mounted.
  A file system without a Trash of the user, `RAM Disk:` and `Delete
  PERMANENT` delete for good, as does turning off **Move deleted files to
  the Trash** on the Delete page of the Environment. `Delete TRASH` moves
  into the Trash even with that option off, and a file whose disk has no
  Trash then stays where it is. While a disk or a network share with a
  Trash has less than 20% free, Linux Opus empties that Trash from its
  oldest items until 20% is free again, after a Delete and every five
  minutes. At the same times it removes
  the items deleted longer ago than **Remove files from the Trash after**
  (Delete page of the Environment, 30 days at first) from every Trash of
  the user; with the option off they stay until the space runs short.
- The **Trash** icon next to the disks of the desktop shows the empty or
  full trash image of the icon theme; it is full while any Trash of the
  user, on any disk, holds an item. Linux Opus looks into the Trash of a
  network share only after a Delete and every five minutes, so an item
  another program puts there shows within five minutes. A share that does
  not answer holds up neither the desktop nor the Trash of the local disks,
  and delays quitting by three seconds at most. A double-click opens the
  Trash view (below) in a lister, or brings an open one to the front; with
  Shift it opens another one. Files dropped on the icon go into the Trash
  without a question, as `Delete QUIET TRASH` does, and **Empty Trash** in
  its pop-up menu deletes the items of every Trash of the user for good,
  after a question. While Linux Opus empties the Trash, from this menu or
  from the Trash view, a small bar over the icon shows how far it is. The
  bar counts the files inside the deleted directories too, and does not
  appear when the Trash is empty at once.
- The Trash view shows the items of every Trash of the user in one lister.
  The Trash icon of the desktop, the **Trash** place of the device list and
  a path into the `files` directory of a Trash (such as `Trash:`) open it.
  Each Trash that holds items has a section, headed by a row with its disk
  and the number of its items: the home directory first, then the disks,
  then the network shares as Linux Opus last looked into them. An open
  view follows the Trashes: a few seconds after Empty Trash, a Delete into
  the Trash or a restore, from any lister or the desktop, it shows them
  again and keeps the selected items and the scroll position. A change by
  another program shows after the next look into the Trashes, after a
  Delete and every five minutes. An item
  shows the name it had, its size (of a directory, its whole tree), when it
  was deleted and, in the Comment field, the directory it was deleted from.
  A click on a field title sorts each section on its own; the rows of the
  sections are never selected. Under the field titles, **Restore Selected
  Items** puts the selected items back where they were deleted from and
  makes the directories that are missing there. When another file has the
  place of an item, a question offers **Keep Both**, which puts the item
  back under a numbered name (`name.2.ext`), **Skip** and **Cancel**. An
  item on another file system than its place stays in the Trash with an
  error, without a copy. **Empty Trash** deletes the items of every Trash
  of the user for good, after a question. **Delete** (a bank button or the
  `Delete` command) in the list of names deletes only the selected items of
  the view for good, after a question; it leaves the files of the other
  listers alone. `Delete` with the name of a file takes that file and leaves
  the items of the view alone. A bank button finds the view that was active last,
  although the click on the bank takes the activation from it; after a
  click in another lister it acts there. The buttons run the commands
  `TrashRestore` and `TrashEmpty`, which a button of a bank can run too. A
  double-click opens a directory of the Trash where it lies (Parent returns
  to the view) and gives a file the action of its file type. The view opens
  as a list of names. After **View As Icon** in a Trash view, it opens with
  the icons of its items, until **View As Name** in a Trash view; saving
  the Environment keeps the choice. The buttons are in the list of names
  only.
- Copy and Move of a directory reach every file of its tree, also names
  that differ only in case, names with the characters of AmigaDOS patterns,
  names longer than 107 bytes and names with `:` (see
  [Volumes and places](#volumes-and-places)). A symbolic link copies as a
  link to the same target, as `cp -a` does, and Copy does not go into a
  linked directory. A file is not copied onto itself, also when the link leads
  to the file in the destination: DOpus asks to skip it.
- `MakeLink SOFT` and `MakeLinkAs SOFT` make a symbolic link instead of a
  hard link.
- **Checksums** in the User Menu (the command `Checksum`) shows the MD5,
  SHA-1, SHA-256 or SHA-512 sums of the selected files. A sum pasted into
  **Compare** picks its algorithm and marks the files that have it; **Copy**
  puts the sums of the chosen algorithm on the clipboard as `sha256sum` and
  its relatives print them.

## Working with other programs

- **Directories from other programs.** `run-dopus <directory>` (also
  `linux-opus <directory>`) opens the directory in a new lister of the running
  Linux Opus, and a file shows selected in a new lister of its directory;
  without a running copy, the one that starts opens them. `--command
  "<DOpus command>"` runs an internal command as Execute Command does.
  **Open directories of other programs** on the Startup page of the Environment
  makes Linux Opus the desktop's program for directories (the user's
  `mimeapps.list`) and lets it answer `org.freedesktop.FileManager1` on the
  session bus, so **Show in folder** of browsers and other programs opens a
  lister; turning it off brings the previous program back.

- **Drag and drop** works between listers and other X11 programs in both
  directions. Hold **Shift** while dragging out to ask the target for a
  move. Incoming files follow the lister's drag-and-drop filetype settings.
- In a file list, choose **Copy > to paste** (**Ctrl+C**) or **Cut**
  (**Ctrl+X**). If the clicked entry belongs to the selection, the command
  takes all selected files and folders. Cut leaves them in place at half
  opacity until you paste or replace the clipboard. The other destinations
  under **Copy** still copy immediately.
- **Paste (from clipboard)** (**Ctrl+V**) copies or moves the files into
  the directory shown in the lister. A copy can be pasted again. The row
  and background menus offer Paste when the clipboard holds files or an
  image, including files copied or cut in another Linux file manager.
  An image becomes `Clipboard.png`, then `Clipboard-2.png` and so on.
- The same command in the User Menu pastes into the desktop directory
  when no lister is open. **Settings > User Menus** can remove that entry.
- **Open this folder in Terminal** and **Open this folder in VSCode**, in the
  same background menu after a separator, start the desktop's terminal in
  the directory of that lister and run `code .` there. The second item
  appears when the `code` command is in `PATH`. A lister that shows no Linux
  directory, such as the Trash, an archive or an FTP site, has neither.
- **Global hotkeys** of the hotkey bank work while another program has the
  focus if they use Control, Alt or Amiga (Super). A combination that
  another program has taken, such as a window manager shortcut, stays with
  that program.
- AxRT programs share the text of their clipboard with the X11 clipboard.
  They offer it as `UTF8_STRING` only, so a program that asks for `STRING`
  (Latin-1) gets nothing.

## GTK dialogs

Many windows open as desktop dialogs drawn by `dopus-dialog`, a GTK 3 helper
in the run directory: the Environment editor, the File Types, User Menus,
Hotkeys and Scripts lists, Function Editor, Key Finder, About, Disk Info,
Protect, Select, Search, Execute Command, the clock, progress windows,
requesters and selection lists. Alt and the underlined letter press a
button. Without the helper, DOpus uses its own windows; the Environment
editor has none of its own and does not open.

- **File choosers** for local files are GTK; Ctrl+L opens the location
  field, and Save asks before overwriting. In a **Pattern** field, **Apply**
  or Enter filters with AmigaDOS patterns. Copy, Move and the Environment
  file actions accept absolute paths up to 4095 bytes. ASL still handles
  fonts, screen modes, AmigaDOS-only locations and requests that need ASL
  hooks.
- **The Environment editor** opens at 900 by 700 pixels, or smaller to fit
  90% of the work area. Its page list holds groups whose pages show as tabs;
  **Ctrl+Page Down** and **Ctrl+Page Up** switch tabs, and **Ctrl+F**
  filters pages and settings by name. Options without a meaning on Linux are
  gone (WB Emulation, DOS patches, Hide Bad Disks, NewIcons, the WBPattern
  prefs and the Display page). **Set...** beside Default Format on Lister
  Default opens the List Format editor for new listers; **Codes** beside
  Status Text and Clock Format puts a code in at the cursor; **Test** beside
  the volume of a sound event plays its file at that volume. The editor of
  the Amiga version is not part of Linux Opus.
- **Viewers.** Read, ANSIRead, HexRead and SmartRead show local files up to
  16 MiB in a GTK viewer with Ctrl+F, F3 and Shift+F3 search and a Hex
  switch. Text shows as UTF-8, with � for other bytes; ANSIRead and SmartRead
  also take the one-byte CSI (0x9B) of Amiga ANSI text. **Show** opens Amiga
  IFF ILBM pictures (`.iff` or `.ilbm`) and images supported by GdkPixbuf in
  GTK. The window starts at actual size,
  with one screen pixel per image pixel. Scroll to see the rest of a large
  picture or press **F** to fit it to the window. Use **+** and **−** to
  zoom and **1** to return to actual size. The window follows the zoom
  until you resize it yourself. **F11** fits the image to the
  full screen without changing its proportions. Press **F11** or **Esc**
  to restore the previous zoom and window. In a narrow window, the arrow
  on the toolbar opens the remaining controls. ANIM animations still open
  in the original viewer.
- **Button banks and icon groups** open in GTK with the **Mixed** or **GTK**
  look of listers. Drag the grip at the top to move a bank, click the pencil to edit it
  in the classic layout, and right-click the grip (or Shift+F10) for the
  Actions menu. **Borderless buttons** removes the raised edges. A button
  runs its function on dropped files from one directory. An icon group takes
  local files as shortcuts; **Arrange Icons** brings back the classic layout
  for manual placement.
- **FTP**: the address book, connection and site forms, options, lister
  format and permissions open in GTK. Dragging sites onto the desktop or into
  editors needs the classic address book.
- **Key Finder** (Project menu) shows where a pressed shortcut is assigned
  and what it runs; **Type shortcut** takes one by name.
- **Information** on a Linux file or directory shows its type, location, size,
  dates, owner, group, file system, free space and permissions, and sets the
  permissions of owner, group and others. Directory sizes say "at least" when
  the 1.5-second budget runs out or part of the directory is unreadable. On a
  disk it shows the device, file system, access mode and capacity, and a pie
  of the used (red) and available (blue) space with both amounts; the share
  of the used part is the Use% of `df`. **Edit icon...** opens a GTK window
  with the image the desktop shows for the disk (its `Disk.info`, or the
  image of the icon theme) and its border and label; **Save** writes
  `Disk.info` with that image. The right-button menu of a disk icon has
  **Information** for this window and no separate Disk Information. Values
  you cannot change show as plain text, which you can select and copy.
- **Information** on an Amiga `.info` file or an object with its own icon
  opens the GTK icon editor. Click the preview to switch between the two
  images if the icon has both. Right-click it for the border and label
  settings. These are read-only for PNG icons.
  The comment and protection flags refer to the associated file or drawer
  and are unavailable when only the icon exists. Tools and projects show
  the stack size. Projects also show the default tool.
  Under **Tool Types**, click a row to edit it in the field below the
  list. **New** (Alt+N) inserts a row. Press **Enter** to finish editing,
  drag rows to reorder them or double-click a row to disable or enable it.
  Hold **Shift** while clicking **Sort** to put disabled entries last.
  **Save** applies the changes. **Cancel** discards them.
- **Volume** in the Information of a medium that the desktop mounted for you
  (under `/media/<user>/` or `/run/media/<user>/`) is a field when UDisks2
  can rename its file system while it is mounted (FAT, ext2/3/4, Btrfs and
  XFS). OK sets the new name through UDisks2, which may ask for a password;
  a message then says that the desktop and the listers show it once the
  medium is mounted again. When UDisks2 refuses the name, for example one
  too long for the file system, the window says why and stays open. Other
  disks show Volume as text.
