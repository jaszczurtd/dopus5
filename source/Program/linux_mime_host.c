/*

Directory Opus 5
AxRT (Linux) port: MIME types and icons of the Linux desktop

This program is free software; you can redistribute it and/or
modify it under the terms of the AROS Public License version 1.1.

*/

/*
 * Host headers only; linux_mime.c sees these functions through
 * linux_mime_host.h. Files without an icon of their own show the image the
 * Linux icon theme has for their MIME type:
 *  - the type comes from the shared-mime-info database (globs2, then magic,
 *    then a text or binary guess), as GIO and Caja do;
 *  - the icon names are those of GIO: the "icons" entry, the type with '-'
 *    for '/', then the generic icon ("generic-icons", else "<media>-x-generic");
 *  - the theme is the session's (gsettings), searched with its parents as in
 *    the freedesktop icon theme specification, PNG files only.
 * The PNG found is copied into ~/.cache/dopus5/mime-icons as a .info file,
 * which icon.library reads as a PNG icon. When the desktop settings change
 * (dconf's database is written), the theme is read again; icons read after
 * that, for example when a directory is read again, use the new theme.
 */

#define _GNU_SOURCE /* FNM_CASEFOLD */
#include <ctype.h>
#include <errno.h>
#include <fcntl.h>
#include <fnmatch.h>
#include <limits.h>
#include <pthread.h>
#include <spawn.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include <sys/stat.h>
#include <sys/wait.h>
#include <time.h>
#include <unistd.h>
#include "../Library/linux_host_env.h"
#include "linux_mime_host.h"

#define ICON_SIZE 48

/************************************ MIME database *******************************/

typedef struct
{
	int weight;
	int literal; /* no wildcard: compare the whole name */
	int suffix;	 /* "*.ext": compare the end */
	int cs;		 /* case-sensitive */
	int len;
	char *mime;
	char *pattern;
} Glob;

typedef struct
{
	int indent;
	int offset, range;
	int len;
	unsigned char *value, *mask;
} Matchlet;

typedef struct
{
	int priority;
	char *mime;
	int count;
	Matchlet *m;
} MagicRule;

typedef struct
{
	char *key, *value;
} Pair;

static Glob *globs;
static int nglobs;
static MagicRule *magic;
static int nmagic;
static Pair *icons, *generic, *subclasses;
static int nicons, ngeneric, nsubclasses;

static void *grow(void *array, int count, size_t size)
{
	if ((count & 63) == 0)
		array = realloc(array, (count + 64) * size);
	return array;
}

static void read_globs(const char *path)
{
	FILE *f = fopen(path, "r");
	char line[512];

	if (!f)
		return;
	while (fgets(line, sizeof(line), f))
	{
		char *w = line, *mime, *pat, *flags;
		Glob *g;

		if (line[0] == '#')
			continue;
		line[strcspn(line, "\n")] = 0;
		if (!(mime = strchr(w, ':')) || !(pat = strchr(++mime, ':')))
			continue;
		mime[-1] = 0;
		*pat++ = 0;
		if ((flags = strchr(pat, ':')))
			*flags++ = 0;
		if (!(globs = grow(globs, nglobs, sizeof(Glob))))
			break;
		g = &globs[nglobs++];
		g->weight = atoi(w);
		g->mime = strdup(mime);
		g->pattern = strdup(pat);
		g->len = strlen(pat);
		g->cs = flags && strstr(flags, "cs");
		g->literal = !strpbrk(pat, "*?[");
		g->suffix = pat[0] == '*' && pat[1] == '.' && !strpbrk(pat + 1, "*?[");
	}
	fclose(f);
}

static int be16(FILE *f)
{
	int a = fgetc(f), b = fgetc(f);
	return (a < 0 || b < 0) ? -1 : (a << 8) | b;
}

/* Number in the magic file: digits up to a delimiter (left unread) */
static int magic_number(FILE *f, int *value)
{
	int c, v = 0, any = 0;

	while ((c = fgetc(f)) >= '0' && c <= '9')
	{
		v = v * 10 + (c - '0');
		any = 1;
	}
	if (c >= 0)
		ungetc(c, f);
	*value = v;
	return any;
}

/* The binary magic file: "[priority:type]" sections, then matchlets
   "[indent]>offset=<len16><value>[&<mask>][~wordsize][+range]\n" */
