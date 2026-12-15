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
- **The Linux side** lives in `source/Program/linux_*_host.c`. These
  files use only Linux headers, and the Amiga code calls them through small
  interfaces: starting Linux programs, finding the desktop's applications
  and MIME types, reading the icon theme and the XDG directories, drag and
  drop with X11 programs, signals and the session.
- **The runtime** needs changes of its own: exec with tasks that really run
  in parallel, X11 window handling, global hotkeys and drag and drop, host
  files with comments and protection bits, a RAM Disk and clipboard shared
  with other programs, and many fixes. They are kept in a fork of AxRuntime
  (`deadwood2/AROS`, branch `alt-runtime`), the submodule
  `third_party/AxRuntime`.

## Scripts

`axrt/build-all.sh` builds the AxRuntime of the submodule, the xadmaster
library and the file manager. `axrt/prepare-run.sh` makes a run
directory with the runtime, the program and its default settings.
`axrt/run-tests.sh` runs probes of the runtime, GUI tests that drive the
program with xdotool under Xvfb, and a memcheck run.

The [build reference](../axrt/README.md) describes the build, the tests and
each change the port makes for AxRT, including
[how the platform is wired](../axrt/README.md#how-the-platform-is-wired) and
the [AxRT-specific code](../axrt/README.md#axrt-specific-code).
