# Name, licence and credits

[Back to README](../README.md)

## The name and the licence restriction

"Directory Opus" is a registered trademark of GP Software. Directory Opus 5
was released under the AROS Public License, and its trademark licence
allows the name only on Amiga-like platforms (AmigaOS, MorphOS, AROS and
compatible systems); it rules out Linux by name. That is why the Linux port
is called Linux Opus. The licence of the code is not affected: everything
here stays under the APL 1.1, and the Amiga platforms built from this tree
are still Directory Opus 5.

The interface of the Linux build still shows the original name in places,
for example in requester titles and in the quit message.

## License and trademarks

Directory Opus 5 is released under the **AROS Public License (APL) version
1.1**; see [`COPYING`](../COPYING).

Optional builds may include or link third-party components. In particular,
the FTP module's SFTP support uses libssh2 and zlib; see
[`THIRD_PARTY_NOTICES.md`](../THIRD_PARTY_NOTICES.md) for the relevant
license texts.

"Directory Opus" is a registered trademark of GP Software. The APL trademark
licence limits use of the mark to Amiga-like platforms (AmigaOS, MorphOS,
AROS, and compatibles); use on Windows, macOS, Linux, etc. is **not**
permitted.

The release of Directory Opus 5 under the APL does **not** affect the
commercial status of *Directory Opus for Windows*. See
<https://www.gpsoft.com.au> for that product.

## Credits

- **Jonathan Potter / GP Software**: original Directory Opus 5 / Magellan II
  (1993-2012)
- **DOPUS5 Open Source Team**: initial post-APL GCC ports and platform work
  for OS3 / OS4 / MorphOS / AROS (2012-2013)
- **Dimitris Panokostas** ([@midwan](https://github.com/midwan)): maintainer
  of the upstream dopus5 (2023-present)
- **Marcin "Jaszczur" Kielesiński** ([@jaszczurtd](https://github.com/jaszczurtd)):
  the Linux port, Linux Opus
- All other contributors listed in [`AUTHORS`](AUTHORS) and the upstream
  [contributor graph](https://github.com/BlitterStudio/dopus5/graphs/contributors)
- The developers of [AxRuntime](https://axrt.org) and AROS, on which the
  Linux port runs

Special thanks to Olaf Schönweiß and the
[power2people.org](https://www.power2people.org) contributors who funded the
original 2012 open-source release.
