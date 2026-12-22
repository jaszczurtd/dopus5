# DOpus5 on AxRuntime (Linux)

[AxRuntime](https://axrt.org) (AxRT) runs programs written for the Amiga API
as native Linux ELF files. It is built from AROS: Intuition windows become X11
windows, Amiga libraries are shared objects loaded with `dlopen()`, and tasks
are POSIX threads. The `x86_64-axrt` platform builds DOpus5 for it, and this
directory holds the scripts that build, package, run and test that platform.

## Quick start

```sh
git submodule update --init --depth 1 third_party/AxRuntime
axrt/build-all.sh --install-deps               # runtime and DOpus5 in ~/axrt-work
axrt/prepare-run.sh ~/axrt-work ~/dopus-axrt   # a run directory
~/dopus-axrt/run-dopus
axrt/run-tests.sh                              # the tests, on Xvfb
```

`bootstrap.sh` in the top directory runs the build and makes the Debian
package and a portable archive in one go.

## Scripts

| Script | Purpose |
| --- | --- |
| `build-all.sh` | clean build: AxRuntime from the submodule, xadmaster.library, DOpus5, symbol check |
| `check-symbols.sh` | undefined symbols of a build that neither libaxrt nor its Linux libraries provide |
| `prepare-run.sh` | a run directory with the runtime, the program and the default settings |
| `run-dopus.sh` | the launcher of a run directory (`run-dopus`) |
| `linuxfonts.py` | AxRT fonts for the fonts of the Linux desktop, run by `run-dopus` |
| `session-client.py` | registers DOpus with the session manager when started at login |
| `linuxconfig.py`, `usermenu.py`, `envcolours.py` | adapt the stock banks, filetypes, User Menu and colours for Linux |
| `guide2html.py`, `help/` | the manual as HTML pages for the help |
| `make-deb.sh` | the Debian package `linux-opus` |
| `make_release.sh`, `version` | a release: version, tag and push |
| `run-tests.sh`, `tests/` | probes, GUI tests, quit, memcheck and font tests |

Each script starts with a comment that lists its options.

## Documentation

- [Build and packages](../doc/BUILD.md): requirements, the build scripts,
  changes to the runtime, the Debian package, releases and the git hooks.
- [Using Linux Opus](../doc/USAGE.md): settings, the desktop, listers,
  opening files, shell commands and the GTK dialogs.
- [Tests](../doc/TESTING.md): `run-tests.sh`, the GUI tests and the
  diagnostic builds.
- [How the port works](../doc/ARCHITECTURE.md): the platform, the runtime
  changes, the AxRT-specific code, limitations and workarounds.
