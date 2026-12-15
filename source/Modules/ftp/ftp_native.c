/* Directory Opus 5, AxRT (Linux) port. */
#include "ftp.h"
#include "ftp_addressbook.h"
#include "ftp_addrformat.h"
#include "ftp_addrsupp.h"
#include "ftp_native.h"
#include <dopus/linux_frames.h>

static BOOL open_form(struct window_params *wp, struct DialogForm *form)
{
	struct FtpNative *native = wp->wp_native;
	for (int i = 0; i < form->field_count; ++i)
	{
		native->values[i] = native->answers[i];
		native->capacities[i] = sizeof(native->answers[i]);
	}
	native->dialog = linux_dialog_form_start(form, &native->reader);
	return native->dialog != NULL;
}

int ftp_native_poll(struct window_params *wp)
{
	struct FtpNative *native = wp->wp_native;
	return linux_dialog_form_read(native->dialog, &native->reader, native->values, native->capacities, 0);
}

BOOL ftp_native_site(struct window_params *wp, int protocol, const char *message)
{
	const struct site_entry *site = wp->wp_se_copy;
	const BOOL connect = wp->wp_type == WT_CON;
	const char *const protocols[] = {"FTP", "FTPS (explicit TLS)", "SFTP"};
	const char *const buttons[] = {
		"_Cancel", connect ? "_Connect" : "_OK", connect ? "_Address Book..." : "_Custom Options...", "_Last Site"};
	struct DialogField fields[SITE_FIELDS] = {
		[SITE_NAME] = {.kind = DIALOG_FIELD_TEXT, .label = "Site name", .maximum = HOSTNAMELEN, .text = site->se_name},
		[SITE_HOST] = {.kind = DIALOG_FIELD_TEXT, .label = "Host", .maximum = HOSTNAMELEN, .text = site->se_host},
		[SITE_PROTOCOL] =
			{.kind = DIALOG_FIELD_COMBO, .label = "Protocol", .maximum = 2, .number = protocol, .choices = protocols},
		[SITE_PORT] = {.kind = DIALOG_FIELD_NUMBER,
					   .label = "Port (0 = automatic)",
					   .maximum = 65535,
					   .number = site->se_port},
		[SITE_ANON] = {.kind = DIALOG_FIELD_CHECK, .label = "Anonymous login (FTP/FTPS)", .number = site->se_anon},
		[SITE_USER] = {.kind = DIALOG_FIELD_TEXT, .label = "User name", .maximum = USERNAMELEN, .text = site->se_user},
		[SITE_PASS] = {.kind = DIALOG_FIELD_TEXT,
					   .label = "Password",
					   .maximum = PASSWORDLEN,
					   .text = site->se_pass,
					   .text_options = DIALOG_TEXT_PASSWORD},
		[SITE_PATH] = {.kind = DIALOG_FIELD_TEXT,
					   .label = "Remote directory",
					   .maximum = PATHLEN,
					   .text = site->se_path},
		[SITE_CUSTOM] = {.kind = DIALOG_FIELD_CHECK, .label = "Use custom options", .number = site->se_has_custom_env},
	};
	struct DialogForm form = {
		.title = GetString(locale,
						   connect					? MSG_FTP_CONNECT_TITLE
						   : wp->wp_type == WT_EDIT ? MSG_FTP_EDIT_TITLE
						   : wp->wp_type == WT_NEW	? MSG_FTP_NEW_TITLE
													: MSG_FTP_ADD_TITLE),
		.message = message,
		.fields = fields,
		.field_count = connect ? SITE_CUSTOM : SITE_FIELDS,
		.focus_field = SITE_HOST,
		.buttons = buttons,
		.button_count = connect ? 4 : 3,
		.default_button = SITE_ACCEPT,
		.cancel_button = SITE_CANCEL,
	};
	wp->wp_native->connection = protocol;
	wp->wp_native->shown_site = *site;
	return open_form(wp, &form);
}

static const char *const book_commands[] = {
	[BOOK_OPEN] = "Open address book...",
	[BOOK_SAVE_AS] = "Save address book as...",
	[BOOK_IMPORT] = "Import text...",
	[BOOK_IMPORT_AMFTP] = "Import AMFTP sites...",
	[BOOK_EXPORT] = "Export text...",
	[BOOK_SORT] = "Sort by name",
	[BOOK_UP] = "Move up",
	[BOOK_DOWN] = "Move down",
	[BOOK_COPY] = "Duplicate site",
	[BOOK_SAVE_NOW] = "Save address book",
	[BOOK_CONNECT_SOURCE] = "Connect in source lister",
};

