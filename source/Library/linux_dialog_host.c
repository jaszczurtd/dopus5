/*

Directory Opus 5
AxRT (Linux) port: dialogs of the Linux desktop for simple requesters

This program is free software; you can redistribute it and/or
modify it under the terms of the AROS Public License version 1.1.

*/

/*
 * Host headers only; linux_dialog.c sees these functions through
 * linux_dialog_host.h. The helper gets the request as lines on its standard
 * input, one item per line:
 *
 *   pid <process id of DOpus>      parent <address of the Intuition window>
 *   modal 0|1                      title <text>
 *   text <one line of the message>
 *   button <label>                 okay <position of the Return button>
 *   show
 *
 * and answers on its standard output with "shown" once the dialog is on the
 * screen, then "button <position>" or "code <value>" (a key without a button
 * of its own, or the close button: 1 for y, 0 for n, Escape and close).
 * Later lines to the helper: "activate", "quit". Both directions go through
 * one socket, so that writing to a helper that has died cannot raise
 * SIGPIPE in DOpus (MSG_NOSIGNAL).
 */

#define _GNU_SOURCE /* posix_spawn_file_actions_addclosefrom_np */
#include <errno.h>
#include <fcntl.h>
#include <poll.h>
#include <signal.h>
#include <spawn.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/socket.h>
#include <sys/stat.h>
#include <sys/types.h>
#include <unistd.h>
#include <dos/hostnames.h>
#include "linux_dialog_host.h"
#include "linux_host_env.h"
#include "linux_filechooser_protocol.h"

/* A changed answer of a form field: as it is, or with the ':' of Linux names
   back as U+F03A (<dos/hostnames.h>; the helper shows them as ':') after
   the value of ':' it keeps */
enum {
	ANSWER_TEXT,   // as it is
	ANSWER_PATH,   // "VOLUME:path" (file, directory, path list)
	ANSWER_PLACE,  // "NAME:VOLUME:path" (place list)
};

struct DialogHost
{
	pid_t pid;
	int fd;							  // DOpus's end of the socket
	size_t used;					  // bytes in buf
	unsigned char answers[DIALOG_FORM_FIELDS_MAX];	// ANSWER_* of each form field
	char *given[DIALOG_FORM_FIELDS_MAX];			// a text of a form field with U+F03A, as DOpus gave it
	char buf[CHOOSER_PATH_HEX + 16];  // start of the next line from the helper
};

int dialoghost_usable(const char *program)
{
	struct stat st;

	return program && *program && stat(program, &st) == 0 && S_ISREG(st.st_mode) && access(program, X_OK) == 0;
}

/************************************ Request ************************************/

typedef struct
{
	char *data;
	size_t len, size;
	int failed;
} Text;

static void text_add(Text *t, const char *s, size_t n)
{
	if (t->failed)
		return;
	if (t->len + n + 1 > t->size)
	{
		size_t size = (t->len + n + 1) * 2;
		char *data = realloc(t->data, size);

		if (!data)
		{
			t->failed = 1;
			return;
		}
		t->data = data;
		t->size = size;
	}
	memcpy(t->data + t->len, s, n);
	t->len += n;
	t->data[t->len] = 0;
}

/* Text for the helper, a program of Linux: each U+F03A (a ':' of a Linux
   name, <dos/hostnames.h>) as ':'. Text itself or *copy (to free) */
static const char *text_shown(const char *text, char **copy)
{
	*copy = NULL;
	if (!text || !strstr(text, HOSTNAME_COLON_UTF8) || !(*copy = strdup(text)))
		return text;
	HostNameFromAmiga(*copy);
	return *copy;
}

/* One line "<key> <value>": the value up to its first line end */
static void text_item(Text *t, const char *key, const char *value)
{
	char *copy;
	const char *shown = text_shown(value ? value : "", &copy);
	size_t n = strcspn(shown, "\r\n");

	text_add(t, key, strlen(key));
	text_add(t, " ", 1);
	text_add(t, shown, n);
	text_add(t, "\n", 1);
	free(copy);
}

static void text_number(Text *t, const char *key, unsigned long value, int hex)
{
	char num[32];

	snprintf(num, sizeof(num), hex ? "%lx" : "%lu", value);
	text_item(t, key, num);
}

/* "text" lines: the message line by line */
static void text_lines(Text *t, const char *key, const char *message)
{
	const char *line = message ? message : "";

	for (;;)
	{
		size_t n = strcspn(line, "\n");
		char *copy = strndup(line, n);

		if (!copy)
		{
			t->failed = 1;
			return;
		}
		text_item(t, key, copy);
		free(copy);
		if (!line[n])
			break;
		line += n + 1;
	}
}

