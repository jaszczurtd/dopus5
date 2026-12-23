/* collate-host: checks Program/linux_collate_host.c, a host program. A
   lister sorts names in the collation of the session's locale, by their
   lower case: Polish letters next to their base letters in pl_PL.UTF-8, by
   code point in C.UTF-8 and with a locale the system lacks. The session's
   LC_ALL comes as run-dopus keeps it (DOPUS_HOST_LC_ALL, "+value" or "-"),
   else LC_COLLATE counts. The helper reads the locale once, so each case runs
   in a process of its own. Without pl_PL.UTF-8 on the system its cases are
   skipped. Prints "result: PASS" when every check passes. */
#define _GNU_SOURCE
#include <locale.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/wait.h>
#include <unistd.h>
#include "linux_collate_host.h"

struct order
{
	const char *a, *b;
	int sign;
};

static const struct order polish[] = {
	{"a", "ą", -1},
	{"ą", "b", -1},
	{"l", "ł", -1},
	{"ł", "m", -1},
	{"z", "ź", -1},
	{"ź", "ż", -1},
	{"ąa", "Ąb", -1},
	{"Ą", "ą", 0},
	{"Zażółć", "zażółć", 0},
};

static const struct order code_points[] = {
	{"a", "b", -1},
	{"b", "ą", -1},
	{"z", "ż", -1},
	{"ąa", "Ąb", -1},
	{"Ą", "ą", 0},
};

static int sign(int value)
{
	return value < 0 ? -1 : value > 0;
}

static int check_orders(const char *what, const struct order *orders, int count)
{
	int failed = 0, i, got;

	for (i = 0; i < count; ++i)
	{
		got = sign(linux_collate_names(orders[i].a, orders[i].b));
		if (got != orders[i].sign || sign(linux_collate_names(orders[i].b, orders[i].a)) != -got)
		{
			printf("FAIL %s: %s against %s gives %d\n", what, orders[i].a, orders[i].b, got);
			failed = 1;
		}
	}
	printf("%s %s\n", failed ? "FAIL" : "PASS", what);
	return failed;
}

/* A byte outside UTF-8 counts as U+FFFD, and the first 255 characters decide */
static int check_bytes(void)
{
	char long_a[400], long_b[400];
	int failed = 0;

	memset(long_a, 'x', 300);
	memcpy(long_b, long_a, 300);
	long_a[299] = 'a';
	long_b[299] = 'b';
	long_a[300] = long_b[300] = 0;
	if (linux_collate_names("a\xb3", "a\xb3") || linux_collate_names("a\xb3", "a\xef\xbf\xbd"))
	{
		printf("FAIL a byte outside UTF-8 sorts as U+FFFD\n");
		failed = 1;
	}
	if (linux_collate_names(long_a, long_b))
	{
		printf("FAIL names equal in their first 255 characters are equal\n");
		failed = 1;
	}
	printf("%s bytes outside UTF-8 and long names\n", failed ? "FAIL" : "PASS");
	return failed;
}

/* Runs a case in a child: the session's variables, then the checks */
static int run_case(const char *saved_all, const char *collate, const struct order *orders, int count, const char *what)
{
	pid_t pid = fork();
	int status;

	if (pid < 0)
		return 1;
	if (!pid)
	{
		unsetenv("LC_ALL");
		unsetenv("LANG");
		if (saved_all)
		{
			setenv("DOPUS_HOST_LC_ALL", saved_all, 1);
			// run-dopus sets its own LC_ALL for the runtime
			setenv("LC_ALL", "C.UTF-8", 1);
		}
		else
			unsetenv("DOPUS_HOST_LC_ALL");
		if (collate)
			setenv("LC_COLLATE", collate, 1);
		else
			unsetenv("LC_COLLATE");
		fflush(stdout);
		_exit(check_orders(what, orders, count) | check_bytes());
	}
	if (waitpid(pid, &status, 0) != pid || !WIFEXITED(status))
		return 1;
	return WEXITSTATUS(status);
}

int main(void)
{
	locale_t pl = newlocale(LC_COLLATE_MASK, "pl_PL.UTF-8", (locale_t)0);
	int failed = 0, n_pl = sizeof(polish) / sizeof(polish[0]), n_cp = sizeof(code_points) / sizeof(code_points[0]);

	setvbuf(stdout, NULL, _IOLBF, 0);
	if (pl)
	{
		freelocale(pl);
		failed |= run_case("+pl_PL.UTF-8", 0, polish, n_pl, "the session's LC_ALL pl_PL.UTF-8");
		failed |= run_case("-", "pl_PL.UTF-8", polish, n_pl, "LC_COLLATE pl_PL.UTF-8 of a session without LC_ALL");
	}
	else
		printf("SKIP the system has no pl_PL.UTF-8\n");
	failed |= run_case("+C.UTF-8", "pl_PL.UTF-8", code_points, n_cp, "the session's LC_ALL C.UTF-8 over LC_COLLATE");
	failed |= run_case("+xx_XX.UTF-8", 0, code_points, n_cp, "a locale the system lacks");
	printf("result: %s\n", failed ? "FAIL" : "PASS");
	return failed;
}