BOOL ftp_native_book(struct window_params *wp, int selected, BOOL chooser, BOOL can_connect)
{
	const struct display_globals *dg = wp->wp_dg;
	Att_List *sites = dg->dg_og->og_SiteList;
	int count = Att_NodeCount(sites);
	const char *const buttons[] = {
		"_Cancel", "_Save & Close", "_Connect", "_New", "_Edit", "_Delete", "_Options...", "_Run Action"};
	const char *const choose[] = {"_Cancel", "_Select"};
	struct DialogField fields[] = {
		{.kind = DIALOG_FIELD_LIST, .label = "Site\tHost\tDirectory", .maximum = count - 1, .number = selected},
		{.kind = DIALOG_FIELD_COMBO,
		 .label = "Address book action",
		 .choices = book_commands,
		 .maximum = sizeof(book_commands) / sizeof(*book_commands) - 1,
		 .number = BOOK_SAVE_NOW},
	};
	int primary = dg->dg_og->og_oc.oc_addr_dc == 1 || !can_connect ? BOOK_EDIT : BOOK_CONNECT;
	struct DialogForm form = {
		.title = chooser ? "Choose an FTP Site" : (const char *)GetString(locale, MSG_FTP_TITLE),
		.fields = fields,
		.field_count = chooser ? 1 : 2,
		.buttons = chooser ? choose : buttons,
		.button_count = chooser ? 2 : sizeof(buttons) / sizeof(*buttons),
		.default_button = chooser ? 1 : primary,
		.cancel_button = BOOK_CANCEL,
		.inactive_buttons = !chooser && !can_connect ? 1U << BOOK_CONNECT : 0,
	};
	struct FtpNative *native = wp->wp_native;
	char **rows = count ? calloc(count, sizeof(*rows)) : NULL;
	struct site_entry *snapshot = chooser && count ? calloc(count, sizeof(*snapshot)) : NULL;
	BOOL ok = FALSE;
	int loaded = 0;

	if (!count || (rows && (!chooser || snapshot)))
	{
		for (Att_Node *node = (Att_Node *)sites->list.lh_Head; node->node.ln_Succ;
			 node = (Att_Node *)node->node.ln_Succ)
		{
			struct site_entry *site = (struct site_entry *)node->data;
			char row[2 * HOSTNAMELEN + PATHLEN + 4];
			snprintf(row, sizeof(row), "%s\t%s\t%s", site->se_name, site->se_host, site->se_path);
			if (!(rows[loaded] = strdup(row)))
				break;
			if (snapshot)
				copy_site_entry(dg->dg_og, &snapshot[loaded], site);
			++loaded;
		}
		if (loaded == count)
		{
			fields[0].choices = (const char *const *)rows;
			ok = open_form(wp, &form);
		}
	}
	while (loaded)
		free(rows[--loaded]);
	free(rows);

	if (ok && chooser)
	{
		free(native->sites);
		native->sites = snapshot;
		native->site_count = count;
	}
	else
		free(snapshot);
	return ok;
}

static const char *const copy_modes[] = {"Default", "Update", "Newer"};
static const char *const replace_modes[] = {"Always", "Never", "Ask"};
static const char *const double_click[] = {"Connect", "Edit"};