/************************************ Starting ************************************/

static int send_all(int fd, const char *data, size_t len)
{
	while (len > 0)
	{
		ssize_t r = send(fd, data, len, MSG_NOSIGNAL);

		if (r <= 0)
		{
			if (r < 0 && errno == EINTR)
				continue;
			return 0;
		}
		data += r;
		len -= r;
	}
	return 1;
}

static DialogHost *start(const char *program, Text *req)
{
	posix_spawn_file_actions_t fa;
	posix_spawnattr_t attr;
	char *argv[] = {(char *)program, 0};
	sigset_t none, all;
	DialogHost *d;
	char **env;
	int fds[2], err;

	if (req->failed || !(d = calloc(1, sizeof(*d))))
		return 0;
	if (socketpair(AF_UNIX, SOCK_STREAM | SOCK_CLOEXEC, 0, fds) != 0)
	{
		free(d);
		return 0;
	}
	if (!(env = hostenv_environ()))
	{
		close(fds[0]);
		close(fds[1]);
		free(d);
		return 0;
	}

	// The child uses the desktop environment and keeps only the dialog socket.
	sigemptyset(&none);
	sigfillset(&all);
	posix_spawnattr_init(&attr);
	posix_spawnattr_setsigmask(&attr, &none);
	posix_spawnattr_setsigdefault(&attr, &all);
	posix_spawnattr_setflags(&attr, POSIX_SPAWN_SETSIGMASK | POSIX_SPAWN_SETSIGDEF);
	posix_spawn_file_actions_init(&fa);
	posix_spawn_file_actions_adddup2(&fa, fds[1], 0);
	posix_spawn_file_actions_adddup2(&fa, fds[1], 1);
#if defined(__GLIBC__) && (__GLIBC__ > 2 || (__GLIBC__ == 2 && __GLIBC_MINOR__ >= 34))
	posix_spawn_file_actions_addclosefrom_np(&fa, 3);
#endif
	err = posix_spawn(&d->pid, program, &fa, &attr, argv, env);
	posix_spawn_file_actions_destroy(&fa);
	posix_spawnattr_destroy(&attr);
	hostenv_free(env);
	close(fds[1]);
	d->fd = fds[0];

	if (err || !send_all(d->fd, req->data, req->len))
	{
		if (err)
			d->pid = 0;
		dialoghost_stop(d);
		return 0;
	}
	return d;
}

static void common_request(Text *req, const char *title, unsigned long parent, int modal)
{
	text_number(req, "pid", (unsigned long)getpid(), 0);
	if (parent)
		text_number(req, "parent", parent, 1);
	text_number(req, "modal", modal != 0, 0);
	text_item(req, "title", title);
}

DialogHost *dialoghost_viewer(const char *program, const struct DialogViewer *viewer)
{
	char encoded[CHOOSER_PATH_HEX], options[128];
	Text req = {0};
	DialogHost *dialog;
	struct stat st;

	if (!dialoghost_usable(program) || strlen(viewer->path) >= CHOOSER_PATH_BYTES || stat(viewer->path, &st) ||
		!S_ISREG(st.st_mode))
		return NULL;
	common_request(&req, viewer->title, 0, 0);
	snprintf(options,
			 sizeof(options),
			 "%d %d %d %d %d %d",
			 viewer->mode,
			 viewer->next,
			 viewer->left,
			 viewer->top,
			 viewer->width,
			 viewer->height);
	text_item(&req, "viewer", options);
	chooser_encode(encoded, viewer->path);
	text_item(&req, "viewer-path", encoded);
	if (viewer->search)
		text_item(&req, "viewer-search", viewer->search);
	text_add(&req, "show\n", 5);
	dialog = start(program, &req);
	free(req.data);
	return dialog;
}

DialogHost *dialoghost_panel(const char *program, const struct DialogPanel *panel)
{
	char options[128];
	Text req = {0};
	DialogHost *dialog;

	if (!dialoghost_usable(program))
		return NULL;
	common_request(&req, panel->title, 0, 0);
	snprintf(options,
			 sizeof(options),
			 "%d %d %d %d %d %d %d %d",
			 panel->kind,
			 panel->columns,
			 panel->left,
			 panel->top,
			 panel->width,
			 panel->height,
			 panel->flags,
			 panel->font_pixels);
	text_item(&req, "panel", options);
	text_add(&req, "show\n", 5);
	dialog = start(program, &req);
	free(req.data);
	return dialog;
}

