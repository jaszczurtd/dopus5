# Build and packages

[Back to README](../README.md)

This page covers building Linux Opus from source, the Debian package and
releases. `bootstrap.sh` in the top directory runs the whole chain in one go;
the sections below describe the scripts it calls, for when you need one step
on its own.

## Requirements

An x86_64 Linux system with the AxRT build dependencies. The reference
systems are Ubuntu 24.04 and Linux Mint 22; other Debian and Ubuntu releases
may lack some package names. `axrt/build-all.sh --print-deps` lists the
packages. Selection previews link to FFmpeg through `libavformat-dev`,
`libavcodec-dev`, `libavutil-dev` and `libswscale-dev`. The build also
installs `ffmpeg` and `ffmpegthumbnailer`.

## bootstrap.sh

```sh
./bootstrap.sh [--yes] [--deps-only] [--work <dir>] [--out <dir>]
               [--clean-runtime] [--ports-sources <dir>]
```

The script installs the missing build packages (apt through sudo, after a
question), fetches the AxRuntime submodule, runs `make-deb.sh` and packs the
run directory of `prepare-run.sh` as a portable `linux-opus-<version>.tar.gz`.
Both packages land in `<work>/packages` (default `~/axrt-work/packages`),
each with a `.sha256` file, and replace those of earlier runs.

- `--yes` installs the packages without the question; `--deps-only` stops
  after them.
- sudo runs only `apt-get update` and `apt-get install`, and only when a
  package is missing. apt may not remove anything (`--no-remove`): a
  conflicting package, such as a cross compiler with `gcc-multilib`, stops
  the script until you remove it by hand.

## Clean build

`axrt/build-all.sh` builds everything from the pinned sources:

1. AxRuntime from the submodule `third_party/AxRuntime`: the branch
   `alt-runtime-dopus` of `deadwood2/AROS`, which holds the runtime changes
   of the port. The script copies the submodule to `$WORK/AROS` and builds the debug
   variant there, so local changes in the submodule build too and the
   submodule itself stays untouched.
2. xadmaster.library and its headers from `aros-development-team/contrib`
   (`workbench/libs/xad`, a pinned commit).
3. DOpus5 from this repository: `make x86_64-axrt all AXRT_SDK=<Development>`.
4. `check-symbols.sh`: undefined symbols that neither libaxrt nor the Linux
   libraries it loads provide.

```sh
git submodule update --init --depth 1 third_party/AxRuntime  # once, after a clone
axrt/build-all.sh --install-deps      # apt packages, then the build
WORK=/path/to/work axrt/build-all.sh  # default work directory: ~/axrt-work
```

| Option or variable | Effect |
| --- | --- |
| `--install-deps` | install all build packages with apt first |
| `--install-missing` | install only the missing ones |
| `--reuse-runtime` | keep the runtime in `$WORK` when it comes from the same submodule files; DOpus5 always builds clean |
| `--ports-sources <dir>` | seed the sources the AxRT build downloads from a directory of an earlier build |
| `--test` | also install the test packages and run `run-tests.sh` ([Tests](TESTING.md)) |
| `WORK` | work directory; the script deletes and rebuilds the AxRT build tree in it |
| `JOBS` | parallel make jobs (default: `nproc`) |