/* Each row describes both the field and the configuration member it edits. */
#define ENV_FIELDS(F)                                                                                      \
	F(CHECK, RETRY, "Connection", "Retry failed connections", e_retry, 1, NULL, 0)                         \
	F(NUMBER, RETRIES, "Connection", "Retry count", e_retry_count, 99, NULL, OPT_RETRY + 1)                \
	F(NUMBER, DELAY, "Connection", "Retry delay (seconds)", e_retry_delay, 600, NULL, OPT_RETRY + 1)       \
	F(CHECK, LOST, "Connection", "Retry lost connections", e_retry_lost, 1, NULL, 0)                       \
	F(CHECK, NOOPS, "Connection", "Send NOOPs", e_noops, 1, NULL, 0)                                       \
	F(CHECK, TLS, "Connection", "Use explicit FTPS", e_tls_mode, 1, NULL, 0)                               \
	F(CHECK, VERIFY, "Connection", "Verify FTPS certificates", e_tls_verify_peer, 1, NULL, OPT_TLS + 1)    \
	F(CHECK, PASSIVE, "Connection", "Passive mode", e_passive, 1, NULL, 0)                                 \
	F(NUMBER, TIMEOUT, "Connection", "Network timeout (seconds)", e_timeout, 999, NULL, 0)                 \
	F(NUMBER, LIST_UPDATE, "Lister", "Listing update interval", e_list_update, 99, NULL, 0)                \
	F(CHECK, LAST_DIR, "Lister", "Remember last directory", e_keep_last_dir, 1, NULL, 0)                   \
	F(CHECK, SPECIAL_DIR, "Lister", "Connect to special directory", e_special_dir, 1, NULL, 0)             \
	F(CHECK, SAFE_LINKS, "Lister", "Use logical parent for links", e_safe_links, 1, NULL, 0)               \
	F(CHECK, UNKNOWN_LINKS, "Lister", "Treat unknown links as files", e_unk_links_file, 1, NULL, 0)        \
	F(CHECK, STARTUP, "Display", "Show startup messages", e_show_startup, 1, NULL, 0)                      \
	F(CHECK, DIR_MSG, "Display", "Show directory messages", e_show_dir, 1, NULL, 0)                        \
	F(CHECK, PROGRESS, "Display", "Show directory scan progress", e_progress_window, 1, NULL, 0)           \
	F(INVERT, DETAILS, "Display", "Show transfer details", e_transfer_details, 1, NULL, 0)                 \
	F(COMBO, COPY_TYPE, "Copy", "Copy mode", e_copy_type, 2, copy_modes, 0)                                \
	F(COMBO, REPLACE, "Copy", "Replace existing files", e_copy_replace, 2, replace_modes, 0)               \
	F(CHECK, ARCHIVE, "Copy", "Set archive bit", e_copy_set_archive, 1, NULL, 0)                           \
	F(CHECK, URL_COMMENT, "Copy", "Set file comment to source URL", e_url_comment, 1, NULL, 0)             \
	F(CHECK, RESCAN, "Copy", "Rescan after copy", e_rescan, 1, NULL, 0)                                    \
	F(CHECK, RECURSIVE, "Copy", "Special recursive copy", e_recursive_special, 1, NULL, 0)                 \
	F(CHECK, COPY_OPUS, "Copy attributes", "Use Opus defaults", e_copy_opus_default, 1, NULL, 0)           \
	F(CHECK, DATE, "Copy attributes", "Copy datestamp", e_copy_datestamp, 1, NULL, -(OPT_COPY_OPUS + 1))   \
	F(CHECK, PROT, "Copy attributes", "Copy protection", e_copy_protection, 1, NULL, -(OPT_COPY_OPUS + 1)) \
	F(CHECK, COMMENT, "Copy attributes", "Copy comment", e_copy_comment, 1, NULL, -(OPT_COPY_OPUS + 1))    \
	F(CHECK, SCRIPT_OK, "Scripts", "Successful connection", e_script_connect_ok, 1, NULL, 0)               \
	F(CHECK, SCRIPT_FAIL, "Scripts", "Failed connection", e_script_connect_fail, 1, NULL, 0)               \
	F(CHECK, SCRIPT_COPY_OK, "Scripts", "Successful copy", e_script_copy_ok, 1, NULL, 0)                   \
	F(CHECK, SCRIPT_COPY_FAIL, "Scripts", "Failed copy", e_script_copy_fail, 1, NULL, 0)                   \
	F(CHECK, SCRIPT_ERROR, "Scripts", "Error", e_script_error, 1, NULL, 0)                                 \
	F(CHECK, SCRIPT_CLOSE, "Scripts", "Close connection", e_script_close, 1, NULL, 0)                      \
	F(NUMBER, SCRIPT_TIME, "Scripts", "Script activation time (seconds)", e_script_time, 999, NULL, 0)     \
	F(CHECK, INDEX, "Index", "Show index files", e_index_enable, 1, NULL, 0)                               \
	F(CHECK, INDEX_AUTO, "Index", "Automatically download indexes", e_index_auto, 1, NULL, OPT_INDEX + 1)  \
	F(NUMBER, INDEX_SIZE, "Index", "Download limit (KB)", e_indexsize, 9999, NULL, OPT_INDEX + 1)