DialogHost *dialoghost_lister(const char *program, const struct DialogLister *lister)
{
	char options[96];
	Text req = {0};
	DialogHost *dialog;

	if (!dialoghost_usable(program))
		return NULL;
	common_request(&req, lister->title, lister->parent, 0);
	snprintf(options,
			 sizeof(options),
			 "%d 0 %d %d %d %d 0 0",
			 DIALOG_PANEL_LISTER,
			 lister->left,
			 lister->top,
			 lister->width,
			 lister->height);
	text_item(&req, "panel", options);
	text_add(&req, "show\n", 5);
	dialog = start(program, &req);
	free(req.data);
	return dialog;
}

long dialoghost_lines(DialogHost *dialog, const char *text, unsigned long length, int wait_ms)
{
	unsigned long done = 0;

	if (!dialog || dialog->fd < 0)
		return -1;
	while (done < length)
	{
		struct pollfd p = {dialog->fd, POLLOUT, 0};
		ssize_t sent;
		int ready = poll(&p, 1, wait_ms);

		if (ready < 0 && errno == EINTR)
			continue;
		if (ready < 0)
			return -1;
		// The helper takes no more for now
		if (ready == 0)
			break;
		sent = send(dialog->fd, text + done, length - done, MSG_NOSIGNAL | MSG_DONTWAIT);
		if (sent < 0 && (errno == EINTR || errno == EAGAIN || errno == EWOULDBLOCK))
			continue;
		if (sent <= 0)
			return -1;
		done += sent;
	}
	return (long)done;
}

int dialoghost_panel_items(DialogHost *dialog, const struct DialogPanelItem *items, int count, unsigned int revision)
{
	char encoded[CHOOSER_PATH_HEX];
	Text req = {0};
	int ok;

	if (count < 0 || count >= (int)DIALOG_PANEL_ITEM_LIMIT || revision >= DIALOG_PANEL_REVISION_LIMIT)
		return 0;
	text_number(&req, "panel-clear", revision, 0);
	for (int i = 0; i < count; ++i)
	{
		const struct DialogPanelItem *item = &items[i];
		text_item(&req, "panel-icon", item->icon);
		if (item->button_colours)
		{
			char colours[24];
			snprintf(colours, sizeof(colours), "%06x %06x", item->foreground, item->background);
			text_item(&req, "panel-colours", colours);
		}
		if (item->file && strlen(item->file) < CHOOSER_PATH_BYTES)
		{
			chooser_encode(encoded, item->file);
			text_item(&req, "panel-file", encoded);
		}
		text_item(&req, "panel-item", item->label);
	}
	text_add(&req, "panel-ready\n", 12);
	ok = !req.failed && send_all(dialog->fd, req.data, req.len);
	free(req.data);
	return ok;
}

int dialoghost_panel_title(DialogHost *dialog, const char *title)
{
	Text req = {0};
	text_item(&req, "panel-title", title);
	int ok = !req.failed && send_all(dialog->fd, req.data, req.len);
	free(req.data);
	return ok;
}

DialogHost *dialoghost_start(const char *program,
							 const char *title,
							 const char *message,
							 const char *const labels[],
							 int count,
							 int okay,
							 unsigned long parent,
							 int modal)
{
	Text req = {0};
	DialogHost *d;
	int i;

	if (!dialoghost_usable(program) || count < 1)
		return 0;
	common_request(&req, title, parent, modal);
	text_lines(&req, "text", message);
	for (i = 0; i < count; i++)
		text_item(&req, "button", labels[i]);
	if (okay >= 0)
		text_number(&req, "okay", (unsigned long)okay, 0);
	text_add(&req, "show\n", 5);
	d = start(program, &req);
	free(req.data);
	return d;
}

/* hex: the n bytes of src as hexadecimal digits (2 * n + 1 bytes) */
static void hex_bytes(char *hex, const unsigned char *src, size_t n)
{
	static const char digits[] = "0123456789abcdef";

	for (size_t i = 0; i < n; ++i)
	{
		hex[i * 2] = digits[src[i] >> 4];
		hex[i * 2 + 1] = digits[src[i] & 15];
	}
	hex[n * 2] = 0;
}

/* The pixels of an image field: "image <width> <height>", then a line
   "image-row" of hexadecimal bytes for each row */
static void text_image(Text *req, const struct DialogField *field)
{
	char spec[32];
	size_t row = (size_t)field->image_width * 4;
	char *hex;

	if (!field->image || field->image_width < 1 || field->image_width > DIALOG_IMAGE_MAX || field->image_height < 1 ||
		field->image_height > DIALOG_IMAGE_MAX || !(hex = malloc(row * 2 + 1)))
	{
		req->failed = 1;
		return;
	}
	snprintf(spec, sizeof(spec), "%d %d", field->image_width, field->image_height);
	text_item(req, "image", spec);
	for (int y = 0; y < field->image_height; ++y)
	{
		hex_bytes(hex, field->image + y * row, row);
		text_item(req, "image-row", hex);
	}
	free(hex);
}

