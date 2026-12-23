/* mode-host: checks the Linux permissions of the Access column and of the
   Protect windows, host code. Every mode from 0000 to 07777 comes back from
   its nine letters, and letters that are not such a string do not parse.
   The keys of the editor: r, w and x in the triad of the cursor, s for the
   set-ID bit of the owner or the group, t for the sticky bit, Space for the
   letter under the cursor, a digit for the triad (the cursor moves on), and
   a beep for the rest. The form of the Protect windows shows what each bit
   is and gives the masks of the answers, All users before the triads.
   Program/linux_mode_host.c sets the set-ID and sticky bits, which
   SetProtection() of the runtime cannot, and gives the errno of a missing
   file. Prints "result: PASS" when every check passes. */
#define _DEFAULT_SOURCE
#include <errno.h>
#include <fcntl.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>
#include "../../source/Include/dopus/linux_permissions.h"
#include "linux_dialog_mode.h"
#include "linux_mode_host.h"

static int failed;

static void check(int ok, const char *what)
{
	printf("%s %s\n", ok ? "PASS" : "FAIL", what);
	if (!ok)
		failed = 1;
}

/* The letters after a key at pos, "beep" when the key changes nothing */
static const char *key(const char *start, short pos, unsigned char press, short *after)
{
	static char access[10];

	snprintf(access, sizeof(access), "%s", start);
	if (linux_permissions_key(access, &pos, press))
		return "beep";
	if (after)
		*after = pos;
	return access;
}

static void check_letters(void)
{
	static const char *const bad[] = {"rwxr-xr-s", "rwtr-xr-x", "rwxr-xr-q", "r-xr-xr-", "xwxr-xr-x", "rwxrwxrwxx"};
	char access[16];
	unsigned int mode;
	int same = 1;

	for (mode = 0; mode <= 07777; mode++)
	{
		linux_permissions(access, mode);
		same &= linux_permissions_parse(access) == (int)mode;
	}
	check(same, "every mode comes back from its letters");
	linux_permissions(access, 07755);
	check(!strcmp(access, "rwsr-sr-t"), "set-ID and sticky bits with execute: rwsr-sr-t");
	linux_permissions(access, 07644);
	check(!strcmp(access, "rwSr-Sr-T"), "set-ID and sticky bits without execute: rwSr-Sr-T");
	for (unsigned int i = 0; i < sizeof(bad) / sizeof(*bad); i++)
	{
		memset(access, 0, sizeof(access));
		memcpy(access, bad[i], strlen(bad[i]));
		check(linux_permissions_parse(access) == -1, bad[i]);
	}
}

static void check_keys(void)
{
	short pos = -1;

	check(!strcmp(key("rw-r--r--", 0, 'x', NULL), "rwxr--r--"), "x switches execute of the owner");
	check(!strcmp(key("rw-r--r--", 4, 'W', NULL), "rw-rw-r--"), "W switches write of the group");
	check(!strcmp(key("rw-r--r--", 8, 'r', NULL), "rw-r-----"), "r switches read of others");
	check(!strcmp(key("rw-r--r--", 1, ' ', NULL), "r--r--r--"), "Space switches the letter under the cursor");
	check(!strcmp(key("rw-r--r--", 2, ' ', NULL), "rwxr--r--"), "Space at the third letter switches execute");
	check(!strcmp(key("rwxr-xr-x", 1, 's', NULL), "rwsr-xr-x"), "s in the owner part sets set-user-ID");
	check(!strcmp(key("rwsr-xr-x", 0, 's', NULL), "rwxr-xr-x"), "s again clears it");
	check(!strcmp(key("rwxr-xr-x", 5, 's', NULL), "rwxr-sr-x"), "s in the group part sets set-group-ID");
	check(!strcmp(key("rwxrwxrwx", 0, 't', NULL), "rwxrwxrwt"), "t sets the sticky bit anywhere");
	check(!strcmp(key("rw-r--r--", 0, '7', &pos), "rwxr--r--") && pos == 3, "a digit sets the triad, moves on");
	check(!strcmp(key("rwsr--r--", 0, '6', NULL), "rwSr--r--"), "a digit keeps the set-ID bit");
	check(!strcmp(key("rw-r--r--", 9, '5', &pos), "rw-r--r-x") && pos == 9, "a digit at the end: others");
	check(!strcmp(key("rw-r--r--", 9, 'x', NULL), "rw-r--r-x"), "a letter at the end: others");
	check(!strcmp(key("rw-r--r--", 7, 's', NULL), "beep"), "s in the others part beeps");
	check(!strcmp(key("rw-r--r--", 9, ' ', NULL), "beep"), "Space at the end beeps");
	check(!strcmp(key("rw-r--r--", 0, '8', NULL), "beep"), "8 beeps");
	check(!strcmp(key("rw-r--r--", 0, 'h', NULL), "beep"), "an Amiga letter beeps");
	check(!strcmp(key("rw-r--r--", 0, 0x10, NULL), "beep"), "a control code beeps");
}

