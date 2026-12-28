/* Directory Opus 5, AxRT selection previews. AROS Public License 1.1.
 * Read the main icon from the resources of a Windows executable. The
 * installer payload can be much larger than the preview process itself. */
#include "linux_preview_icon.h"
#include "../Program/linux_windows.h"

enum {
	RT_ICON = 3,
	RT_GROUP_ICON = 14,
	SECTION_BYTES = 40,
	ENTRY_BYTES = 14, /* GRPICONDIRENTRY */
	ICON_LIMIT = 1024 * 1024,
};

typedef struct
{
	int fd;
	off_t start;
	uint32_t rva, size;
} Resources;

/* Directory entries count from the resource root. Image data addresses
 * count from the image base, so retain the RVA of that root too. */
static gboolean find_resources(const WindowsProgram *pe, Resources *r)
{
	off_t opt = (off_t)pe->offset + 24;
	unsigned int directories = pe->pe64 ? 112 : 96;
	unsigned char head[4 + 3 * 8];
	if (!pe->sections || pe->sections > 96 || pe->optional < directories + 24 ||
		pread(r->fd, head, sizeof(head), opt + directories - 4) != sizeof(head) || pe_long(head) < 3)
		return FALSE;

	r->rva = pe_long(head + 20);
	r->size = pe_long(head + 24);
	size_t bytes = pe->sections * SECTION_BYTES;
	g_autofree unsigned char *table = g_malloc(bytes);
	if (!r->rva || !r->size || pread(r->fd, table, bytes, opt + pe->optional) != (ssize_t)bytes)
		return FALSE;
	for (unsigned int i = 0; i < pe->sections; ++i)
	{
		const unsigned char *section = table + i * SECTION_BYTES;
		uint32_t address = pe_long(section + 12), raw = pe_long(section + 16);
		if (r->rva < address || r->rva - address >= raw)
			continue;
		uint32_t offset = r->rva - address;
		r->start = (off_t)pe_long(section + 20) + offset;
		r->size = MIN(r->size, raw - offset);
		return TRUE;
	}
	return FALSE;
}

static gboolean read_resource(const Resources *r, uint32_t offset, void *data, size_t length)
{
	return offset <= r->size && length <= r->size - offset &&
		   pread(r->fd, data, length, r->start + offset) == (ssize_t)length;
}

/* Follow one level only. A negative id selects the first entry, including
 * a named group or a language variant. */
static gboolean child(const Resources *r, uint32_t *position, int id, gboolean directory)
{
	unsigned char head[16];
	if (!read_resource(r, *position, head, sizeof(head)))
		return FALSE;
	unsigned int count = pe_word(head + 12) + pe_word(head + 14);
	if (!count)
		return FALSE;
	if (id < 0)
		count = 1;
	g_autofree unsigned char *entries = g_malloc(count * 8);
	if (!read_resource(r, *position + sizeof(head), entries, count * 8))
		return FALSE;
	for (unsigned int i = 0; i < count; ++i)
	{
		const unsigned char *entry = entries + 8 * i;
		if (id >= 0 && pe_long(entry) != (uint32_t)id)
			continue;
		uint32_t offset = pe_long(entry + 4);
		*position = offset & 0x7fffffff;
		return (offset >> 31) == (unsigned int)directory;
	}
	return FALSE;
}

static unsigned char *resource_data(const Resources *r, uint32_t type, int id, unsigned int limit, uint32_t *size)
{
	unsigned char leaf[16];
	if (!child(r, &type, id, TRUE) || !child(r, &type, -1, FALSE) || !read_resource(r, type, leaf, sizeof(leaf)))
		return NULL;
	uint32_t address = pe_long(leaf);
	*size = pe_long(leaf + 4);
	if (address < r->rva || !*size || *size > limit)
		return NULL;
	g_autofree unsigned char *data = g_malloc(*size);
	if (!read_resource(r, address - r->rva, data, *size))
		return NULL;
	return g_steal_pointer(&data);
}

/* Zero in either dimension means 256 pixels. Prefer the larger variant,
 * then the greater colour depth at the same size. */
static int icon_score(const unsigned char *entry)
{
	int edge = MIN(entry[0] ? entry[0] : 256, entry[1] ? entry[1] : 256);
	return edge * 65536 + pe_word(entry + 6);
}

static int compare_icons(const void *a, const void *b)
{
	return icon_score(b) - icon_score(a);
}

/* New icons carry a PNG. For a DIB put the ICO header back, replacing
 * the resource id by the file offset of the bitmap. */
static GdkPixbuf *decode_icon(const unsigned char *entry, const unsigned char *data, uint32_t size)
{
	gboolean png = size >= 24 && !memcmp(data, "\x89PNG\r\n\x1a\n", 8);
	unsigned char header[22] = {0, 0, 1, 0, 1, 0};
	if (png)
	{
		if (GUINT32_FROM_BE(pe_long(data + 16)) > 256 || GUINT32_FROM_BE(pe_long(data + 20)) > 256)
			return NULL;
	}
	else
	{
		if (size < 40 || pe_long(data) < 40 || pe_long(data + 4) > 256 || pe_long(data + 8) > 512)
			return NULL;
		memcpy(header + 6, entry, 12);
		header[18] = sizeof(header);
	}
	g_autoptr(GdkPixbufLoader) loader = gdk_pixbuf_loader_new_with_type(png ? "png" : "ico", NULL);
	if (!loader)
		return NULL;
	gboolean ok = (png || gdk_pixbuf_loader_write(loader, header, sizeof(header), NULL)) &&
				  gdk_pixbuf_loader_write(loader, data, size, NULL);
	if (!gdk_pixbuf_loader_close(loader, NULL) || !ok)
		return NULL;
	GdkPixbuf *image = gdk_pixbuf_loader_get_pixbuf(loader);
	return image ? g_object_ref(image) : NULL;
}

static GdkPixbuf *group_icon(const Resources *r, uint32_t group, uint32_t icons)
{
	uint32_t size;
	g_autofree unsigned char *data = resource_data(r, group, -1, 6 + 256 * ENTRY_BYTES, &size);
	if (!data || size < 6 || pe_word(data) || pe_word(data + 2) != 1)
		return NULL;
	unsigned int count = pe_word(data + 4);
	if (count > (size - 6) / ENTRY_BYTES)
		return NULL;
	qsort(data + 6, count, ENTRY_BYTES, compare_icons);
	/* Bound the number of failed reads on a damaged file on a share. */
	for (unsigned int i = 0; i < MIN(count, 8); ++i)
	{
		const unsigned char *entry = data + 6 + ENTRY_BYTES * i;
		g_autofree unsigned char *icon = resource_data(r, icons, pe_word(entry + 12), ICON_LIMIT, &size);
		if (icon && size == pe_long(entry + 8))
		{
			GdkPixbuf *image = decode_icon(entry, icon, size);
			if (image)
				return image;
		}
	}
	return NULL;
}

GdkPixbuf *preview_windows_icon(int fd)
{
	WindowsProgram pe;
	Resources resources = {.fd = fd};
	uint32_t group = 0, icons = 0;
	if (!pe_windows_program(fd, &pe))
		return NULL;
	if (!find_resources(&pe, &resources) || !child(&resources, &group, RT_GROUP_ICON, TRUE) ||
		!child(&resources, &icons, RT_ICON, TRUE))
		return NULL;
	return group_icon(&resources, group, icons);
}