static void text_path(Text *req, const char *key, const char *path)
{
	char *hex, *copy;
	size_t size;

	if (!path)
		return;
	path = text_shown(path, &copy);
	size = strlen(path);
	if (size >= CHOOSER_PATH_BYTES || !(hex = malloc(size * 2 + 1)))
	{
		req->failed = 1;
		free(copy);
		return;
	}
	chooser_encode(hex, path);
	text_item(req, key, hex);
	free(hex);
	free(copy);
}

int dialoghost_save_clipboard_image(const char *program, const char *directory)
{
	Text req = {0};
	int saved = 0;
	if (!dialoghost_usable(program))
		return 0;
	text_path(&req, "clipboard-image", directory);
	text_add(&req, "show\n", 5);
	DialogHost *dialog = start(program, &req);
	free(req.data);

	int event = dialoghost_poll(dialog, 15000, &saved);
	dialoghost_stop(dialog);
	return event == DIALOGHOST_CODE && saved == 1;
}

DialogHost *dialoghost_keyfinder(const char *program, const char *title, const char *key, const char *found)
{
	Text req = {0};
	DialogHost *d;
	if (!dialoghost_usable(program))
		return NULL;
	common_request(&req, title, 0, 0);
	text_item(&req, "keyfinder", key);
	text_item(&req, "text", found);
	text_add(&req, "show\n", 5);
	d = start(program, &req);
	free(req.data);
	return d;
}

/* One line "<key> <hex of text>" to a helper that is up */
static int send_text(DialogHost *dialog, const char *key, const char *text)
{
	Text request = {0};
	text_path(&request, key, text);
	int sent = !request.failed && send_all(dialog->fd, request.data, request.len);
	free(request.data);
	return sent;
}

int dialoghost_keyfinder_text(DialogHost *dialog, enum KeyFinderText part, const char *text)
{
	static const char *const names[] = {"key", "found", "instruction"};
	return send_text(dialog, names[part], text);
}

DialogHost *dialoghost_console(const char *program, const char *title, const char *text)
{
	Text req = {0};
	DialogHost *d;
	if (!dialoghost_usable(program))
		return NULL;
	common_request(&req, title, 0, 0);
	text_path(&req, "console", text);
	text_add(&req, "show\n", 5);
	d = start(program, &req);
	free(req.data);
	return d;
}

int dialoghost_console_text(DialogHost *dialog, const char *text)
{
	return send_text(dialog, "console-text", text);
}

DialogHost *dialoghost_choose(const char *program, const struct DialogChooser *choice)
{
	Text req = {0};
	DialogHost *d;

	if (!dialoghost_usable(program))
		return 0;
	common_request(&req, choice->title, choice->parent, choice->parent != 0);
	text_number(&req, "chooser", choice->mode, 0);
	text_number(&req, "multiple", choice->multiple, 0);
	text_number(&req, "reject-icons", choice->reject_icons, 0);
	text_number(&req, "path-capacity", choice->path_capacity, 0);
	text_number(&req, "editable", choice->editable, 0);
	text_number(&req, "filter", choice->filter, 0);
	text_item(&req, "accept", choice->okay);
	text_item(&req, "cancel", choice->cancel);
	text_path(&req, "pattern", choice->pattern);
	text_path(&req, "folder", choice->folder);
	text_path(&req, "initial", choice->initial);
	text_add(&req, "show\n", 5);
	d = start(program, &req);
	free(req.data);
	return d;
}

static void text_conditions(Text *req, const struct DialogField *field)
{
	char spec[32];

	if (field->require_toggle)
	{
		snprintf(spec, sizeof(spec), "%d", field->require_toggle);
		text_item(req, "require-toggle", spec);
	}
	if (field->unless_field)
	{
		snprintf(spec, sizeof(spec), "%d %d", field->unless_field, field->unless_choice);
		text_item(req, "unless", spec);
	}
	if (field->pen_field)
	{
		snprintf(spec, sizeof(spec), "%d", field->pen_field);
		text_item(req, "pen-field", spec);
	}
}

