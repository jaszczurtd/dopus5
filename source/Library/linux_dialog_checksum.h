/*

Directory Opus 5
AxRT (Linux) port: the Checksums window of dopus-dialog (--checksum)

This program is free software; you can redistribute it and/or
modify it under the terms of the AROS Public License version 1.1.

*/

#ifndef DOPUS_LINUX_DIALOG_CHECKSUM_H
#define DOPUS_LINUX_DIALOG_CHECKSUM_H

/* The Checksums window for the files named (paths, as they show and as the
   copied list names them; relative to the working directory): it reads
   each file once in a thread for its MD5, SHA-1, SHA-256 and SHA-512 sums
   and shows those of the kind chosen in Algorithm. A sum pasted into
   Compare chooses its kind and marks the files that have it. Copy puts the
   sums of every file read on the clipboard in the format of sha256sum (and
   md5sum, sha1sum, sha512sum), which their -c option checks. Needs GTK
   started; returns the exit status of dopus-dialog. */
int dialog_checksum_run(int count, char **files);

#endif
