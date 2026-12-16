# Linux Opus

Linux Opus is a native Linux port of Directory Opus 5 Magellan II, the classic Amiga file manager by Jonathan Potter and GP Software. It runs directly on Linux without any emulation.

It is a fork of [dopus5](https://github.com/BlitterStudio/dopus5), the maintained open-source continuation of Directory Opus 5 for AmigaOS 3, AmigaOS 4, MorphOS and AROS.

The fork adds the `x86_64-axrt` platform, allowing the file manager to be compiled as a native Linux executable. [AxRuntime](https://axrt.org), an AROS-based runtime, provides the required AmigaOS-compatible APIs without emulating Amiga hardware.

Linux port: Marcin "Jaszczur" Kielesiński.

You manage files the Amiga way, with listers, button banks, menus,
requesters and filetypes, in the look of AmigaOS. Linux does the rest:
files open in the desktop's programs, travel by drag and drop to and from
other applications, and Linux Opus can draw the desktop of the session.
The port is a work in progress, a kind of an experiment, and does not yet replace a Linux file manager in every respect, but most functionality is already working quite well.

![Linux Opus on a Linux Mint desktop: two listers, the device list, a button bank, the Environment editor and the About window](doc/Dopus.png)

## Getting started

[Install a ready Debian package](https://github.com/jaszczurtd/dopus5/releases), or you can compile it on Ubuntu 24.04 or Linux Mint 22:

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
`./bootstrap.sh --help` lists the options, and
[Build and packages](doc/BUILD.md) explains each step.

## Documentation

- [Features and limitations](doc/FEATURES.md)
- [Using Linux Opus](doc/USAGE.md)
- [Build and packages](doc/BUILD.md)
- [Tests](doc/TESTING.md)
- [How the port works](doc/ARCHITECTURE.md)
- [Name, licence and credits](doc/LICENSE_AND_CREDITS.md)
- [Directory Opus 5 manual](documents/DOpus5.guide) (AmigaGuide; the help
  of Linux Opus opens it in the web browser)
- [Notes of the original 2012 APL release](doc/README.legacy)
- [Build for AmigaOS, MorphOS or AROS](https://github.com/BlitterStudio/dopus5#readme)


## License

Linux Opus, like Directory Opus 5, is released under the AROS Public
License (APL) version 1.1; see [`COPYING`](COPYING) and, for third-party
parts, [`THIRD_PARTY_NOTICES.md`](THIRD_PARTY_NOTICES.md). "Directory Opus"
is a registered trademark of GP Software, and its licence does not allow
the name on Linux, hence the name Linux Opus. The full notice and the
credits are in [Name, licence and credits](doc/LICENSE_AND_CREDITS.md).
