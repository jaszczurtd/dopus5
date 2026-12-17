/*
Directory Opus 5
AxRT (Linux) port: folders and commands that other programs send to the
running DOpus, host side
This program is free software; you can redistribute it and/or
modify it under the terms of the AROS Public License version 1.1.
*/

#ifndef LINUX_REMOTE_HOST_H
#define LINUX_REMOTE_HOST_H

#include <stddef.h>

/* The DOpus that holds the instance lock listens, through its dialog helper
   (linux_dialog_remote.c), on the Unix socket "remote" beside the lock, in
   the private directory /tmp/.linux-opus-<euid> (mode 0700, owned by the
   user). Only programs of the same user get through: the server checks the
   user of the client (SO_PEERCRED) and the client that of the server. A
   client sends lines "<kind> <hex>\n", the text of the line as hex bytes,
   and shuts its side down after the last; the server answers "ok <n>\n",
   the number of lines it took. */

/* What a line asks for: open a folder in a new lister, show an item
   selected in a new lister of its folder, run a command of DOpus */
enum RemoteKind { REMOTE_OPEN = 1, REMOTE_SHOW, REMOTE_COMMAND };

#define REMOTE_TEXT_MAX 4096 /* bytes of the text of a line, with its terminator */
#define REMOTE_LINES_MAX 64	 /* lines of one connection */

/* The path of the socket in out (size bytes); dir is the directory of the
   socket (tests), NULL for the private directory, made when missing. 0 when
   the directory is no directory of the user's own with mode 0700, or the
   path does not fit a socket address */
int remotehost_socket_path(const char *dir, char *out, size_t size);

/* Listens on path. A socket of the user found there (left by a DOpus that
   ended; only the holder of the instance lock listens) gives way; anything
   else stays and the call fails. The socket is close-on-exec and does not
   block. -1 on failure */
int remotehost_listen(const char *path);

/* Removes the socket at path when it is still the one the last
   remotehost_listen() made there (a DOpus that started since keeps its
   own) */
void remotehost_unlisten(const char *path);

/* What remotehost_serve() calls for each valid line */
typedef void RemoteTake(void *data, int kind, const char *text);

/* Takes one waiting connection and reads its lines for up to timeout_ms,
   calling take for each valid one, then answers. Returns the number of
   lines taken, -1 for no connection or one of another user */
int remotehost_serve(int listen_fd, int timeout_ms, RemoteTake *take, void *data);

/* Sends the lines (kinds[i], texts[i]; count of them) to the DOpus
   listening at path and waits up to timeout_ms for its answer. Returns the
   number of lines it took; -1 when no DOpus of the user listens there or an
   argument is not valid */
int remotehost_send(const char *path, const int *kinds, const char *const *texts, int count, int timeout_ms);

/* The kind a word names ("open", "show", "command"), 0 for none */
int remotehost_kind(const char *word);

/* The word of a kind, NULL for none */
const char *remotehost_word(int kind);

/* Does text suit kind: for open and show an absolute path without empty,
   "." or ".." parts (a trailing slash is allowed), for a command one line;
   shorter than REMOTE_TEXT_MAX and not empty */
int remotehost_valid(int kind, const char *text);

#endif
