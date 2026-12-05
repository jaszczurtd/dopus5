/*

Directory Opus 5
AxRT (Linux) port: sound playback through the host's audio server

This program is free software; you can redistribute it and/or
modify it under the terms of the AROS Public License version 1.1.

*/

/*
 * AxRT's ahi.device has only the void driver, so sounds go to the Linux
 * audio server instead (PipeWire or PulseAudio, ALSA as the last resort).
 * Host headers only: play.c sees these functions through play_host.h.
 */

#include <errno.h>
#include <signal.h>
#include <spawn.h>
#include <sys/types.h>
#include <sys/wait.h>
#include "play_host.h"
#include "../../Library/linux_host_env.h"

int play_host_start(const char *hostpath)
{
	static const char *const players[] = {"pw-play", "paplay", "aplay"};
	unsigned int num;
	char **env;
	int ret = -1;

	// The environment of the session, as for the other programs DOpus
	// starts: a sanitizer build must not preload its runtime into the player
	if (!(env = hostenv_environ()))
		return -1;
	for (num = 0; num < sizeof(players) / sizeof(players[0]); num++)
	{
		char *argv[] = {(char *)players[num], (char *)hostpath, 0};
		pid_t pid;

		if (posix_spawnp(&pid, players[num], 0, 0, argv, env) == 0)
		{
			ret = (int)pid;
			break;
		}
	}
	hostenv_free(env);
	return ret;
}

int play_host_wait(int pid)
{
	int status = 0;

	while (waitpid((pid_t)pid, &status, 0) < 0)
	{
		if (errno != EINTR)
			return -1;
	}
	return (WIFEXITED(status)) ? WEXITSTATUS(status) : -1;
}

void play_host_stop(int pid)
{
	if (pid > 0)
		kill((pid_t)pid, SIGTERM);
}
