/*

Directory Opus 5
AxRT (Linux) port: environment of the Linux programs DOpus starts

This program is free software; you can redistribute it and/or
modify it under the terms of the AROS Public License version 1.1.

*/

/*
 * Host headers only; see linux_host_env.h. The program, the library and the
 * modules that start Linux programs each build this file.
 */

#define _GNU_SOURCE
#include <errno.h>
#include <pthread.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>
#include <sys/types.h>
#include <sys/wait.h>
#include "linux_host_env.h"

extern char **environ;

#if defined(__SANITIZE_THREAD__) || defined(__SANITIZE_ADDRESS__)
	#define CHILD_DROPS_PRELOAD 1
#endif

#define HOST_PREFIX "DOPUS_HOST_"
#define HOST_PREFIX_LEN (sizeof(HOST_PREFIX) - 1)
#define LAUNCH_PREFIX "DOPUS_LAUNCH_"
#define LAUNCH_PREFIX_LEN (sizeof(LAUNCH_PREFIX) - 1)

/********************************** Environment ***********************************/

/* Does entry ("NAME=value") set the variable name of length len? */
static int env_is(const char *entry, const char *name, size_t len)
{
	return !strncmp(entry, name, len) && entry[len] == '=';
}

/* Is the variable of entry kept in a DOPUS_HOST_ variable? */
static int env_saved(const char *entry)
{
	size_t len = strcspn(entry, "=");
	char **e;

	for (e = environ; *e; e++)
		if (!strncmp(*e, HOST_PREFIX, HOST_PREFIX_LEN) && env_is(*e + HOST_PREFIX_LEN, entry, len))
			return 1;
	return 0;
}

static int env_dropped(const char *entry)
{
#ifdef CHILD_DROPS_PRELOAD
	if (env_is(entry, "LD_PRELOAD", 10))
		return 1;
#else
	(void)entry;
#endif
	return 0;
}

const char *hostenv_locale(const char *category)
{
	const char *value = getenv(HOST_PREFIX "LC_ALL");

	/* "+value" when the session set LC_ALL, "-" when it did not */
	if (value)
		value = value[0] == '+' ? value + 1 : 0;
	else
		value = getenv("LC_ALL");
	if (!value || !*value)
		value = getenv(category);
	if (!value || !*value)
		value = getenv("LANG");
	return value && *value ? value : 0;
}

char **hostenv_environ(void)
{
	char **env, **e;
	size_t count = 0, n = 0;

	for (e = environ; *e; e++)
		count++;
	if (!(env = calloc(count + 1, sizeof(char *))))
		return 0;

	for (e = environ; *e; e++)
	{
		char *entry = *e, *copy;

		// A saved session value replaces the variable
		if (!strncmp(entry, HOST_PREFIX, HOST_PREFIX_LEN))
		{
			char *name = entry + HOST_PREFIX_LEN, *value = strchr(name, '=');

			if (!value || value == name || value[1] != '+')
				continue;
			if (!(copy = malloc(strlen(entry) - HOST_PREFIX_LEN)))
				goto fail;
			memcpy(copy, name, value - name + 1);
			strcpy(copy + (value - name) + 1, value + 2);
			if (env_dropped(copy))
			{
				free(copy);
				continue;
			}
			env[n++] = copy;
			continue;
		}
		if (env_saved(entry) || env_dropped(entry))
			continue;
		if (!(env[n++] = strdup(entry)))
			goto fail;
	}
	return env;

fail:
	hostenv_free(env);
	return 0;
}

void hostenv_free(char **env)
{
	char **e;

	if (!env)
		return;
	for (e = env; *e; e++)
		free(*e);
	free(env);
}

/************************************ Starting ************************************/

static void *reaper(void *arg)
{
	pid_t pid = (pid_t)(intptr_t)arg;
	int status;

	while (waitpid(pid, &status, 0) < 0 && errno == EINTR)
		;
	return 0;
}

void hostenv_reap(pid_t pid)
{
	pthread_attr_t tattr;
	pthread_t thread;

	pthread_attr_init(&tattr);
	pthread_attr_setdetachstate(&tattr, PTHREAD_CREATE_DETACHED);
	pthread_attr_setstacksize(&tattr, 64 * 1024);
	(void)pthread_create(&thread, &tattr, reaper, (void *)(intptr_t)pid);
	pthread_attr_destroy(&tattr);
}

char **hostenv_with(char *const vars[])
{
	char **env, **out;
	size_t count = 0, extra = 0, n = 0, i;

	if (!(env = hostenv_environ()))
		return 0;
	if (!vars || !vars[0])
		return env;
	while (env[count])
		count++;
	while (vars[extra])
		extra++;
	if (!(out = calloc(count + extra + 1, sizeof(char *))))
	{
		hostenv_free(env);
		return 0;
	}
	for (i = 0; i < count; i++)
	{
		size_t len = strcspn(env[i], "="), v;
		int set = 0;

		for (v = 0; v < extra && !set; v++)
			set = env_is(vars[v], env[i], len);
		if (set)
			free(env[i]);
		else
			out[n++] = env[i];
	}
	free(env);
	for (i = 0; i < extra; i++)
		if (!(out[n++] = strdup(vars[i])))
		{
			hostenv_free(out);
			return 0;
		}
	return out;
}

/****************************** Programs of the user ******************************/

char **hostenv_user_argv(char *const argv[])
{
	static char *const scope[] = {"systemd-run", "--user", "--scope", "--quiet", "--collect", "--"};
	enum { SCOPE_ARGS = sizeof(scope) / sizeof(scope[0]) };
	const char *own = getenv(LAUNCH_PREFIX "SCOPE");
	size_t count = 0;
	char **out;

	if (!own || strcmp(own, "1"))
		return (char **)argv;
	while (argv[count])
		count++;
	if (!(out = malloc(sizeof(char *) * (SCOPE_ARGS + count + 1))))
		return 0;
	memcpy(out, scope, sizeof(scope));
	memcpy(out + SCOPE_ARGS, argv, sizeof(char *) * (count + 1));
	return out;
}

char **hostenv_user_env(char *const vars[])
{
	char **env, **e, **kept;

	if (!(env = hostenv_with(vars)))
		return 0;
	for (e = kept = env; *e; e++)
		if (!strncmp(*e, LAUNCH_PREFIX, LAUNCH_PREFIX_LEN))
			free(*e);
		else
			*kept++ = *e;
	*kept = 0;
	return env;
}
