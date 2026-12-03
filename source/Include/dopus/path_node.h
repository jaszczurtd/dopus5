#ifndef DOPUS_PATH_NODE_H
#define DOPUS_PATH_NODE_H

#include <exec/nodes.h>
#include <dopus/path_size.h>

struct ListerWindow;

#ifndef __amigaos3__
	#pragma pack(2)
#endif

// Shared by DOpus and modules that pass a PathNode to the lister callbacks.
typedef struct _PathNode
{
	struct MinNode node;
	char path_buf[DOPUS_PATH_BUFFER(512)];
	char *path;
	struct ListerWindow *lister;
	short dual_side;
	ULONG flags;
} PathNode;

#ifndef __amigaos3__
	#pragma pack()
#endif

#endif
