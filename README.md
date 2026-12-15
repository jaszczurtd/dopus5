# Linux Opus

Linux Opus brings Directory Opus 5 Magellan II, the classic Amiga file
manager by Jonathan Potter and GP Software, to the Linux desktop. It is a
fork of [dopus5](https://github.com/BlitterStudio/dopus5), the maintained
open-source continuation of Directory Opus 5 for AmigaOS 3, AmigaOS 4,
MorphOS and AROS. The fork adds the `x86_64-axrt` platform:
[AxRuntime](https://axrt.org), a runtime built from AROS, runs the file
manager as a native Linux program.

Linux port: Marcin "Jaszczur" Kielesiński.

You manage files the Amiga way, with listers, button banks, menus,
requesters and filetypes, in the look of AmigaOS. Linux does the rest:
files open in the desktop's programs, travel by drag and drop to and from
other applications, and Linux Opus can draw the desktop of the session.
The port is a work in progress, a kind of an experiment, and does not yet replace a Linux file manager in every respect, but most functionality is already working quite well.

![Linux Opus on a Linux Mint desktop: two listers, the device list, a button bank, the Environment editor and the About window](doc/Dopus.png)

## Choose a task

| I want to... | Start here |
| --- | --- |
| See what works on Linux and what does not yet | [Features and limitations](doc/FEATURES.md) |
| Install a ready Debian package | [Releases](https://github.com/jaszczurtd/dopus5/releases), then [Debian package](axrt/README.md#debian-package) |
| Build and start it from source | [Getting started](#getting-started) |
| Start it after login or let it draw the desktop | [Run in an X11 session](axrt/README.md#run-in-an-x11-session) |
| Understand how an Amiga program runs on Linux | [How the port works](doc/ARCHITECTURE.md) |
| Run the tests or change the port | [Build reference](axrt/README.md) |
| Build for AmigaOS, MorphOS or AROS | [Upstream README](https://github.com/BlitterStudio/dopus5#readme) |

## Getting started

On Ubuntu 24.04 or Linux Mint 22:

```sh
git clone https://github.com/jaszczurtd/dopus5.git
cd dopus5
./bootstrap.sh
```

`bootstrap.sh` lists the missing build packages and asks before it installs
them with apt; sudo runs only `apt-get update` and `apt-get install`. Then it
fetches the AxRuntime submodule, builds the runtime and the file manager,
and leaves a Debian package and a portable `.tar.gz` in
`~/axrt-work/packages`. Unpack the archive and start `LinuxOpus/run-dopus`.
`./bootstrap.sh --help` lists the options, and the
[build reference](axrt/README.md#build) explains each step.

## Documentation

- [Features and limitations](doc/FEATURES.md)
- [How the port works](doc/ARCHITECTURE.md)
- [Build, packages, running and tests on Linux](axrt/README.md)
- [Name, licence and credits](doc/LICENSE_AND_CREDITS.md)
- [Directory Opus 5 manual](documents/DOpus5.guide) (AmigaGuide; the help
  of Linux Opus opens it in the web browser)
- [Notes of the original 2012 APL release](doc/README.legacy)

## License

Linux Opus, like Directory Opus 5, is released under the AROS Public
License (APL) version 1.1; see [`COPYING`](COPYING) and, for third-party
parts, [`THIRD_PARTY_NOTICES.md`](THIRD_PARTY_NOTICES.md). "Directory Opus"
is a registered trademark of GP Software, and its licence does not allow
the name on Linux, hence the name Linux Opus. The full notice and the
credits are in [Name, licence and credits](doc/LICENSE_AND_CREDITS.md).
