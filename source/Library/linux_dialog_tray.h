/* Directory Opus 5, AxRT (Linux) port. */
#ifndef DOPUS_LINUX_DIALOG_TRAY_H
#define DOPUS_LINUX_DIALOG_TRAY_H

#include <gdk-pixbuf/gdk-pixbuf.h>
#include <glib.h>

/* The check for a new version that the helper of the icon runs
   (linux_dialog_update.c): the version of DOpus, the host path of the file
   of the check, and whether it is on */
struct DialogTrayUpdate
{
	const char *version, *state;
	gboolean on;
};

/* The icon of DOpus in the tray of the desktop, with a menu of the labels
   (UTF-8; an empty label is a line between entries). A click on entry n
   writes "button n" to standard output, a click on the icon itself
   "code 1". icon may be NULL. Runs until standard input ends or says
   "quit"; "update-check 0|1" there turns the check for a new version off
   or on. Returns the exit code of the helper (1 without a session bus). */
int dialog_tray_run(const char *title,
					char *const *labels,
					int count,
					GdkPixbuf *icon,
					const struct DialogTrayUpdate *update);

/* The lines DOpus writes to a helper without a window (the icon, the
   channel of linux_dialog_remote.c): the line read so far */
struct DialogInputLine
{
	char text[64];
	size_t used;
};

/* Reads what fd holds and gives each whole line to take (a longer line
   keeps its start), up to the line for which take returns FALSE. Returns
   FALSE then, or when the input ended or failed. */
gboolean dialog_input_lines(int fd,
							struct DialogInputLine *line,
							gboolean (*take)(const char *text, void *data),
							void *data);

#endif
