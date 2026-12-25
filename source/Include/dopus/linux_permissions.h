/* Directory Opus 5, Linux permission columns. AROS Public License 1.1. */
#ifndef DOPUS_LINUX_PERMISSIONS_H
#define DOPUS_LINUX_PERMISSIONS_H

static inline void linux_permissions(char access[10], unsigned int mode)
{
	for (int i = 0; i < 9; ++i)
		access[i] = mode & (0400 >> i) ? "rwx"[i % 3] : '-';
	if (mode & 04000)
		access[2] = mode & 0100 ? 's' : 'S';
	if (mode & 02000)
		access[5] = mode & 0010 ? 's' : 'S';
	if (mode & 01000)
		access[8] = mode & 0001 ? 't' : 'T';
	access[9] = 0;
}

// The mode of the nine letters linux_permissions() writes, -1 for others
static inline int linux_permissions_parse(const char *access)
{
	int mode = 0;
	for (int i = 0; i < 9; ++i)
	{
		char special = i < 6 ? 's' : 't';
		unsigned int bit = 0400 >> i;
		if (access[i] == "rwx"[i % 3])
			mode |= bit;
		else if (i % 3 == 2 && (access[i] | 0x20) == special)
			mode |= (04000 >> (i / 3)) | (access[i] == special ? bit : 0);
		else if (access[i] != '-')
			return -1;
	}
	return access[9] ? -1 : mode;
}

// A key of the editor of the nine letters, at *pos (0-9). Its triad (owner,
// group, other) takes r, w, x; s is the set-ID bit of the owner or the
// group, t the sticky bit. Space switches the letter at *pos, a digit 0-7
// sets the triad as in chmod and moves *pos to the next one. -1: the key
// changes nothing.
static inline int linux_permissions_key(char access[10], short *pos, unsigned char key)
{
	static const char letters[] = "rwx";
	int mode = linux_permissions_parse(access);
	int triad = (*pos < 9 ? *pos : 8) / 3, shift = 6 - 3 * triad;
	const char *letter;

	if (key == ' ' && *pos < 9)
		key = letters[*pos % 3];
	else if (key >= 'A' && key <= 'Z')
		key += 'a' - 'A';
	letter = key ? __builtin_strchr(letters, key) : 0;
	if (mode < 0)
		return -1;
	if ((unsigned char)(key - '0') < 8)
	{
		mode = (mode & ~(7 << shift)) | ((key - '0') << shift);
		*pos = 3 * triad + 3;
	}
	else if (letter)
		mode ^= (4 >> (letter - letters)) << shift;
	else if (key == 's' && triad < 2)
		mode ^= 04000 >> triad;
	else if (key == 't')
		mode ^= 01000;
	else
		return -1;
	linux_permissions(access, mode);
	return 0;
}

#ifdef DOPUS_AXRT
// AxRT records the mode after the 12-byte size record in host byte order.
// Older handlers supply only protection bits. Owner bits are active low.
	#define LINUX_MODE_RECORD 0x4d4f0000U

static inline UWORD linux_mode(ULONG prot, const struct FileInfoBlock *fib)
{
	ULONG value = 0;
	if (fib)
		__builtin_memcpy(&value, &fib->fib_Reserved[12], sizeof(value));
	if ((value & ~07777U) == LINUX_MODE_RECORD)
		return value & 07777;
	return (((~prot >> FIBB_EXECUTE) & 7) << 6) | (((prot >> FIBB_GRP_EXECUTE) & 7) << 3) |
		   ((prot >> FIBB_OTR_EXECUTE) & 7) | ((prot & FIBF_SCRIPT) ? 01000 : 0);
}

// The protection bits of the nine permissions of mode
static inline ULONG linux_protection(unsigned int mode)
{
	return (((~mode >> 6) & 7) << FIBB_EXECUTE) | (((mode >> 3) & 7) << FIBB_GRP_EXECUTE) |
		   ((mode & 7) << FIBB_OTR_EXECUTE);
}

// The record of linux_mode() in a FileInfoBlock that DOpus fills itself
static inline void linux_fib_set_mode(struct FileInfoBlock *fib, unsigned int mode)
{
	ULONG value = LINUX_MODE_RECORD | (mode & 07777);
	__builtin_memcpy(&fib->fib_Reserved[12], &value, sizeof(value));
}
#endif
#endif