A checkout without the submodule gets it first. `$WORK/logs` keeps the build
logs, `unresolved-symbols.txt`, `portssources.sha256` (the sources the AxRT
build fetched) and `versions.txt`: the submodule commit (marked "with local
changes" when its files differ), a checksum of its files, the AROS-Contrib
commit, the compiler and the system.

## Incremental build

With an AxRT build in place, rebuild DOpus5 alone:

```sh
make -C source x86_64-axrt all AXRT_SDK=<work>/alt-runtimelinux-x86_64-d/bin/runtimelinux-x86_64/AROS/Development
axrt/check-symbols.sh source/bin.x86_64-axrt <AXRT_SDK>
```

The results land in `source/bin.x86_64-axrt`: `DirectoryOpus`,
`dopus5.library`, the `*.module` files, `DOpusRT5`, `LoadDB`, `viewfont` and
`LoadDOpusLib`. `SANITIZE=thread` or `SANITIZE=address` builds a sanitizer
variant into `bin.x86_64-axrt-thread` or `-address`
([Diagnostics](TESTING.md#diagnostics)).

## Changing the runtime

To test a modified runtime, change the files in `third_party/AxRuntime` and
run `build-all.sh`: it builds the submodule as it is. To keep the change,
commit it on `alt-runtime-dopus`, push it and commit the new submodule
commit here. Commits on that branch follow the style of `deadwood2/AROS`,
`component: description`, as in `emul-handler: handle 255-byte host names
in examine()`, and carry no attribution lines
([Git hooks](#git-hooks)).

```sh
git -C third_party/AxRuntime config core.hooksPath .githooks  # once per clone
git -C third_party/AxRuntime switch -c alt-runtime-dopus     # once per clone
git -C third_party/AxRuntime commit -a -m "emul-handler: ..."
git -C third_party/AxRuntime push origin HEAD:alt-runtime-dopus
git add third_party/AxRuntime
```

A fresh submodule checkout is a shallow clone, detached at the commit this
repository records, and `switch -c` starts the branch there. The push takes
only commits on top of the newest `alt-runtime-dopus`; when the branch has
moved on, `git -C third_party/AxRuntime pull --rebase origin
alt-runtime-dopus` puts them there first. The submodule URL is the HTTPS one,
so pushing needs credentials for it or an SSH push URL
(`git -C third_party/AxRuntime remote set-url --push origin
git@github.com:deadwood2/AROS.git`).

The shallow clone fetches only the default branch of `deadwood2/AROS`, so
`git submodule update --remote` cannot find `alt-runtime-dopus` there. To
move the submodule to the newest commit of the branch, fetch it by name:

```sh
git -C third_party/AxRuntime fetch --depth 1 origin alt-runtime-dopus
git -C third_party/AxRuntime switch --detach FETCH_HEAD
git add third_party/AxRuntime
```

## Debian package

```sh
axrt/make-deb.sh [--work <dir>] [--out <dir>] [--clean-runtime] [--ports-sources <dir>]
sudo apt install ~/axrt-work/deb/linux-opus_*_amd64.deb
```

`make-deb.sh` runs `build-all.sh` (apt installs the missing build packages
through sudo), packages the run directory of `prepare-run.sh` and checks the
package. A runtime already built in `--work` from the same submodule files
stays unless you pass `--clean-runtime`; DOpus5 always builds clean. The
package goes to `--out` (default `<work>/deb`) and replaces older ones
there. The last line is `make-deb: PASS <package>` or
`make-deb: FAIL (<step>)`, with exit status 0 or 1.

Installing the package with apt pulls in `ffmpeg`, the shared FFmpeg
libraries used by `dopus-preview` and `ffmpegthumbnailer` for icon thumbnails.
The development headers are only needed for a build.

The version comes from `axrt/version` and the release tags
`linux-opus-v<version>`: `0.1-1` on the commit tagged `linux-opus-v0.1`,
`0.1+3.g1234abc-1` three commits later, `0.0+git.1234abc-1` before the first
tag, `.dirty` for uncommitted changes and `<version>+local.<build time>-1`
outside a git checkout. Each build sorts after the one before. A tagged
commit whose `axrt/version` differs from the tag stops the script.
`VERSION` overrides the whole Debian version, `DEB_MAINTAINER`
("Name <address>") the maintainer and `SOURCE_DATE_EPOCH` the build time.
When building an archive without Git metadata, set `DEB_MAINTAINER` to a
valid contact. Lintian rejects local addresses with an unqualified host name.

## Releases

`axrt/make_release.sh` (or `axrt/make_release.sh 1.0` for a version of your
choice) needs a clean tree. It raises the revision in `axrt/version`,
commits it, tags the commit `linux-opus-v<version>` and pushes the branch and
the tag. The tag starts the GitHub workflow `linux-opus-deb`, which runs
`make-deb.sh` on Ubuntu 24.04 and publishes the package as a release. Started
by hand (Actions, "Run workflow"), the workflow keeps the package as an
artifact.

The workflow fetches the submodule commit from `deadwood2/AROS`, so
`make_release.sh` first checks that the origin of the submodule has it: push
the runtime commits to `alt-runtime-dopus` before a release. The workflow
caches the AxRuntime build until the submodule commit or `build-all.sh`
changes.

## What the package installs

The package puts the program, the runtime and the default settings in
`/usr/lib/linux-opus`, and adds the command `linux-opus`, a menu entry, an
icon and a manual page. apt brings the libraries it needs (GTK 3,
libarchive, X11, pango). The binaries keep their symbols, so stack traces
stay readable.

- The X11 driver opens `libXxf86vm.so.1` at startup. The package requires
  `libxxf86vm1`; a portable installation needs it on the system too.
- The keyboard driver opens `libxkbcommon.so.0` to turn keys into
  characters, and the package requires `libxkbcommon0`. Without it, only
  keys of Latin-1 and of Unicode keysyms type; the older X keysyms of other
  letters, such as ą, ł and ż of the `pl` layout, type nothing.
- Both packages carry the JPEG library of the build system and its notices
  in `lib/jpeg/`, which only `jpeg.datatype` searches. A build from Mint
  with `libjpeg.so.8` therefore opens JPEGs on Debian with `libjpeg.so.62`.
  The Debian build checks the private copy against the installed library
  and the file checksum recorded by dpkg for libjpeg-turbo. The Lintian
  exception for embedded libjpeg applies only to that exact library path.
  Rebuild the packages to pick up libjpeg updates.
- `prepare-run.sh` checks that the ELF stack of `exec.library` is
  read/write. An older AxRuntime build can ask for an executable stack,
  which glibc 2.41 refuses at startup; rebuild the runtime from the current
  submodule.

The installation is read-only, while DOpus and the runtime write into the
directory they run from. On its first start `linux-opus` makes the user's
run directory, `${XDG_DATA_HOME:-$HOME/.local/share}/dopus5`: links to the
runtime and libraries in `/usr/lib/linux-opus`, and copies of `DOpus5`,
`USERSYS` and the icon sets (AxRT does not load a module through a link, and
`DOpus5:` is the program's own directory). A new package version replaces
the program, its libraries, modules and help there; button banks,
filetypes, environments and `USERSYS` belong to the user and stay. To start
again from the default settings, quit Linux Opus and remove
`~/.local/share/dopus5`.

The installation asks whether Linux Opus starts when a user logs in (no by
default, and no question in a non-interactive installation). Yes puts the
menu entry into `/etc/xdg/autostart` for every user;
`sudo dpkg-reconfigure linux-opus` asks again. Each user can override it
with **Start at login** ([Using Linux Opus](USAGE.md#start-at-login)).
`sudo apt remove linux-opus` takes the system entry away and leaves the user
directories; the menu entry has `TryExec=linux-opus`, so a user's autostart
entry left behind starts nothing. `sudo apt purge linux-opus` also forgets
the answer.

## Git hooks

Enable the hooks of the repository once per clone:

```sh
git config core.hooksPath .githooks
```

- `.githooks/pre-commit` tidies the lines a commit adds or changes: LF line
  ends, no trailing blanks, a final newline, ASCII instead of curly quotes,
  dashes, the arrow and the ellipsis, and clang-format with `_clang-format`
  for C and C++. Unchanged lines keep the upstream form; catalog files
  (`.cd`, `.ct`) and patches keep their trailing blanks. The hook fixes the
  staged version, and the working file only when it has no unstaged changes.
  `PRECOMMIT_DRY_RUN=1 .githooks/pre-commit` lists what it would change.
- `.githooks/commit-msg` accepts Conventional Commits,
  `type(scope): subject` (feat, fix, docs, style, refactor, perf, test,
  build, ci, chore, revert; scope and `!` optional), with a subject of at
  most 100 characters. It turns the same punctuation into ASCII and removes
  `Co-authored-by:` lines. A merge needs such a message too, for example
  `chore(merge): merge upstream master <commit>`.

The branch `alt-runtime-dopus` of the submodule has its own
`.githooks/commit-msg`, enabled in the submodule with the same setting. It
accepts `component: description`, where the component names the part of the
tree (`intuition`, `gfx.hidd`, `usb/poseidon`) and holds letters, digits and
`. _ / + -`. It refuses `type(scope):` and the bare types of Conventional
Commits, keeps the subject at 100 characters or less and lets through the
merge, revert and `fixup!` messages that git writes. It turns the same
punctuation into ASCII and removes attribution lines: `Co-authored-by:`,
lines that start with `Assisted by`, `Generated with` or the like, and lines
that start with the robot emoji.