DialogHost *dialoghost_form(const char *program, const struct DialogForm *form)
{
	Text req = {0};
	DialogHost *d;
	const char *page = NULL;

	if (!dialoghost_usable(program) || form->field_count < 1 || form->field_count > DIALOG_FORM_FIELDS_MAX ||
		form->button_count < 1 || form->pen_count < 0 || form->pen_count > DIALOG_FORM_PENS_MAX)
		return NULL;
	common_request(&req, form->title, form->parent, form->modal);
	if (form->message)
		text_lines(&req, "text", form->message);
	if (form->cancel_button >= 0)
		text_number(&req, "cancel-response", form->cancel_button, 0);
	if (form->default_button >= 0)
		text_number(&req, "okay", form->default_button, 0);
	if (form->changes_only)
		text_number(&req, "changes-only", 1, 0);
	if (form->preferences_window)
		text_number(&req, "preferences-window", 1, 0);
	if (form->focus_field > 0)
		text_number(&req, "focus-field", form->focus_field, 0);
	if (form->inactive_buttons)
	{
		char condition[64];
		snprintf(condition,
				 sizeof(condition),
				 "%d %d %u",
				 form->action_choice,
				 form->inactive_value,
				 form->inactive_buttons);
		text_item(&req, "inactive-actions", condition);
	}
	if (form->groups)
		for (const struct DialogPageGroup *group = form->groups; group->name; ++group)
		{
			text_item(&req, "group", group->name);
			for (const char *const *page = group->pages; *page; ++page)
				text_item(&req, "tab", *page);
		}
	text_path(&req, "font-dir", form->font_directory);
	for (int i = 0; i < form->button_count; ++i)
		text_item(&req, "button", form->buttons[i]);
	for (int i = 0; i < form->pen_count; ++i)
	{
		char spec[32];

		snprintf(spec, sizeof(spec), "%06x %d", form->pens[i].rgb & 0xffffff, form->pens[i].field);
		text_item(&req, "pen", spec);
	}
	for (int i = 0; i < form->field_count; ++i)
	{
		const struct DialogField *field = form->fields + i;
		char spec[128];

		if (!page || strcmp(page, field->page))
		{
			page = field->page;
			text_item(&req, "page", page);
		}
		text_item(&req, "label", field->label);
		text_conditions(&req, field);
		if (dialog_field_is_text(field->kind) || field->kind == DIALOG_FIELD_BUTTON)
			text_path(&req, "value", field->text);
		if (field->device)
			text_path(&req, "device", field->device);
		if (field->kind == DIALOG_FIELD_IMAGE)
			text_image(&req, field);
		if (field->action_fields[0] || field->action_fields[1])
		{
			snprintf(spec, sizeof(spec), "%d %d", field->action_fields[0], field->action_fields[1]);
			text_item(&req, "action-fields", spec);
		}
		if (dialog_field_has_rows(field->kind) || (field->text_options & (DIALOG_TEXT_HISTORY | DIALOG_TEXT_CODES)))
		{
			for (int choice = 0; choice < field->choice_count; ++choice)
				text_path(&req, "path-choice", field->choices[choice]);
			if (field->kind == DIALOG_FIELD_PLACE_LIST)
			{
				for (int row = 0; row < field->default_count; ++row)
					text_path(&req, "place-default", field->defaults[row]);
				for (int name = 0; name < field->reserved_count; ++name)
					text_path(&req, "place-reserved", field->reserved[name]);
			}
		}
		else if (field->choices)
			for (int choice = field->minimum; choice <= field->maximum; ++choice)
				text_item(&req, "choice", field->choices[choice - field->minimum]);
		snprintf(spec,
				 sizeof(spec),
				 "%d %d %d %d %u",
				 field->kind,
				 field->minimum,
				 field->maximum,
				 field->number,
				 field->text_options);
		text_item(&req, "field", spec);
	}
	text_add(&req, "show\n", 5);
	d = start(program, &req);
	free(req.data);
	for (int i = 0; d && i < form->field_count; ++i)
	{
		const struct DialogField *field = form->fields + i;

		d->answers[i] = field->kind == DIALOG_FIELD_PLACE_LIST ? ANSWER_PLACE
						: field->kind == DIALOG_FIELD_FILE || field->kind == DIALOG_FIELD_DIRECTORY ||
								field->kind == DIALOG_FIELD_PATH_LIST
							? ANSWER_PATH
							: ANSWER_TEXT;
		if ((dialog_field_is_text(field->kind) || field->kind == DIALOG_FIELD_BUTTON) && field->text &&
			strstr(field->text, HOSTNAME_COLON_UTF8))
			d->given[i] = strdup(field->text);
	}
	return d;
}

