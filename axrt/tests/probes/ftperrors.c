/* What an FTP server answers when a transfer fails (Modules/ftp/ftp.c and
   ftp_lister.c): the message shows the reason without the number of the reply,
   or with it when debugging is on, and a text without a number whole. The
   address of a PASV reply. The list of tags of each message has an end. The module's sources are compiled into the
   probe; the functions of the module that this does not reach stay unresolved. */
#include "../../../source/Modules/ftp/ftp.h"
#include "../../../source/Modules/ftp/ftp_lister.h"
#include <stdio.h>
#include <string.h>

// Functions in a table of the lister process, which this does not run
#pragma weak lister_doubleclick
#pragma weak lister_getput
#pragma weak lister_traptemp
#pragma weak lister_xfer

// The library bases of the module
struct Library *DOpusBase;
struct RxsLib *RexxSysBase;

static char *string(int number)
{
	return number == MSG_FTP_SERVER_ERROR ? "Command Failed" : "?";
}
#undef GetString
#define GetString(locale, number) string(number)
static int request(const IPTR *tags, size_t count);
#undef lister_request_tags
#define lister_request_tags(node, ...)                     \
	({                                                     \
		IPTR _tags[] = {DOPUS_VARIADIC_IPTR(__VA_ARGS__)}; \
		request(_tags, sizeof(_tags) / sizeof(*_tags));    \
	})
#include "../../../source/Modules/ftp/ftp_parse.c"
#include "../../../source/Modules/ftp/ftp_util.c"
#include "../../../source/Modules/ftp/ftp.c"
#include "../../../source/Modules/ftp/ftp_lister.c"
#include "../../../source/Modules/ftp/ftp_lister_connect.c"

static struct opusftp_globals globals;
static struct ftp_node node;
static IPCData ipc;
static char shown[IOBUFSIZE + 1];
static int list_ends;
static int failures;

static int request(const IPTR *tags, size_t count)
{
	size_t i;

	for (i = 0; i < count && tags[i] != TAG_DONE; i += 2)
		if (tags[i] == AR_Message)
			strcpy(shown, (const char *)tags[i + 1]);
	list_ends = i < count;
	return 0;
}

static void check(int ok, const char *what)
{
	printf("%s %s\n", ok ? "PASS" : "FAIL", what);
	failures += !ok;
}

// The message for that error of the server
static const char *message(const char *error, int debug)
{
	globals.og_oc.oc_log_debug = debug;
	strcpy(node.fn_ftp.fi_serverr, error);
	*shown = 0;
	lst_server_err(&globals, &node, &node, ERRORREQ_RETRYABORT, 0);
	printf("'%s'\n", shown);
	return shown;
}

int main(void)
{
	struct sockaddr_in address = {0};
	const unsigned char expected[] = {192, 0, 2, 200, 195, 80};
	char text[16];

	node.fn_ipc = &ipc;
	check(!strcmp(message("425 No data connection\r\n", 0), "No data connection"), "the reason without its number");
	check(!strcmp(message("425 No data connection\r\n", 1), "425 No data connection"), "with it for debugging");
	check(!strcmp(message("Error saving", 0), "Error saving"), "a text without a number stays whole");
	check(!strcmp(message("", 0), "Command Failed"), "an error without a reason");
	check(list_ends, "the list of tags of an error ends");

	list_ends = 0;
	strcpy(node.fn_ftp.fi_iobuf, "550 Rename failed\r\n");
	lst_server_reply(&globals, &node, &node, 0);
	check(!strcmp(shown, "Rename failed"), "the last reply of the server");
	check(list_ends, "the list of tags of a reply ends");

	check(pasv_to_address(&address, "227 Entering Passive Mode (192,0,2,200,195,80)") &&
			  !memcmp(&address.sin_addr, expected, 4) && !memcmp(&address.sin_port, expected + 4, 2),
		  "the address of a PASV reply");
	ftp_ipv4_to_string(address.sin_addr, text);
	check(!strcmp(text, "192.0.2.200"), "the text of that address");
	check(!pasv_to_address(&address, "227 Entering Passive Mode (192,0,2,200,0,0)"), "no address with port 0");
	printf("result: %s\n", failures ? "FAIL" : "PASS");
	return failures != 0;
}
