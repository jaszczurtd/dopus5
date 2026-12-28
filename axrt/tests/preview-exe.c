/* A Windows program without code. Its main icon has a 32-bit bitmap and,
   in the PE32+ file, a bigger PNG. No executable from outside the tests. */
#include <gdk-pixbuf/gdk-pixbuf.h>
#include <stdio.h>
#include <unistd.h>

static void word(unsigned char *p, unsigned value)
{
	p[0] = value;
	p[1] = value >> 8;
}

static void number(unsigned char *p, unsigned value)
{
	word(p, value);
	word(p + 2, value >> 16);
}

static void child(unsigned char *dir, int index, unsigned id, unsigned offset)
{
	word(dir + 14, index + 1);
	number(dir + 16 + 8 * index, id);
	number(dir + 20 + 8 * index, offset);
}

static void resource(unsigned char *root, unsigned at, unsigned offset, unsigned size)
{
	child(root + at, 0, 0x409, at + 24);
	number(root + at + 24, 0x2020 + offset);
	number(root + at + 28, size);
}

static void icon(unsigned char *entry, int width, unsigned size, int id)
{
	entry[0] = entry[1] = width;
	word(entry + 4, 1);
	word(entry + 6, 32);
	number(entry + 8, size);
	word(entry + 12, id);
}

static int pictures(unsigned char *root, int large)
{
	unsigned char *bitmap = root + 320, *group = root + 256;
	unsigned size = 40 + 32 * 32 * 4 + 32 * 4;
	child(root, 0, 3, 0x80000020);
	child(root, 1, 14, 0x80000040);
	child(root + 32, 0, 7, 0x80000060);
	child(root + 64, 0, 100, 0x80000088);
	resource(root, 96, 320, size);
	resource(root, 136, 256, large ? 34 : 20);
	word(group + 2, 1);
	word(group + 4, large ? 2 : 1);
	icon(group + 6, 32, size, 7);
	number(bitmap, 40);
	number(bitmap + 4, 32);
	number(bitmap + 8, 64);
	word(bitmap + 12, 1);
	word(bitmap + 14, 32);
	for (int i = 0; i < 32 * 32; ++i)
		number(bitmap + 40 + 4 * i, 0xff20c820);
	if (!large)
		return 1;

	g_autoptr(GdkPixbuf) png = gdk_pixbuf_new(GDK_COLORSPACE_RGB, TRUE, 8, 256, 256);
	g_autofree char *data = NULL;
	gsize length;
	gdk_pixbuf_fill(png, 0xec3080ff);
	if (!gdk_pixbuf_save_to_buffer(png, &data, &length, "png", NULL, NULL) || length > 3072)
		return 0;
	child(root + 32, 1, 9, 0x800000b0);
	resource(root, 176, 4800, length);
	icon(group + 20, 256, length, 9);
	memcpy(root + 4800, data, length);
	return 1;
}

int main(int argc, char **argv)
{
	if (argc != 3)
		return 1;
	int large = !strcmp(argv[2], "png");
	unsigned char exe[512 + 8192] = {'M', 'Z'};
	unsigned char *coff = exe + 68, *opt = coff + 20;
	unsigned char *dirs = opt + (large ? 112 : 96), *section = dirs + 128;
	exe[60] = 64;
	memcpy(exe + 64, "PE", 2);
	word(coff, large ? 0x8664 : 0x14c);
	word(coff + 2, 1);
	word(coff + 16, section - opt);
	word(coff + 18, !strcmp(argv[2], "dll") ? 0x2022 : 0x22);
	word(opt, large ? 0x20b : 0x10b);
	word(opt + 68, 2);
	number(dirs - 4, 16);
	number(dirs + 16, 0x2020);
	number(dirs + 20, 8160);
	memcpy(section, ".rsrc", 5);
	number(section + 8, 8192);
	number(section + 12, 0x2000);
	number(section + 16, 8192);
	number(section + 20, 512);
	if (!pictures(exe + 544, large))
		return 1;
	FILE *f = fopen(argv[1], "wb");
	return !f || fwrite(exe, 1, sizeof(exe), f) != sizeof(exe) || fclose(f) || truncate(argv[1], 230 * 1024 * 1024);
}