static int choice_is(const ModeForm *form, int field, const char *page, const char *label, const char *first)
{
	const struct DialogField *f = &form->fields[field];

	return !strcmp(f->page, page) && !strcmp(f->label, label) && !strcmp(f->choices[0], first) &&
		   f->kind == DIALOG_FIELD_COMBO && f->maximum == 2;
}

static void check_form(void)
{
	ModeForm form;
	unsigned int set, clear;
	int i;

	mode_form_init(&form, 04750, 0002, 0200);
	check(choice_is(&form, 0, "Owner", "_Read", "Leave set") && choice_is(&form, 8, "Other", "E_xecute", "Leave clear"),
		  "triads: their page, permission and whether the file has it");
	check(choice_is(&form, 9, "Special", "Set _user ID", "Leave set") &&
			  choice_is(&form, 10, "Special", "Set _group ID", "Leave clear") &&
			  choice_is(&form, 11, "Special", "S_ticky", "Leave clear"),
		  "Special: set-user-ID, set-group-ID, sticky");
	check(choice_is(&form, 12, "All users", "_Read", "Use individual permissions") && form.fields[12].number == 0,
		  "All users starts with the individual permissions");
	check(form.fields[1].number == 2 && form.fields[7].number == 1 && form.fields[0].number == 0,
		  "the masks of the previous answer preset the choices");

	for (i = 0; i < MODE_FORM_FIELDS; i++)
		strcpy(form.answers[i], "0");
	strcpy(form.answers[0], "2");
	strcpy(form.answers[9], "1");
	strcpy(form.answers[11], "2");
	mode_form_masks(&form, &set, &clear);
	check(set == 04000 && clear == 01400, "answers of triads and Special");
	strcpy(form.answers[12], "1");
	strcpy(form.answers[14], "2");
	mode_form_masks(&form, &set, &clear);
	check(set == 04444 && clear == 01111, "All users wins over the owner's read");
}

static void check_chmod(void)
{
	char dir[] = "/tmp/mode-host-XXXXXX", path[64];
	struct stat st;
	int fd;

	if (!mkdtemp(dir))
	{
		check(0, "temporary directory");
		return;
	}
	snprintf(path, sizeof(path), "%s/file", dir);
	fd = open(path, O_CREAT | O_WRONLY, 0600);
	check(fd >= 0 && !close(fd), "a file to change");
	check(!modehost_set(path, 04751) && !stat(path, &st) && (st.st_mode & 07777) == 04751, "set-user-ID: 4751");
	check(!modehost_set(dir, 01777) && !stat(dir, &st) && (st.st_mode & 07777) == 01777, "sticky directory: 1777");
	check(!modehost_set(path, 010644) && !stat(path, &st) && (st.st_mode & 07777) == 0644, "only the 12 bits count");
	snprintf(path, sizeof(path), "%s/missing", dir);
	check(modehost_set(path, 0644) == ENOENT, "a missing file: ENOENT");
	snprintf(path, sizeof(path), "%s/file", dir);
	unlink(path);
	modehost_set(dir, 0700);
	rmdir(dir);
}

int main(void)
{
	check_letters();
	check_keys();
	check_form();
	check_chmod();
	printf("result: %s\n", failed ? "FAIL" : "PASS");
	return failed;
}
