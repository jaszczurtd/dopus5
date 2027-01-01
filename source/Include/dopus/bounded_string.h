#ifndef DOPUS_BOUNDED_STRING_H
#define DOPUS_BOUNDED_STRING_H

/* Strings in buffers of a known size: what does not fit is left out, and the
   result always ends with a NUL. */

static inline void bounded_append(char *dst, size_t size, const char *src)
{
	size_t pos = strlen(dst);

	while (pos + 1 < size && *src)
		dst[pos++] = *src++;
	dst[pos] = 0;
}

static inline void bounded_copy(char *dst, size_t size, const char *src)
{
	*dst = 0;
	bounded_append(dst, size, src);
}

#endif