static void read_magic(const char *path)
{
	FILE *f = fopen(path, "rb");
	char header[16];
	MagicRule *rule = 0;
	int c;

	if (!f)
		return;
	if (fread(header, 1, 12, f) != 12 || memcmp(header, "MIME-Magic\0\n", 12))
	{
		fclose(f);
		return;
	}
	while ((c = fgetc(f)) >= 0)
	{
		if (c == '[')
		{
			char buf[256];
			int n = 0;

			while ((c = fgetc(f)) >= 0 && c != ']' && n < (int)sizeof(buf) - 1)
				buf[n++] = c;
			buf[n] = 0;
			while (c >= 0 && c != '\n')
				c = fgetc(f);
			if (!(magic = grow(magic, nmagic, sizeof(MagicRule))))
				break;
			rule = &magic[nmagic++];
			memset(rule, 0, sizeof(*rule));
			rule->priority = atoi(buf);
			rule->mime = strdup(strchr(buf, ':') ? strchr(buf, ':') + 1 : buf);
			continue;
		}
		else
		{
			Matchlet m;
			int len;

			memset(&m, 0, sizeof(m));
			ungetc(c, f);
			if (!magic_number(f, &m.indent))
				m.indent = 0;
			if (fgetc(f) != '>' || !magic_number(f, &m.offset) || fgetc(f) != '=' || (len = be16(f)) < 0)
				break;
			m.len = len;
			m.value = malloc(len ? len : 1);
			if (!m.value || fread(m.value, 1, len, f) != (size_t)len)
				break;
			m.range = 1;
			while ((c = fgetc(f)) >= 0 && c != '\n')
			{
				int v;

				if (c == '&')
				{
					m.mask = malloc(len ? len : 1);
					if (!m.mask || fread(m.mask, 1, len, f) != (size_t)len)
						break;
				}
				else if (c == '~')
					magic_number(f, &v); /* word size: byte order, ignored */
				else if (c == '+')
				{
					magic_number(f, &v);
					m.range = v ? v : 1;
				}
			}
			if (rule)
			{
				rule->m = grow(rule->m, rule->count, sizeof(Matchlet));
				if (rule->m)
					rule->m[rule->count++] = m;
			}
		}
	}
	fclose(f);
}

static void read_pairs(const char *path, Pair **list, int *count)
{
	FILE *f = fopen(path, "r");
	char line[512];

	if (!f)
		return;
	while (fgets(line, sizeof(line), f))
	{
		char *sep;

		line[strcspn(line, "\n")] = 0;
		if (line[0] == '#' || !(sep = strchr(line, ':')))
			continue;
		*sep++ = 0;
		if (!(*list = grow(*list, *count, sizeof(Pair))))
			break;
		(*list)[*count].key = strdup(line);
		(*list)[*count].value = strdup(sep);
		(*count)++;
	}
	fclose(f);
}

/* "child parent" lines */
static void read_subclasses(const char *path)
{
	FILE *f = fopen(path, "r");
	char line[512];

	if (!f)
		return;
	while (fgets(line, sizeof(line), f))
	{
		char *sep;

		line[strcspn(line, "\n")] = 0;
		if (!(sep = strchr(line, ' ')))
			continue;
		*sep++ = 0;
		if (!(subclasses = grow(subclasses, nsubclasses, sizeof(Pair))))
			break;
		subclasses[nsubclasses].key = strdup(line);
		subclasses[nsubclasses].value = strdup(sep);
		nsubclasses++;
	}
	fclose(f);
}

static const char *pair_find(Pair *list, int count, const char *key)
{
	int i;

	for (i = 0; i < count; i++)
		if (!strcmp(list[i].key, key))
			return list[i].value;
	return 0;
}

/* exact: compare case-sensitively, whatever the pattern's flag says */
static int glob_match(const Glob *g, const char *name, int len, int exact)
{
	int cs = exact || g->cs;

	if (g->literal)
		return cs ? !strcmp(name, g->pattern) : !strcasecmp(name, g->pattern);
	if (g->suffix)
	{
		int slen = g->len - 1;
		return len >= slen &&
			   (cs ? !strcmp(name + len - slen, g->pattern + 1) : !strcasecmp(name + len - slen, g->pattern + 1));
	}
	return fnmatch(g->pattern, name, cs ? 0 : FNM_CASEFOLD) == 0;
}

