/* Exercise the disk format independently of the session reader. Use the
   installed Environment's list format when creating the four windows. */
#define _GNU_SOURCE
#include <arpa/inet.h>
#include <err.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

enum { LSTR_SIZE = 332, FLAGS_OFFSET = 312 };
static const struct
{
	unsigned x, flags, active, view;
	const char *first, *second;
} windows[] = {
	{20, 0, 0, 2, "full-dir", ""},				/* inactive DeviceList FULL */
	{230, 0x1002, 1, 0, "", "brief-dir"},		/* active DeviceList BRIEF */
	{440, 0, 0, 1, "plain-dir", ""},			/* old boolean DUAL format */
	{620, 0x80, 0, 0, "kept-dir", "unused-dir"} /* single icon lister */
};

static void chunk(FILE *f, const char tag[4], const void *data, size_t size)
{
	uint32_t n = htonl(size);
	if (fwrite(tag, 1, 4, f) != 4 || fwrite(&n, 4, 1, f) != 1 || (size && fwrite(data, 1, size, f) != size) ||
		((size & 1) && fputc(0, f) == EOF))
		err(1, "write chunk");
}

static char *directory(const char *root, const char *name)
{
	char *result;
	if (!*name)
		result = strdup("");
	else if (asprintf(&result, "ROOT:%s/%s/", root + 1, name) < 0)
		result = NULL;
	if (!result)
		err(1, "directory");
	return result;
}

static void make(const char *session, const char *root, const unsigned char *seed)
{
	FILE *file = fopen(session, "wb");
	if (!file)
		err(1, "%s", session);
	if (fwrite("FORM\0\0\0\0LSES", 1, 12, file) != 12)
		err(1, "FORM");
	for (size_t i = 0; i < sizeof(windows) / sizeof(*windows); ++i)
	{
		char *first = directory(root, windows[i].first), *second = directory(root, windows[i].second);
		size_t n = LSTR_SIZE + (*first ? strlen(first) + 1 : 0);
		unsigned char *lstr = calloc(1, n), *dual = calloc(1, strlen(second) + 3);
		if (!lstr || !dual)
			err(1, "records");
		memcpy(lstr, seed, LSTR_SIZE);
		uint16_t box[] = {htons(windows[i].x), htons(70), htons(620), htons(490)};
		uint32_t flags = htonl(windows[i].flags);
		memcpy(lstr, box, sizeof(box));
		memcpy(lstr + FLAGS_OFFSET, &flags, sizeof(flags));
		if (*first)
			strcpy((char *)lstr + LSTR_SIZE, first);
		chunk(file, "LSTR", lstr, n);
		dual[0] = windows[i].active;
		dual[1] = windows[i].view;
		strcpy((char *)dual + 2, second);
		chunk(file, "DUAL", dual, strlen(second) + 3);
		free(first);
		free(second);
		free(lstr);
		free(dual);
	}
	chunk(file, "DONE", NULL, 0);
	uint32_t size = htonl(ftell(file) - 8);
	if (fseek(file, 4, SEEK_SET) || fwrite(&size, 4, 1, file) != 1 || fclose(file))
		err(1, "finalize FORM");
}

static const char *last_component(char *s)
{
	size_t n = strlen(s);
	while (n && s[n - 1] == '/')
		s[--n] = 0;
	char *slash = strrchr(s, '/');
	return slash ? slash + 1 : n ? s : "-";
}

int main(int argc, char **argv)
{
	int creating = argc == 5 && !strcmp(argv[1], "make");
	if (!creating && !(argc == 3 && !strcmp(argv[1], "list")))
		return 2;
	FILE *file = fopen(argv[2], "rb");
	if (!file || fseek(file, 12, SEEK_SET))
		err(1, "%s", argv[2]);
	char tag[4];
	uint32_t be;
	int count = 0;
	while (fread(tag, 1, 4, file) == 4)
	{
		if (fread(&be, 4, 1, file) != 1 || ntohl(be) > 1024 * 1024)
			errx(1, "bad chunk");
		size_t n = ntohl(be);
		unsigned char *p = calloc(1, n + 1);
		if (!p || fread(p, 1, n, file) != n || ((n & 1) && fgetc(file) == EOF))
			errx(1, "short chunk");
		if (!memcmp(tag, "LSTR", 4) && n >= LSTR_SIZE)
		{
			if (creating)
			{
				if (n == LSTR_SIZE + 5 && !memcmp(p + LSTR_SIZE, "RAM:", 5))
				{
					make(argv[3], argv[4], p);
					count++;
				}
			}
			else
			{
				uint16_t x;
				uint32_t flags;
				memcpy(&x, p, sizeof(x));
				memcpy(&flags, p + FLAGS_OFFSET, sizeof(flags));
				if (count++)
					putchar('\n');
				printf("%u %u %s", ntohs(x), ntohl(flags) & 0x1a82, last_component((char *)p + LSTR_SIZE));
			}
		}
		else if (!creating && !memcmp(tag, "DUAL", 4) && n >= 3)
			printf(" %u %u %s", p[0], p[1], last_component((char *)p + 2));
		free(p);
	}
	fclose(file);
	if (!creating)
		putchar('\n');
	return creating ? count != 1 : !count;
}
