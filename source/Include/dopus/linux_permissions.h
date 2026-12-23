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

#ifdef DOPUS_AXRT
// AxRT records the mode after the 12-byte size record in host byte order.
// Older handlers supply only protection bits. Owner bits are active low.
static inline UWORD linux_mode(ULONG prot, const struct FileInfoBlock *fib)
{
	ULONG value = 0;
	if (fib)
		__builtin_memcpy(&value, &fib->fib_Reserved[12], sizeof(value));
	if ((value & ~07777U) == 0x4d4f0000)
		return value & 07777;
	return (((~prot >> FIBB_EXECUTE) & 7) << 6) | (((prot >> FIBB_GRP_EXECUTE) & 7) << 3) |
		   ((prot >> FIBB_OTR_EXECUTE) & 7) | ((prot & FIBF_SCRIPT) ? 01000 : 0);
}
#endif
#endif
