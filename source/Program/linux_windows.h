/* Directory Opus 5, AxRT. AROS Public License 1.1.
 * Launch and Preview recognise the same Windows executables. */
#ifndef DOPUS_LINUX_WINDOWS_H
#define DOPUS_LINUX_WINDOWS_H

#include <stdint.h>
#include <string.h>
#include <unistd.h>

typedef struct
{
	uint32_t offset;
	unsigned int sections, optional;
	int pe64;
} WindowsProgram;

/* Little-endian fields of a PE file */
static inline unsigned int pe_word(const unsigned char *p)
{
	return p[0] | (p[1] << 8);
}

static inline uint32_t pe_long(const unsigned char *p)
{
	return (uint32_t)pe_word(p) | ((uint32_t)pe_word(p + 2) << 16);
}

/* Is the file a Windows program: a PE image marked executable, not a DLL,
   for the GUI or console subsystem (no driver, EFI or DOS program)? */
static inline int pe_windows_program(int fd, WindowsProgram *program)
{
	/* "PE\0\0", the COFF header (20 bytes), then the optional header up to
	   its Subsystem field (offset 68, the same in PE32 and PE32+) */
	unsigned char dos[64], pe[4 + 20 + 70];
	unsigned int characteristics, optional, magic, subsystem;
	uint32_t offset;

	if (pread(fd, dos, sizeof(dos), 0) != (ssize_t)sizeof(dos) || dos[0] != 'M' || dos[1] != 'Z')
		return 0;
	offset = pe_long(dos + 0x3c);
	if (offset < sizeof(dos) || pread(fd, pe, sizeof(pe), (off_t)offset) != (ssize_t)sizeof(pe) ||
		memcmp(pe, "PE\0\0", 4))
		return 0;
	program->offset = offset;
	program->sections = pe_word(pe + 4 + 2);
	characteristics = pe_word(pe + 4 + 18);
	optional = pe_word(pe + 4 + 16);
	magic = pe_word(pe + 24);
	program->optional = optional;
	program->pe64 = magic == 0x20b;
	subsystem = pe_word(pe + 24 + 68);
	return (characteristics & 0x0002) && !(characteristics & 0x2000) && optional >= 70 &&
		   (magic == 0x10b || magic == 0x20b) && (subsystem == 2 || subsystem == 3);
}

#endif
