/* play-host <work directory>: checks Modules/play/play_host.c, host code,
   with players of its own in a directory that alone is PATH; each writes
   its arguments to a file. pw-play gets the volume of the sound (1 to 64)
   as a factor before the file, in thousandths with an exponent, which it
   reads the same in every locale (--volume=500e-3 for 32); without
   pw-play, paplay gets it from 0 to 65536 (--volume=32768 for 32); without
   either, aplay gets only the file. A volume outside 1 to 64 plays at full
   volume, and with no player there is no process. Prints "result: PASS" when
   every check passes. */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>
#include "play_host.h"
#include "host-fixture.h"

static const char *const players[] = {"pw-play", "paplay", "aplay"};

/* The bin directory of the fixture with only that player, or none */
static void only_player(const char *player)
{
	char name[64], script[1400];

	for (unsigned int i = 0; i < sizeof(players) / sizeof(players[0]); i++)
	{
		snprintf(name, sizeof(name), "bin/%s", players[i]);
		unlink(at(name));
	}
	if (!player)
		return;
	snprintf(name, sizeof(name), "bin/%s", player);
	snprintf(script, sizeof(script), "#!/bin/sh\nfor a in \"$@\"; do printf '[%%s]' \"$a\"; done > '%s'\n", at("args"));
	write_file(name, script);
	chmod(at(name), 0700);
}

/* The arguments the player got for a sound at that volume, each in [ ]; ""
   when it did not run */
static const char *played(const char *player, int volume)
{
	static char args[1400];
	FILE *f;
	size_t got;
	int pid;

	args[0] = 0;
	unlink(at("args"));
	only_player(player);
	if ((pid = play_host_start(at("a sound.wav"), volume)) <= 0 || play_host_wait(pid) != 0 ||
		!(f = fopen(at("args"), "r")))
		return args;
	got = fread(args, 1, sizeof(args) - 1, f);
	args[got] = 0;
	fclose(f);
	return args;
}

static void expect(const char *player, int volume, const char *option)
{
	char want[1400], what[128];
	const char *got = played(player, volume);

	snprintf(want, sizeof(want), "%s[%s]", option, at("a sound.wav"));
	snprintf(what, sizeof(what), "%s at volume %d: %s", player, volume, option[0] ? option : "no volume");
	check(!strcmp(got, want), what);
	if (strcmp(got, want))
		printf("  got %s\n", got);
}

int main(int argc, char **argv)
{
	char command[1200];

	if (argc != 2)
	{
		fprintf(stderr, "usage: play-host <work directory>\n");
		return 2;
	}
	snprintf(work, sizeof(work), "%s/play-host", argv[1]);
	if (snprintf(command, sizeof(command), "rm -rf '%s'", work) >= (int)sizeof(command) || system(command) ||
		mkdir(work, 0700) || mkdir(at("bin"), 0700))
		return 2;
	write_file("a sound.wav", "");
	setenv("PATH", at("bin"), 1);

	expect("pw-play", 32, "[--volume=500e-3]");
	expect("pw-play", 64, "[--volume=1000e-3]");
	expect("pw-play", 1, "[--volume=15e-3]");
	expect("pw-play", 0, "[--volume=1000e-3]");
	expect("paplay", 32, "[--volume=32768]");
	expect("paplay", 64, "[--volume=65536]");
	expect("aplay", 32, "");

	only_player(NULL);
	check(play_host_start(at("a sound.wav"), 64) < 0, "no player: no process");

	printf("result: %s\n", failed ? "FAIL" : "PASS");
	return failed;
}
