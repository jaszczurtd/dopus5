# Features and limitations

[Back to README](../README.md)

Linux Opus runs on x86_64 Linux under X11. The reference systems are Linux
Mint 22 with MATE and Ubuntu 24.04.

The port is a work in progress. The lists below describe its current state.

## Features

- Linux Opus runs as a native Linux program. It can draw the desktop of a
  MATE session, with volume icons and the files of the XDG desktop folder,
  start after login and quit cleanly when the session ends.
- An icon in the tray of the desktop panel opens a lister, the Environment
  editor, About or Quit.
- A minute after the start and then once a day, Linux Opus checks GitHub
  for a new release and shows a bubble of the desktop that opens its page.
  An option of the Environment editor turns the check off.
- The Linux file system appears as volumes: `ROOT:` is `/`, shown as
  `ROOT (/)` in lister titles and the device list, and `HOME:` is the home
  directory. The device list and the desktop also show the XDG user
  directories, mounted media and the RAM Disk.
- The device list also shows GTK bookmarks, the locations of GVfs, the
  files used recently and the Trash, and the capacity of each volume.
- The path field of a lister shows Linux paths such as `/mnt/nas` and
  takes them typed, with `~` for the home directory. Alt+Left and Alt+Right
  go back and forward through the directories a lister showed, and Ctrl+H
  shows or hides hidden files.
- In Name view a [preview panel](USAGE.md#preview-selected-files) shows
  selected files and folders. It plays video without sound and shows
  pictures, including ILBM, and the first lines of text files. With Wine
  installed, both the list and the panel show embedded Windows application
  icons.
  For folders it shows file and folder counts and calculates the total
  size in the background.
- Delete moves files into the Trash of the desktop, which Linux Opus
  empties from its oldest items while the file system has less than 20%
  free.
- Copy offers Keep Both and Replace If Newer when names clash, and its
  progress window shows the speed and the time left and can pause.
- Files dragged over a folder of another lister open it after a moment, so
  one drag reaches a directory a few levels down.
- Other programs open folders in Linux Opus: `linux-opus <folder>`, the
  desktop's program for folders and `org.freedesktop.FileManager1`.
- With **Always sort folders by name** in the List Format editor, folders
  stay in A to Z order while the files sort by date, size or another
  column. Colours given to files and folders with **Set Colour...** stay
  after a reread and a restart.
- The Information window of a disk shows its use as a pie. A medium the
  desktop mounted through UDisks2 can get a new name there.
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
- **Cut**, **Copy > to paste** and **Paste (from clipboard)** work across
  Intuition and GTK file lists and with Linux file managers. Cut entries
  appear at half opacity. Paste also saves a clipboard image as PNG.
  With no lister open, the User Menu pastes into the desktop folder.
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
  extraction, also encrypted ZIP, 7z and RAR archives after a password.
- Checksums shows the MD5, SHA-1, SHA-256 and SHA-512 sums of files and
  finds the file that has a pasted sum.
- Text on the clipboard of AxRT programs is shared between them and with
  the X11 clipboard.
- All text is UTF-8: names, fields, window titles, the clipboard and the
  GTK windows. Keys type the characters of the X keyboard layout, so AltGr+a
  of the `pl` layout gives ą, and names sort as the session's language
  orders them, regardless of case.
- With Wine installed, a double-click on a Windows program starts it in
  Wine.

## Limitations

- It does not yet replace a Linux file manager in every respect.
- Only x86_64 Linux with X11 is supported; Wayland is not.
- The desktop keeps the screen size the program started with; after a
  change of the resolution, restart it. With two monitors the desktop spans
  the X screen as it was at start, and AxRT has a known problem with menus.
- Hotkeys without Control, Alt or Amiga, and the default pop-up key, work
  only while Linux Opus has the focus.
- The type-ahead field of a lister shows its frame but not the typed text.
- Dead keys, Compose and input methods such as IBus type nothing. Both Alt
  keys give the third level of a key, so in the `pl` layout left Alt+a also
  types ą.
- Files dragged from a Linux program do not open folders of a lister on
  the way; they go where you drop them.
- ARexx is outside the scope of the port and has not been tested.
- The Access column, its in-place editor, the Protect window and the
  preview use the Linux permissions of the owner, group and others, for
  example `rwxr-xr-x`, with setuid, setgid and the sticky bit. ACLs can
  affect your actual access. The AmigaOS flags hold, script, pure, archive
  and delete change only through `Protect` with `SET` or `CLEAR`, and
  selecting by protection still uses the eight Amiga flags.
- The tests of the FTP module cover its GTK windows, and logging in and
  copying one file in each direction with a small FTP server on the same
  machine. For audio playback the tests check which player starts and with
  what volume, not the sound itself.
- An ELF file that is neither an AxRT program nor a Linux program (a shared
  library, for example) does not start.

The technical side of these limits is in
[Current limitations](ARCHITECTURE.md#current-limitations) and
[Workarounds](ARCHITECTURE.md#workarounds) of How the port works.