static int matchlet_at(const Matchlet *m, const unsigned char *data, int len)
{
	int start, i;

	for (start = m->offset; start < m->offset + m->range && start + m->len <= len; start++)
	{
		for (i = 0; i < m->len; i++)
		{
			unsigned char d = data[start + i], v = m->value[i];
			if (m->mask)
			{
				d &= m->mask[i];
				v &= m->mask[i];
			}
			if (d != v)
				break;
		}
		if (i == m->len)
			return 1;
	}
	return 0;
}

/* Matchlets form a tree by indent: a rule matches when a top-level matchlet
   matches together with one chain of its children down to a leaf */
static int matchlets_match(const MagicRule *r, int first, int indent, const unsigned char *data, int len)
{
	int i;

	for (i = first; i < r->count && r->m[i].indent >= indent; i++)
	{
		if (r->m[i].indent != indent)
			continue;
		if (matchlet_at(&r->m[i], data, len))
		{
			if (i + 1 >= r->count || r->m[i + 1].indent <= indent)
				return 1;
			if (matchlets_match(r, i + 1, indent + 1, data, len))
				return 1;
		}
	}
	return 0;
}

/************************************ Icon themes *********************************/

typedef struct
{
	char *path; /* base directory + theme + subdirectory */
	int size, min, max, threshold, scale, type; /* type: 0 fixed, 1 scalable, 2 threshold */
} ThemeDir;

typedef struct
{
	char *name;
	ThemeDir *dirs;
	int ndirs;
} Theme;

static Theme themes[16];
static int nthemes;
static char *basedirs[8];
static int nbasedirs;

static void add_basedir(const char *path)
{
	struct stat st;

	if (nbasedirs < 8 && path && stat(path, &st) == 0 && S_ISDIR(st.st_mode))
		basedirs[nbasedirs++] = strdup(path);
}

static void theme_dirs(Theme *t, char *list)
{
	char *tok, *save = 0;

	for (tok = strtok_r(list, ",", &save); tok; tok = strtok_r(0, ",", &save))
	{
		if (!(t->dirs = grow(t->dirs, t->ndirs, sizeof(ThemeDir))))
			break;
		memset(&t->dirs[t->ndirs], 0, sizeof(ThemeDir));
		t->dirs[t->ndirs].path = strdup(tok);
		t->dirs[t->ndirs].threshold = 2;
		t->dirs[t->ndirs].scale = 1;
		t->dirs[t->ndirs].type = 2;
		t->ndirs++;
	}
}

static char *theme_value(const char *key, char *line)
{
	size_t n = strlen(key);
	if (!strncmp(line, key, n) && line[n] == '=')
		return line + n + 1;
	return 0;
}

static void add_theme(const char *name);

/* index.theme: directory list and the size keys of each directory */
static void load_theme(Theme *t)
{
	char path[PATH_MAX], line[4096], section[256] = "";
	FILE *f = 0;
	int b;

	for (b = 0; b < nbasedirs && !f; b++)
	{
		snprintf(path, sizeof(path), "%s/%s/index.theme", basedirs[b], t->name);
		f = fopen(path, "r");
	}
	if (!f)
		return;
	while (fgets(line, sizeof(line), f))
	{
		char *v;
		int i;

		line[strcspn(line, "\r\n")] = 0;
		if (line[0] == '[')
		{
			snprintf(section, sizeof(section), "%.*s", (int)strcspn(line + 1, "]"), line + 1);
			continue;
		}
		if (!strcmp(section, "Icon Theme"))
		{
			if ((v = theme_value("Directories", line)) && !t->dirs)
				theme_dirs(t, v);
			else if ((v = theme_value("Inherits", line)))
			{
				char *tok, *save = 0, *copy = strdup(v);
				for (tok = strtok_r(copy, ",", &save); tok; tok = strtok_r(0, ",", &save))
					add_theme(tok);
				free(copy);
			}
			continue;
		}
		/* keys of a directory section */
		for (i = 0; i < t->ndirs; i++)
		{
			ThemeDir *d = &t->dirs[i];
			if (strcmp(d->path, section))
				continue;
			if ((v = theme_value("Size", line)))
				d->size = d->min = d->max = atoi(v);
			else if ((v = theme_value("MinSize", line)))
				d->min = atoi(v);
			else if ((v = theme_value("MaxSize", line)))
				d->max = atoi(v);
			else if ((v = theme_value("Threshold", line)))
				d->threshold = atoi(v);
			else if ((v = theme_value("Scale", line)))
				d->scale = atoi(v);
			else if ((v = theme_value("Type", line)))
				d->type = !strcmp(v, "Fixed") ? 0 : !strcmp(v, "Scalable") ? 1 : 2;
		}
	}
	fclose(f);
}