DialogHost *dialoghost_progress(const char *program,
								const char *title,
								unsigned long parent,
								int cancel,
								int pause,
								int center_screen)
{
	Text req = {0};
	DialogHost *d;

	if (!dialoghost_usable(program))
		return NULL;
	common_request(&req, title, parent, 0);
	// 1 no button, 2 Abort, 3 Pause and Abort
	text_number(&req, "progress", cancel ? (pause ? 3 : 2) : 1, 0);
	if (center_screen)
		text_number(&req, "progress-center", 1, 0);
	text_add(&req, "show\n", 5);
	d = start(program, &req);
	free(req.data);
	return d;
}

DialogHost *dialoghost_clock(const char *program, int left, int top)
{
	Text request = {0};
	char position[48];
	if (!dialoghost_usable(program))
		return NULL;
	common_request(&request, "Clock", 0, 0);
	snprintf(position, sizeof(position), "%d %d", left, top);
	text_item(&request, "clock", position);
	text_add(&request, "show\n", 5);
	DialogHost *dialog = start(program, &request);
	free(request.data);
	return dialog;
}

DialogHost *dialoghost_tray(const char *program, const struct DialogTray *tray)
{
	Text request = {0};
	if (!dialoghost_usable(program) || tray->count < 1 || tray->count > 16)
		return NULL;
	common_request(&request, tray->title, 0, 0);
	text_item(&request, "tray", "1");
	for (int i = 0; i < tray->count; ++i)
		text_item(&request, "button", tray->labels[i]);
	if (tray->version && tray->state)
	{
		text_item(&request, "update-version", tray->version);
		text_path(&request, "update-state", tray->state);
		text_number(&request, "update-check", tray->check != 0, 0);
	}
	text_add(&request, "show\n", 5);
	DialogHost *dialog = start(program, &request);
	free(request.data);
	return dialog;
}

int dialoghost_tray_check(DialogHost *dialog, int on)
{
	const char *line = on ? "update-check 1\n" : "update-check 0\n";
	return send_all(dialog->fd, line, strlen(line));
}

DialogHost *dialoghost_remote(const char *program)
{
	Text request = {0};
	if (!dialoghost_usable(program))
		return NULL;
	common_request(&request, "Linux Opus", 0, 0);
	text_item(&request, "remote", "1");
	text_add(&request, "show\n", 5);
	DialogHost *dialog = start(program, &request);
	free(request.data);
	return dialog;
}

void dialoghost_clock_update(DialogHost *dialog, const char *text)
{
	char message[540];
	size_t length = strlen(text);
	const char prefix[] = "clock-text ";
	if (sizeof(prefix) + 2 * length >= sizeof(message))
		return;
	memcpy(message, prefix, sizeof(prefix) - 1);
	chooser_encode(message + sizeof(prefix) - 1, text);
	message[sizeof(prefix) - 1 + 2 * length] = '\n';
	send(dialog->fd, message, sizeof(prefix) + 2 * length, MSG_NOSIGNAL | MSG_DONTWAIT);
}

int dialoghost_list_append(DialogHost *dialog, const char *row, int first)
{
	Text request = {0};
	text_item(&request, first ? "list-first" : "list-append", row);
	int sent = !request.failed && send_all(dialog->fd, request.data, request.len);
	free(request.data);
	return sent;
}

int dialoghost_list_select(DialogHost *dialog, int row)
{
	char line[32];
	int length = snprintf(line, sizeof(line), "list-select %d\n", row);
	return row >= 0 && send_all(dialog->fd, line, (size_t)length);
}

int dialoghost_form_accept(DialogHost *dialog)
{
	return send_all(dialog->fd, "accept-form\n", sizeof("accept-form\n") - 1);
}

DialogHost *dialoghost_about(const char *program, const struct DialogAbout *about)
{
	Text req = {0};
	DialogHost *d;
	char dimensions[64];
	char hex[CHOOSER_PATH_HEX];
	size_t frame_size = ((about->width + 15) / 16) * 4 * about->height;

	if (!dialoghost_usable(program) || frame_size * 2 >= sizeof(hex))
		return NULL;
	common_request(&req, about->title, 0, 0);
	text_number(&req, "about", 1, 0);
	text_lines(&req, "text", about->info);
	text_lines(&req, "credits", about->credits);
	snprintf(dimensions, sizeof(dimensions), "%u %u %u", about->width, about->height, about->frames);
	text_item(&req, "logo", dimensions);
	for (unsigned int frame = 0; frame < about->frames; ++frame)
	{
		hex_bytes(hex, about->logo + frame * frame_size, frame_size);
		text_item(&req, "logo-frame", hex);
	}
	text_add(&req, "show\n", 5);
	d = start(program, &req);
	free(req.data);
	return d;
}

