#ifndef DOPUS_PATH_SIZE_H
#define DOPUS_PATH_SIZE_H

#ifdef DOPUS_AXRT
	// A Linux pathname (4096 bytes including the terminator), with ROOT: in
	// place of its initial slash. Keep the on-disk configuration fields separate.
	#define DOPUS_PATH_SIZE 4100
#else
	#define DOPUS_PATH_SIZE 256
#endif

#define DOPUS_PATH_BUFFER(size) ((size) > DOPUS_PATH_SIZE ? (size) : DOPUS_PATH_SIZE)

#endif