#define CONFIG_FIELDS(F)                                                                      \
	F(CHECK, LOG, "Global", "Enable logging", oc_enable_log, 1, NULL, 0)                      \
	F(CHECK, LOG_DEBUG, "Global", "Log FTP commands", oc_log_debug, 1, NULL, 0)               \
	F(CHECK, KEEP_ALIVE, "Global", "Disable keep-alive pings", oc_no_keep_alive, 1, NULL, 0)  \
	F(CHECK, CLOSE_BOOK, "Global", "Close address book on connect", oc_addr_auto, 1, NULL, 0) \
	F(COMBO, DOUBLE_CLICK, "Global", "Double-click action", oc_addr_dc, 1, double_click, 0)

#define ENUM_FIELD(kind, id, page, label, member, max, choices, toggle) OPT_##id,
enum {
	ENV_FIELDS(ENUM_FIELD) OPT_TOOLBAR,
	OPT_CUSTOM_FORMAT,
	OPT_CUSTOM_FIELDS,
	OPT_LOG_FILE = OPT_CUSTOM_FIELDS,
	OPT_ANON,
	CONFIG_FIELDS(ENUM_FIELD) OPT_ALL_FIELDS
};
#undef ENUM_FIELD

_Static_assert(OPT_ALL_FIELDS <= FTP_NATIVE_FIELDS, "FTP options exceed the form answer buffer");

static struct ftp_environment *option_environment(struct window_params *wp)
{
	return wp->wp_type == WT_DEFOPT ? &wp->wp_dg->dg_oc.oc_env : &wp->wp_se_copy->se_env_private;
}

BOOL ftp_native_options(struct window_params *wp)
{
	const struct ftp_environment *env = option_environment(wp);
	const struct ftp_config *config = &wp->wp_dg->dg_oc;
	BOOL defaults = wp->wp_type == WT_DEFOPT;
	const char *const buttons[] = {
		"_Cancel", "_Save", "Lister _Format...", "_Defaults", "_Restore", "_Open...", "Save _As..."};
	struct DialogField fields[OPT_ALL_FIELDS] = {
#define KIND_INVERT DIALOG_FIELD_CHECK
#define KIND_CHECK DIALOG_FIELD_CHECK
#define KIND_NUMBER DIALOG_FIELD_NUMBER
#define KIND_COMBO DIALOG_FIELD_COMBO
#define VALUE_CHECK(value) (value)
#define VALUE_INVERT(value) (!(value))
#define VALUE_NUMBER(value) (value)
#define VALUE_COMBO(value) (value)
#define FIELD(ptr, type, id, tab, title, member, max, items, toggle) \
	[OPT_##id] = {.kind = KIND_##type,                               \
				  .page = tab,                                       \
				  .label = title,                                    \
				  .maximum = max,                                    \
				  .choices = items,                                  \
				  .number = VALUE_##type(ptr->member),               \
				  .require_toggle = toggle},
#define ENV_FIELD(...) FIELD(env, __VA_ARGS__)
#define CONFIG_FIELD(...) FIELD(config, __VA_ARGS__)
		ENV_FIELDS(ENV_FIELD) CONFIG_FIELDS(CONFIG_FIELD)[OPT_TOOLBAR] = {.kind = DIALOG_FIELD_FILE,
																		  .label = "Lister toolbar",
																		  .page = "Lister layout",
																		  .maximum = sizeof(env->e_toolbar) - 1,
																		  .text = env->e_toolbar},
		[OPT_CUSTOM_FORMAT] = {.kind = DIALOG_FIELD_CHECK,
							   .label = "Use custom lister format",
							   .page = "Lister layout",
							   .number = env->e_custom_format},
		[OPT_LOG_FILE] = {.kind = DIALOG_FIELD_TEXT,
						  .label = "Log file",
						  .page = "Global",
						  .maximum = LOGNAMELEN,
						  .text = config->oc_logname},
		[OPT_ANON] = {.kind = DIALOG_FIELD_TEXT,
					  .label = "Anonymous password (blank for automatic)",
					  .page = "Global",
					  .maximum = PASSWORDLEN,
					  .text = config->oc_anonpass,
					  .text_options = DIALOG_TEXT_PASSWORD},
	};
#undef ENV_FIELD
#undef CONFIG_FIELD
#undef FIELD
#undef VALUE_COMBO
#undef VALUE_NUMBER
#undef VALUE_INVERT
#undef VALUE_CHECK
#undef KIND_COMBO
#undef KIND_NUMBER
#undef KIND_CHECK
#undef KIND_INVERT

	struct DialogForm form = {
		.title = GetString(locale, defaults ? MSG_FTP_DEFAULT_OPTIONS_TITLE : MSG_FTP_CUSTOM_OPTIONS_TITLE),
		.fields = fields,
		.field_count = defaults ? OPT_ALL_FIELDS : OPT_CUSTOM_FIELDS,
		.buttons = buttons,
		.button_count = sizeof(buttons) / sizeof(*buttons),
		.default_button = OPTIONS_SAVE,
		.cancel_button = OPTIONS_CANCEL,
		.preferences_window = 1,
	};
	return open_form(wp, &form);
}