int dialoghost_progress_update(DialogHost *dialog, const struct DialogProgress *progress)
{
	const char *parts[] = {progress->title, progress->filename, progress->info, progress->info2, progress->info3};
	char message[1024];
	size_t used =
		snprintf(message, sizeof(message), "progress-state %d %d", progress->file_percent, progress->total_percent);

	for (size_t i = 0; i < sizeof(parts) / sizeof(parts[0]); i++)
	{
		char *copy;
		const char *part = text_shown(parts[i] ? parts[i] : "", &copy);
		size_t size = strlen(part);
		int fits = used + 2 * size + 3 <= sizeof(message);

		if (fits)
		{
			message[used++] = ' ';
			chooser_encode(message + used, part);
			used += 2 * size;
		}
		free(copy);
		if (!fits)
			return 0;
	}
	used +=
		snprintf(message + used, sizeof(message) - used, " %llu %llu\n", progress->bytes_done, progress->bytes_total);
	if (used >= sizeof(message))
		return 0;
	// A frozen progress window must not block the operation it describes.
	return send(dialog->fd, message, used, MSG_NOSIGNAL | MSG_DONTWAIT) == (ssize_t)used;
}

/************************************ Answer ************************************/

/* The answer of form field i in path (capacity bytes) as AmigaDOS has it:
   the text DOpus gave when the helper gives it back unchanged, else each ':'
   after the ones its ANSWER_* keeps as U+F03A, when that fits */
static void answer_names(const DialogHost *d, int i, char *path, unsigned long capacity)
{
	char *rest = path, *mapped;
	int keep = d->answers[i], same;
	size_t size;

	if (d->given[i] && strlen(d->given[i]) < capacity && (mapped = strdup(d->given[i])))
	{
		HostNameFromAmiga(mapped);
		same = !strcmp(mapped, path);
		free(mapped);
		if (same)
		{
			strcpy(path, d->given[i]);
			return;
		}
	}
	if (!keep)
		return;
	while (keep-- > 0 && rest)
		if ((rest = strchr(rest, ':')))
			rest++;
	if (!rest || !strchr(rest, ':'))
		return;
	size = HostNameAmigaLength(rest) + 1;
	if ((unsigned long)(rest - path) + size > capacity || !(mapped = malloc(size)))
		return;
	HostNameToAmiga(mapped, size, rest);
	strcpy(rest, mapped);
	free(mapped);
}

/* A whole line in the buffer: its event; the line leaves the buffer */
static int take_line(DialogHost *d, int *value, char *path, unsigned long capacity)
{
	char *end = memchr(d->buf, '\n', d->used);
	size_t len;
	int event = DIALOGHOST_NONE;

	if (!end)
		return DIALOGHOST_NONE;
	*end = 0;
	len = end - d->buf + 1;
	if (!strcmp(d->buf, "shown") || !strncmp(d->buf, "shown ", 6))
	{
		*value = d->buf[5] ? (int)strtoul(d->buf + 6, NULL, 10) : 0;
		event = DIALOGHOST_SHOWN;
	}
	else if (!strncmp(d->buf, "rawkey ", 7))
	{
		*value = atoi(d->buf + 7);
		event = DIALOGHOST_RAWKEY;
	}
	else if (!strncmp(d->buf, "position ", 9))
	{
		*value = strtol(d->buf + 9, NULL, 10);
		event = DIALOGHOST_POSITION;
	}
	else if (path && !strncmp(d->buf, "geometry ", 9) && strlen(d->buf + 9) < capacity)
	{
		strcpy(path, d->buf + 9);
		event = DIALOGHOST_GEOMETRY;
	}
	else if (path && !strncmp(d->buf, "lookup ", 7))
		event = chooser_decode(path, d->buf + 7, capacity) ? DIALOGHOST_LOOKUP : DIALOGHOST_GONE;
	else if (path && !strncmp(d->buf, "line ", 5))
		event = chooser_decode(path, d->buf + 5, capacity) ? DIALOGHOST_LINE : DIALOGHOST_GONE;
	else if (path && !strncmp(d->buf, "remote ", 7))
	{
		// "remote <word> <hex>" (linux_remote_host.h: open, show, command);
		// a line it cannot take stays unanswered
		static const char *const words[] = {"open ", "show ", "command "};

		for (int i = 0; i < 3; i++)
			if (!strncmp(d->buf + 7, words[i], strlen(words[i])) &&
				chooser_decode(path, d->buf + 7 + strlen(words[i]), capacity))
			{
				*value = i + 1;
				event = DIALOGHOST_REMOTE;
			}
	}
	else if (!strncmp(d->buf, "button ", 7))
	{
		*value = atoi(d->buf + 7);
		event = DIALOGHOST_BUTTON;
	}
	else if (!strcmp(d->buf, "pause 0") || !strcmp(d->buf, "pause 1"))
	{
		*value = d->buf[6] == '1';
		event = DIALOGHOST_PAUSE;
	}
	else if (!strncmp(d->buf, "code ", 5))
	{
		*value = atoi(d->buf + 5);
		event = DIALOGHOST_CODE;
	}
	else if (path && !strncmp(d->buf, "path ", 5))
		event = chooser_decode(path, d->buf + 5, capacity) ? DIALOGHOST_PATH : DIALOGHOST_GONE;
	else if (path && !strncmp(d->buf, "match ", 6))
		event = chooser_decode(path, d->buf + 6, capacity) ? DIALOGHOST_MATCH : DIALOGHOST_GONE;
	else if (path && !strncmp(d->buf, "pattern ", 8))
		event = chooser_decode(path, d->buf + 8, capacity) ? DIALOGHOST_PATTERN : DIALOGHOST_GONE;
	else if (path && (!strncmp(d->buf, "field ", 6) || !strncmp(d->buf, "items ", 6) || !strncmp(d->buf, "item ", 5) ||
					  !strncmp(d->buf, "action ", 7)))
	{
		char *data;
		char *start = strchr(d->buf, ' ') + 1;

		*value = strtol(start, &data, 10);
		if (data == start || *data != ' ' || !chooser_decode(path, data + 1, capacity))
			event = DIALOGHOST_GONE;
		else if (d->buf[0] == 'a')
			event = DIALOGHOST_ACTION;
		else
		{
			if (*value >= 0 && *value < DIALOG_FORM_FIELDS_MAX && strncmp(d->buf, "items ", 6))
				answer_names(d, *value, path, capacity);
			event = d->buf[0] == 'f' ? DIALOGHOST_FIELD : d->buf[4] == 's' ? DIALOGHOST_ITEMS : DIALOGHOST_ITEM;
		}
	}
	memmove(d->buf, d->buf + len, d->used - len);
	d->used -= len;
	return event;
}