static void add_theme(const char *name)
{
	int i;

	for (i = 0; i < nthemes; i++)
		if (!strcmp(themes[i].name, name))
			return;
	if (nthemes >= 16 || !*name)
		return;
	themes[nthemes].name = strdup(name);
	themes[nthemes].dirs = 0;
	themes[nthemes].ndirs = 0;
	load_theme(&themes[nthemes++]);
}

/* First line that "gsettings get <schema> <key>" prints, empty on failure.
   gsettings starts directly, without a shell, and with the environment of
   other programs started from DOpus: in a sanitizer build the sanitizer
   runtime is preloaded into DOpus only, as under a preloaded
   ThreadSanitizer the shell and gsettings crash. */
static void gsettings_get(const char *schema, const char *key, char *line, size_t size)
{
	char *argv[] = {"gsettings", "get", (char *)schema, (char *)key, 0};
	char **envp;
	posix_spawn_file_actions_t fa;
	int fds[2], status, ok;
	pid_t pid;
	size_t used = 0;
	ssize_t r;

	line[0] = 0;
	if (!(envp = hostenv_environ()))
		return;
	if (pipe2(fds, O_CLOEXEC) != 0)
	{
		hostenv_free(envp);
		return;
	}
	posix_spawn_file_actions_init(&fa);
	posix_spawn_file_actions_adddup2(&fa, fds[1], 1);
	posix_spawn_file_actions_addopen(&fa, 2, "/dev/null", O_WRONLY, 0);
	ok = posix_spawnp(&pid, "gsettings", &fa, 0, argv, envp) == 0;
	posix_spawn_file_actions_destroy(&fa);
	hostenv_free(envp);
	close(fds[1]);
	while (ok && used + 1 < size && (r = read(fds[0], line + used, size - 1 - used)) != 0)
	{
		if (r < 0 && errno == EINTR)
			continue;
		if (r < 0)
			break;
		used += r;
	}
	close(fds[0]);
	line[used] = 0;
	line[strcspn(line, "\n")] = 0;
	if (ok)
		while (waitpid(pid, &status, 0) < 0 && errno == EINTR)
			;
}

/* Theme of the session: MATE, then GNOME settings */
static void session_theme(char *name, size_t size)
{
	static const char *const schemas[] = {"org.mate.interface", "org.gnome.desktop.interface"};
	unsigned int i;

	name[0] = 0;
	for (i = 0; i < sizeof(schemas) / sizeof(schemas[0]) && !name[0]; i++)
	{
		char line[256], *s = line, *e;

		gsettings_get(schemas[i], "icon-theme", line, sizeof(line));
		s += strspn(s, " '\"");
		e = s + strcspn(s, "'\"");
		*e = 0;
		snprintf(name, size, "%s", s);
	}
}

static int dir_matches(const ThemeDir *d, int size)
{
	if (d->scale != 1)
		return 0;
	if (d->type == 0)
		return d->size == size;
	if (d->type == 1)
		return d->min <= size && size <= d->max;
	return d->size - d->threshold <= size && size <= d->size + d->threshold;
}

static int dir_distance(const ThemeDir *d, int size)
{
	if (d->type == 0)
		return abs(d->size - size);
	if (d->type == 1)
		return size < d->min ? d->min - size : size > d->max ? size - d->max : 0;
	return size < d->size - d->threshold ? d->min - size : size > d->size + d->threshold ? size - d->max : 0;
}

static int theme_file(const Theme *t, const ThemeDir *d, const char *icon, char *out, size_t outlen)
{
	int b;

	for (b = 0; b < nbasedirs; b++)
	{
		snprintf(out, outlen, "%s/%s/%s/%s.png", basedirs[b], t->name, d->path, icon);
		if (access(out, R_OK) == 0)
			return 1;
	}
	return 0;
}