void ftp_native_store_options(struct window_params *wp)
{
	struct ftp_environment *env = option_environment(wp);
	struct FtpNative *native = wp->wp_native;
#define STORE_CHECK(value) (atoi(value) != 0)
#define STORE_INVERT(value) (!STORE_CHECK(value))
#define STORE_NUMBER(value) atoi(value)
#define STORE_COMBO(value) atoi(value)
#define STORE(ptr, kind, id, page, label, member, max, choices, toggle) \
	ptr->member = STORE_##kind(native->answers[OPT_##id]);
#define STORE_ENV(...) STORE(env, __VA_ARGS__)
#define STORE_CONFIG(...) STORE(config, __VA_ARGS__)
	ENV_FIELDS(STORE_ENV)
	BOOL custom_format = STORE_CHECK(native->answers[OPT_CUSTOM_FORMAT]);
	if (custom_format && !env->e_custom_format)
	{
		struct opusftp_globals *og = wp->wp_dg->dg_og;
		env->e_listformat = wp->wp_type == WT_OPT && og->og_oc.oc_env.e_custom_format ? og->og_oc.oc_env.e_listformat
																					  : *get_opus_format(og);
	}
	env->e_custom_format = custom_format;
	stccpy(env->e_toolbar, native->answers[OPT_TOOLBAR], sizeof(env->e_toolbar));
	if (wp->wp_type == WT_DEFOPT)
	{
		struct ftp_config *config = &wp->wp_dg->dg_oc;
		CONFIG_FIELDS(STORE_CONFIG)
		stccpy(config->oc_logname, native->answers[OPT_LOG_FILE], sizeof(config->oc_logname));
		stccpy(config->oc_anonpass, native->answers[OPT_ANON], sizeof(config->oc_anonpass));
		config->oc_user_password = config->oc_anonpass[0] != 0;
		wp->wp_dg->dg_log_open = config->oc_enable_log;
	}
#undef STORE_CONFIG
#undef STORE_ENV
#undef STORE
#undef STORE_COMBO
#undef STORE_NUMBER
#undef STORE_INVERT
#undef STORE_CHECK
}

DialogHost *ftp_native_file(const char *path, int title, BOOL save)
{
	char program[512], folder[256], host[256];
	const char *name = *path ? (const char *)FilePart(path) : "";
	size_t length = *path ? (size_t)(name - path) : 0;
	stccpy(folder, "DOpus5:System", sizeof(folder));
	if (length && length < sizeof(folder))
	{
		memcpy(folder, path, length);
		folder[length] = 0;
	}
	BPTR lock = Lock(folder, ACCESS_READ);
	BOOL have_folder = lock && NameFromLock(lock, host, sizeof(host)) && !strncasecmp(host, "ROOT:", 5);
	if (lock)
		UnLock(lock);
	if (have_folder)
	{
		memmove(host + 1, host + 5, strlen(host + 5) + 1);
		host[0] = '/';
	}
	if (!linux_dialog_program(program, sizeof(program)))
		return NULL;

	char initial[sizeof(host) + sizeof(folder)];
	if (!save && have_folder && *name)
	{
		snprintf(initial, sizeof(initial), "%s/%s", host, name);
		name = initial;
	}

	struct DialogChooser chooser = {
		.title = GetString(locale, title),
		.mode = save ? DIALOG_CHOOSER_SAVE : DIALOG_CHOOSER_OPEN,
		.folder = have_folder ? host : NULL,
		.initial = name,
		.path_capacity = 256,
		.latin2 = linux_fonts_on(),
	};
	return dialoghost_choose(program, &chooser);
}