int dialoghost_read(DialogHost *d, int timeout_ms, int *value, char *path, unsigned long capacity)
{
	int event;

	if (!d || d->fd < 0)
		return DIALOGHOST_GONE;
	for (;;)
	{
		struct pollfd p = {d->fd, POLLIN, 0};
		ssize_t r;
		int ready;

		// Lines that came before
		while (memchr(d->buf, '\n', d->used))
			if ((event = take_line(d, value, path, capacity)) != DIALOGHOST_NONE)
				return event;

		if ((ready = poll(&p, 1, timeout_ms)) < 0)
		{
			if (errno == EINTR)
				continue;
			return DIALOGHOST_GONE;
		}
		if (ready == 0)
			return DIALOGHOST_NONE;

		// A line longer than the buffer is no answer of the helper
		if (d->used == sizeof(d->buf))
			d->used = 0;
		r = recv(d->fd, d->buf + d->used, sizeof(d->buf) - d->used, 0);
		if (r < 0 && errno == EINTR)
			continue;
		if (r <= 0)
			return DIALOGHOST_GONE;
		d->used += r;
		timeout_ms = 0;
	}
}

int dialoghost_poll(DialogHost *d, int timeout_ms, int *value)
{
	return dialoghost_read(d, timeout_ms, value, 0, 0);
}

int dialoghost_fd(const DialogHost *d)
{
	return d ? d->fd : -1;
}

void dialoghost_filter_reply(DialogHost *d, int success)
{
	send_all(d->fd, success ? "Y" : "N", 1);
}

void dialoghost_activate(DialogHost *d)
{
	if (d && d->fd >= 0)
		send(d->fd, "activate\n", 9, MSG_NOSIGNAL | MSG_DONTWAIT);
}

void dialoghost_hide(DialogHost *d)
{
	if (d && d->fd >= 0)
		send(d->fd, "hide\n", 5, MSG_NOSIGNAL | MSG_DONTWAIT);
}

void dialoghost_disconnect(DialogHost *d)
{
	if (d && d->fd >= 0)
		shutdown(d->fd, SHUT_RDWR);
}

void dialoghost_stop(DialogHost *d)
{
	if (!d)
		return;
	if (d->fd >= 0)
	{
		send(d->fd, "quit\n", 5, MSG_NOSIGNAL | MSG_DONTWAIT);
		close(d->fd);
	}
	if (d->pid > 0)
	{
		kill(d->pid, SIGTERM);
		hostenv_reap(d->pid);
	}
	for (int i = 0; i < DIALOG_FORM_FIELDS_MAX; ++i)
		free(d->given[i]);
	free(d);
}