/* The specification's LookupIcon(), PNG only */
static int theme_lookup(const Theme *t, const char *icon, char *out, size_t outlen)
{
	char best[PATH_MAX];
	int i, dist = INT_MAX;

	for (i = 0; i < t->ndirs; i++)
		if (t->dirs[i].scale == 1 && dir_matches(&t->dirs[i], ICON_SIZE) && theme_file(t, &t->dirs[i], icon, out, outlen))
			return 1;
	for (i = 0; i < t->ndirs; i++)
	{
		int d;
		if (t->dirs[i].scale != 1 || (d = dir_distance(&t->dirs[i], ICON_SIZE)) >= dist)
			continue;
		if (theme_file(t, &t->dirs[i], icon, out, outlen))
		{
			dist = d;
			snprintf(best, sizeof(best), "%s", out);
		}
	}
	if (dist == INT_MAX)
		return 0;
	snprintf(out, outlen, "%s", best);
	return 1;
}

/************************************ Interface ***********************************/

static pthread_once_t once = PTHREAD_ONCE_INIT;
static pthread_mutex_t theme_lock = PTHREAD_MUTEX_INITIALIZER; /* themes, found */
static Pair *found;
static int nfound;
static char cachedir[PATH_MAX], dconf[PATH_MAX], theme_name[128];
static struct timespec dconf_time;
static int theme_refresh_pending;

static void free_themes(void)
{
	int t, d;

	for (t = 0; t < nthemes; t++)
	{
		for (d = 0; d < themes[t].ndirs; d++)
			free(themes[t].dirs[d].path);
		free(themes[t].dirs);
		free(themes[t].name);
	}
	nthemes = 0;
	for (t = 0; t < nfound; t++)
	{
		free(found[t].key);
		free(found[t].value);
	}
	nfound = 0;
}

static void load_themes(void)
{
	session_theme(theme_name, sizeof(theme_name));
	if (theme_name[0])
		add_theme(theme_name);
	add_theme("hicolor");
}

/* With theme_lock held: read the theme again after the settings changed */
static void check_theme(void)
{
	struct stat st;
	char name[128];

	if (!dconf[0] || stat(dconf, &st) != 0 ||
		(st.st_mtim.tv_sec == dconf_time.tv_sec && st.st_mtim.tv_nsec == dconf_time.tv_nsec))
		return;
	dconf_time = st.st_mtim;
	session_theme(name, sizeof(name));
	if (!strcmp(name, theme_name))
		return;
	free_themes();
	load_themes();
	theme_refresh_pending = 1;
}

static void mime_init(void)
{
	const char *home = getenv("HOME"), *data = getenv("XDG_DATA_DIRS"), *cache = getenv("XDG_CACHE_HOME");
	char path[PATH_MAX];
	char *copy, *tok, *save = 0;

	read_globs("/usr/share/mime/globs2");
	read_magic("/usr/share/mime/magic");
	read_pairs("/usr/share/mime/icons", &icons, &nicons);
	read_pairs("/usr/share/mime/generic-icons", &generic, &ngeneric);
	read_subclasses("/usr/share/mime/subclasses");

	if (home)
	{
		snprintf(path, sizeof(path), "%s/.icons", home);
		add_basedir(path);
		snprintf(path, sizeof(path), "%s/.local/share/icons", home);
		add_basedir(path);
	}
	copy = strdup(data && *data ? data : "/usr/local/share:/usr/share");
	for (tok = strtok_r(copy, ":", &save); tok; tok = strtok_r(0, ":", &save))
	{
		snprintf(path, sizeof(path), "%s/icons", tok);
		add_basedir(path);
	}
	free(copy);

	if (home)
	{
		struct stat st;

		snprintf(dconf, sizeof(dconf), "%s/.config/dconf/user", home);
		if (stat(dconf, &st) == 0)
			dconf_time = st.st_mtim;
	}
	load_themes();

	if (cache && *cache)
		snprintf(cachedir, sizeof(cachedir), "%s/dopus5/mime-icons", cache);
	else if (home)
		snprintf(cachedir, sizeof(cachedir), "%s/.cache/dopus5/mime-icons", home);
}

/* Is a a kind of b: shared-mime-info subclasses, and any text type is plain text */
static int is_subclass(const char *a, const char *b, int depth)
{
	int i;

	if (!strcmp(a, b))
		return 1;
	if (!strcmp(b, "text/plain") && !strncmp(a, "text/", 5))
		return 1;
	if (depth > 8)
		return 0;
	for (i = 0; i < nsubclasses; i++)
		if (!strcmp(subclasses[i].key, a) && is_subclass(subclasses[i].value, b, depth + 1))
			return 1;
	return 0;
}

