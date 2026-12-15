/* Directory Opus 5, AxRT (Linux) port. */
#ifndef FTP_NATIVE_H
#define FTP_NATIVE_H

#include "../../Library/linux_dialog.h"
#include "../../Library/linux_dialog_host.h"

#define FTP_NATIVE_FIELDS 48
#define FTP_NATIVE_VALUE_BYTES 257

struct window_params;

enum FtpSiteField {
	SITE_NAME,
	SITE_HOST,
	SITE_PROTOCOL,
	SITE_PORT,
	SITE_ANON,
	SITE_USER,
	SITE_PASS,
	SITE_PATH,
	SITE_CUSTOM,
	SITE_FIELDS
};
enum FtpSiteAction { SITE_CANCEL, SITE_ACCEPT, SITE_EXTRA, SITE_LAST };
enum FtpBookAction {
	BOOK_CANCEL,
	BOOK_SAVE,
	BOOK_CONNECT,
	BOOK_NEW,
	BOOK_EDIT,
	BOOK_DELETE,
	BOOK_OPTIONS,
	BOOK_ACTION
};
enum FtpBookCommand {
	BOOK_OPEN,
	BOOK_SAVE_AS,
	BOOK_IMPORT,
	BOOK_IMPORT_AMFTP,
	BOOK_EXPORT,
	BOOK_SORT,
	BOOK_UP,
	BOOK_DOWN,
	BOOK_COPY,
	BOOK_SAVE_NOW,
	BOOK_CONNECT_SOURCE
};
enum FtpOptionAction {
	OPTIONS_CANCEL,
	OPTIONS_SAVE,
	OPTIONS_FORMAT,
	OPTIONS_DEFAULTS,
	OPTIONS_RESTORE,
	OPTIONS_OPEN,
	OPTIONS_SAVE_AS
};

struct FtpNative
{
	DialogHost *dialog;
	struct DialogFormRead reader;
	struct site_entry *sites;
	struct site_entry shown_site;
	int site_count;
	char answers[FTP_NATIVE_FIELDS][FTP_NATIVE_VALUE_BYTES];
	char *values[FTP_NATIVE_FIELDS];
	size_t capacities[FTP_NATIVE_FIELDS];
	int connection, file_action;
};

BOOL ftp_native_site(struct window_params *wp, int protocol, const char *message);
BOOL ftp_native_book(struct window_params *wp, int selected, BOOL chooser, BOOL can_connect);
BOOL ftp_native_options(struct window_params *wp);
void ftp_native_store_options(struct window_params *wp);
DialogHost *ftp_native_file(const char *path, int title, BOOL save);
int ftp_native_poll(struct window_params *wp);

#endif
