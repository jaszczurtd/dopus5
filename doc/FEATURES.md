# Features and limitations

[Back to README](../README.md)

Linux Opus runs on x86_64 Linux under X11. The reference systems are Linux
Mint 22 with MATE and Ubuntu 24.04.

The port is a work in progress. The lists below describe its current state.

## Features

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
- Files copied or cut in a Linux file manager land in the current lister
  through **Paste from Clipboard**, at the bottom of the User Menu or in the
  lister's background menu. An image on the clipboard, such as a
  screenshot, becomes a PNG file there; with no lister open, both go to the
  desktop folder.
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

- It does not yet replace a Linux file manager in every respect.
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
- The tests cover the GTK windows of the FTP module, but not a connection
  to a server or file transfers. For audio playback they check which player
  starts and with what volume, not the sound itself.
- An ELF file that is neither an AxRT program nor a Linux program (a shared
  library, for example) does not start.
- An AxRT program occasionally hangs at start-up before it opens its first
  window (in one test loop, one start out of 24). The cause is not known
  yet.

The technical side of these limits is in
[Current limitations](ARCHITECTURE.md#current-limitations) and
[Workarounds](ARCHITECTURE.md#workarounds) of How the port works.