static const char *type_by_name(const char *name)
{
	const Glob *best = 0;
	int i, pass, len = strlen(name);

	/* As xdgmime: patterns matching with the exact case first ("*.c" for
	   "x.c" against "*.C"), then the case-insensitive ones */
	for (pass = 0; pass < 2 && !best; pass++)
		for (i = 0; i < nglobs; i++)
		{
			const Glob *g = &globs[i];
			if (pass == 1 && g->cs)
				continue;
			if ((!best || g->weight > best->weight || (g->weight == best->weight && g->len > best->len)) &&
				glob_match(g, name, len, pass == 0))
				best = g;
		}
	return best ? best->mime : 0;
}

static const char *type_by_magic(const unsigned char *data, int len)
{
	const MagicRule *best = 0;
	int i;

	for (i = 0; i < nmagic; i++)
		if ((!best || magic[i].priority > best->priority) && matchlets_match(&magic[i], 0, 0, data, len))
			best = &magic[i];
	return best ? best->mime : 0;
}

const char *mimehost_type(const char *name, int is_dir, int is_exec, long size, const unsigned char *data, int len)
{
	const char *glob, *sniff = 0, *mime;
	int i;

	pthread_once(&once, mime_init);
	if (is_dir)
		return "inode/directory";
	if (size == 0)
		return "application/x-zerosize";
	glob = type_by_name(name);
	if (len > 0)
		sniff = type_by_magic(data, len);

	/* The contents may name a more precise kind of the name's type */
	if (glob)
		mime = (sniff && is_subclass(sniff, glob, 0)) ? sniff : glob;
	else if (sniff)
		mime = sniff;
	else if (len < 0)
		mime = "application/octet-stream";
	else
	{
		mime = "text/plain";
		for (i = 0; i < len; i++)
			if (data[i] == 0 || (data[i] < 32 && !isspace(data[i])))
			{
				mime = is_exec ? "application/x-executable" : "application/octet-stream";
				break;
			}
	}

	/* GIO calls an executable ELF shared object (PIE) an executable */
	if (is_exec && !strcmp(mime, "application/x-sharedlib"))
		mime = "application/x-executable";
	return mime;
}

int mimehost_supertypes(const char *mime, const char **out, int max)
{
	int n = 0, i, j, k;

	pthread_once(&once, mime_init);
	if (max < 1)
		return 0;
	out[n++] = mime;
	for (i = 0; i < n; i++)
		for (j = 0; j < nsubclasses && n < max; j++)
		{
			if (strcmp(subclasses[j].key, out[i]))
				continue;
			for (k = 0; k < n && strcmp(out[k], subclasses[j].value); k++)
				;
			if (k == n)
				out[n++] = subclasses[j].value;
		}
	if (!strncmp(mime, "text/", 5) && n < max)
	{
		for (k = 0; k < n && strcmp(out[k], "text/plain"); k++)
			;
		if (k == n)
			out[n++] = "text/plain";
	}
	return n;
}

/* Copy src to dst unless dst is already a copy of the same size and age */
static int copy_file(const char *src, const char *dst)
{
	struct stat s, d;
	char tmp[PATH_MAX + 8], buf[8192];
	FILE *in, *out;
	size_t n;

	if (stat(src, &s) != 0)
		return 0;
	if (stat(dst, &d) == 0 && d.st_size == s.st_size && d.st_mtime >= s.st_mtime)
		return 1;
	snprintf(tmp, sizeof(tmp), "%s.%d", dst, (int)getpid());
	if (!(in = fopen(src, "rb")))
		return 0;
	if (!(out = fopen(tmp, "wb")))
	{
		fclose(in);
		return 0;
	}
	while ((n = fread(buf, 1, sizeof(buf), in)) > 0)
		fwrite(buf, 1, n, out);
	fclose(in);
	if (fclose(out) != 0 || rename(tmp, dst) != 0)
	{
		unlink(tmp);
		return 0;
	}
	return 1;
}

static void make_dirs(const char *path)
{
	char tmp[PATH_MAX], *p;

	snprintf(tmp, sizeof(tmp), "%s", path);
	for (p = tmp + 1; *p; p++)
		if (*p == '/')
		{
			*p = 0;
			mkdir(tmp, 0755);
			*p = '/';
		}
	mkdir(tmp, 0755);
}

/* GIO's icon names for a type */
static int icon_names(const char *mime, char names[3][256])
{
	const char *v;
	int n = 0, i;

	if ((v = pair_find(icons, nicons, mime)))
		snprintf(names[n++], 256, "%s", v);
	snprintf(names[n], 256, "%s", mime);
	for (i = 0; names[n][i]; i++)
		if (names[n][i] == '/')
			names[n][i] = '-';
	n++;
	if ((v = pair_find(generic, ngeneric, mime)))
		snprintf(names[n++], 256, "%s", v);
	else
		snprintf(names[n++], 256, "%.*s-x-generic", (int)strcspn(mime, "/"), mime);
	return n;
}

/* Each theme in turn with all the names, as GTK does */
static int theme_find_names(char names[][256], int n, char *out, size_t outlen)
{
	int i, t;

	for (t = 0; t < nthemes; t++)
		for (i = 0; i < n; i++)
			if (theme_lookup(&themes[t], names[i], out, outlen))
				return 1;
	return 0;
}

static int theme_find(const char *mime, char *out, size_t outlen)
{
	char names[3][256];
	int n = icon_names(mime, names);

	return theme_find_names(names, n, out, outlen);
}

/* Remembers the answer for key, also when there is none (empty value) */
static void remember(const char *key, const char *value)
{
	if ((found = grow(found, nfound, sizeof(Pair))))
	{
		found[nfound].key = strdup(key);
		found[nfound].value = strdup(value);
		nfound++;
	}
}

/* The cached copy (*.info) of the theme file for key: the type, "name:"
   and icon names, or "file:" and a PNG file; file is the theme file or the
   PNG (0: none). Call with theme_lock held */
static int cached_icon(const char *key, const char *file, char *out, int outlen)
{
	char copy[PATH_MAX];

	out[0] = 0;
	if (file && cachedir[0])
	{
		/* <cache>/<theme path with '_' for '/'>.info */
		size_t used = strlen(cachedir);
		const char *p;

		make_dirs(cachedir);
		if (used + strlen(file) + 6 < sizeof(copy))
		{
			memcpy(copy, cachedir, used);
			copy[used++] = '/';
			for (p = file + 1; *p; p++)
				copy[used++] = (*p == '/') ? '_' : *p;
			memcpy(copy + used, ".info", 6);
			if (copy_file(file, copy))
				snprintf(out, outlen, "%s", copy);
		}
	}

	remember(key, out);
	return out[0] != 0;
}

/* The program that draws icons the search above does not find (an icon the
   theme has only as SVG): dopus-dialog --icon (Library/linux_dialog_helper.c),
   set by linux_mime.c; empty: none */
static char renderer[PATH_MAX];

void mimehost_set_renderer(const char *program)
{
	pthread_mutex_lock(&theme_lock);
	snprintf(renderer, sizeof(renderer), "%s", program ? program : "");
	pthread_mutex_unlock(&theme_lock);
}

/* Lets the renderer draw the first of names that the theme has into the
   cache (<cache>/render-<n>.info); the path in out. Call with theme_lock
   held */
static int render_icon(const char *const names[], int n, char *out, int outlen)
{
	static int count;
	char file[PATH_MAX], size[8], *argv[16];
	char **env;
	pid_t pid;
	int status, i, k = 0;
	pid_t waited;

	if (!renderer[0] || !cachedir[0] || access(renderer, X_OK) != 0 || n > 10)
		return 0;
	make_dirs(cachedir);
	if (snprintf(file, sizeof(file), "%s/render-%d-%ld.info", cachedir, ++count, (long)getpid()) >= (int)sizeof(file))
		return 0;
	snprintf(size, sizeof(size), "%d", ICON_SIZE);
	argv[k++] = renderer;
	argv[k++] = "--icon";
	argv[k++] = size;
	argv[k++] = file;
	for (i = 0; i < n; i++)
		argv[k++] = (char *)names[i];
	argv[k] = 0;
	if (!(env = hostenv_environ()))
		return 0;
	if (posix_spawn(&pid, renderer, 0, 0, argv, env) != 0)
	{
		hostenv_free(env);
		return 0;
	}
	hostenv_free(env);
	do
		waited = waitpid(pid, &status, 0);
	while (waited < 0 && errno == EINTR);
	if (waited < 0 || !WIFEXITED(status) || WEXITSTATUS(status) != 0 || access(file, R_OK) != 0)
		return 0;
	snprintf(out, outlen, "%s", file);
	return 1;
}

/* A cached answer for key: 1 and out set (empty for "none"), else 0 */
static int cached_answer(const char *key, char *out, int outlen)
{
	const char *hit;

	if (!(hit = pair_find(found, nfound, key)))
		return 0;
	snprintf(out, outlen, "%s", hit);
	return 1;
}

int mimehost_icon_file(const char *mime, char *out, int outlen)
{
	char file[PATH_MAX];
	int ok;

	pthread_once(&once, mime_init);
	out[0] = 0;
	pthread_mutex_lock(&theme_lock);
	check_theme();
	if (cached_answer(mime, out, outlen))
		ok = out[0] != 0;
	else if (theme_find(mime, file, sizeof(file)))
		ok = cached_icon(mime, file, out, outlen);
	else
	{
		char names[3][256];
		int n = icon_names(mime, names);
		const char *args[] = {names[0], names[1], names[2]};

		ok = render_icon(args, n, out, outlen);
		remember(mime, ok ? out : "");
	}
	pthread_mutex_unlock(&theme_lock);
	return ok;
}

int mimehost_named_icon_file(const char *const names[], int count, char *out, int outlen)
{
	char list[8][256], key[1024], file[PATH_MAX];
	int n, ok;

	if (count > 8)
		count = 8;
	snprintf(key, sizeof(key), "name:");
	for (n = 0; n < count; n++)
	{
		snprintf(list[n], sizeof(list[n]), "%s", names[n]);
		if (strlen(key) + strlen(names[n]) + 2 < sizeof(key))
		{
			strcat(key, names[n]);
			strcat(key, " ");
		}
	}
	pthread_once(&once, mime_init);
	out[0] = 0;
	pthread_mutex_lock(&theme_lock);
	check_theme();
	if (cached_answer(key, out, outlen))
		ok = out[0] != 0;
	else if (theme_find_names(list, count, file, sizeof(file)))
		ok = cached_icon(key, file, out, outlen);
	else
	{
		ok = render_icon(names, count, out, outlen);
		remember(key, ok ? out : "");
	}
	pthread_mutex_unlock(&theme_lock);
	return ok;
}

int mimehost_desktop_icon(const char *desktop, char *out, int outlen)
{
	char line[1024], value[1024] = "";
	int in_entry = 0, ok = 0;
	FILE *f;

	out[0] = 0;
	if (!(f = fopen(desktop, "r")))
		return 0;
	while (fgets(line, sizeof(line), f))
	{
		line[strcspn(line, "\r\n")] = 0;
		if (line[0] == '[')
			in_entry = !strcmp(line, "[Desktop Entry]");
		else if (in_entry && !strncmp(line, "Icon=", 5))
		{
			snprintf(value, sizeof(value), "%s", line + 5);
			break;
		}
	}
	fclose(f);
	if (!value[0])
		return 0;

	/* An image file, or an icon name of the theme */
	if (value[0] == '/')
	{
		char key[PATH_MAX + 8];
		size_t len = strlen(value);
		struct stat st;

		if (stat(value, &st) != 0 || !S_ISREG(st.st_mode) || access(value, R_OK) != 0)
			return 0;
		snprintf(key, sizeof(key), "file:%s", value);
		pthread_once(&once, mime_init);
		pthread_mutex_lock(&theme_lock);
		if (cached_answer(key, out, outlen))
			ok = out[0] != 0;
		else if (len >= 4 && !strcasecmp(value + len - 4, ".png"))
			ok = cached_icon(key, value, out, outlen);
		else
		{
			const char *args[] = {value};

			ok = render_icon(args, 1, out, outlen);
			if (ok)
				remember(key, out);
		}
		pthread_mutex_unlock(&theme_lock);
		return ok;
	}
	{
		const char *names[] = {value};

		return mimehost_named_icon_file(names, 1, out, outlen);
	}
}

const char *mimehost_theme_file_for(const char *mime, char *out, int outlen)
{
	int ok;

	pthread_once(&once, mime_init);
	pthread_mutex_lock(&theme_lock);
	check_theme();
	ok = theme_find(mime, out, outlen);
	pthread_mutex_unlock(&theme_lock);
	return ok ? out : 0;
}

int mimehost_theme_changed(void)
{
	int changed;

	pthread_once(&once, mime_init);
	pthread_mutex_lock(&theme_lock);
	check_theme();
	changed = theme_refresh_pending;
	theme_refresh_pending = 0;
	pthread_mutex_unlock(&theme_lock);
	return changed;
}
