/*

Directory Opus 5
Original APL release version 5.82
Copyright 1993-2012 Jonathan Potter & GP Software

This program is free software; you can redistribute it and/or
modify it under the terms of the AROS Public License version 1.1.

This program is distributed in the hope that it will be useful,
but WITHOUT ANY WARRANTY; without even the implied warranty of
MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
AROS Public License for more details.

The release of Directory Opus 5 under the GPL in NO WAY affects
the existing commercial status of Directory Opus for Windows.

For more information on Directory Opus for Windows please see:

				 http://www.gpsoft.com.au

*/

#define ID_POSI MAKE_ID('P', 'O', 'S', 'I')
#define ID_LOUT MAKE_ID('L', 'O', 'U', 'T')
#define ID_ICON MAKE_ID('I', 'C', 'O', 'N')
#ifdef DOPUS_AXRT
	// Desktop position of a volume icon (leftout_record, see PositionDiskStore())
	#define ID_DPOS MAKE_ID('D', 'P', 'O', 'S')
#endif

#ifndef __amigaos3__
	#pragma pack(2)
#endif

typedef struct
{
	struct Node node;

	short x;
	short y;
	ULONG flags;
	char label[40];
	char name[1];
} startmenu_record;

typedef struct
{
	struct Node node;

	short icon_x;
	short icon_y;
	ULONG flags;
	char icon_label[32];
	char name[1];
} leftout_record;

#define LEFTOUTF_NO_POSITION (1 << 0)

typedef struct position_record
{
	struct Node node;

	short icon_x;  // Position of icon
	short icon_y;  // Position of icon

	struct IBox text_dims;	// Window position in text mode
	struct IBox icon_dims;	// Window position in icon mode

	ListFormatStorage format;  // Format of lister

	UWORD code;	 // Hotkey
	UWORD qual;
	UWORD qual_mask;
	UWORD qual_same;

	ULONG flags;  // Flags

	char pad;
	char name[1];  // Full pathname
} position_rec;

#ifndef __amigaos3__
	#pragma pack()
#endif

#define PTYPE_POSITION 1
#define PTYPE_LEFTOUT 2
#define PTYPE_APPICON 3
#define PTYPE_STARTMENU 4
#ifdef DOPUS_AXRT
	#define PTYPE_DISKPOS 5
#endif
#define PTYPE_STORED 6	// A position_rec in memory only: what is stored for a record of POSITIONF_SESSION

// The names of directories differ in case on Linux
#ifdef DOPUS_AXRT
	#define FIND_POSITION_NAME(list, name) FindName(list, name)
	#define SAME_POSITION_NAME(a, b) (strcmp(a, b) == 0)
#else
	#define FIND_POSITION_NAME(list, name) FindNameI(list, name)
	#define SAME_POSITION_NAME(a, b) (stricmp(a, b) == 0)
#endif

#define LISTERMODE_ICON 1
#define LISTERMODE_SHOW_ALL 2
#define LISTERMODE_ICON_ACTION 4
#define LISTERMODE_DUAL 8

#define POSITIONF_USER (1 << 16)		 // User-edited position
#define POSITIONF_NEW (1 << 17)			 // New creation
#define POSITIONF_OPEN_NEW (1 << 18)	 // Open new lister
#define POSITIONF_FORMAT (1 << 19)		 // Valid path format
#define POSITIONF_ICON (1 << 20)		 // Open in icon mode
#define POSITIONF_SHOW_ALL (1 << 21)	 // Show All
#define POSITIONF_ICON_ACTION (1 << 22)	 // Icon action mode
#define POSITIONF_TEMP (1 << 23)		 // Temporary entry only
#define POSITIONF_POSITION (1 << 24)	 // Has position info
#define POSITIONF_NEW_FLAG (1 << 25)
#define POSITIONF_DUAL (1 << 26)  // Open as dual lister (name mode)

#define POSITIONF_VIEW (POSITIONF_ICON | POSITIONF_ICON_ACTION | POSITIONF_SHOW_ALL | POSITIONF_DUAL)

// In memory only: the session has changed this part of the record (PTYPE_STORED)
#define POSITIONF_SESSION_PLACE (1 << 28)  // POSITIONF_POSITION, text_dims and icon_dims
#define POSITIONF_SESSION_VIEW (1 << 29)   // POSITIONF_VIEW
#define POSITIONF_SESSION (POSITIONF_SESSION_PLACE | POSITIONF_SESSION_VIEW)

void GetPositions(struct ListLock *list, APTR memory, char *name);
position_rec *GetListerPosition(char *,
								char *,
								struct DiskObject *,
								struct IBox *,
								short *,
								ListFormat *,
								struct Window *,
								struct ListerWindow *,
								unsigned long);
struct DiskObject *GetListSnapshotIcon(char *);
BOOL HaveListerPosition(char *);
position_rec *PositionUpdate(struct ListerWindow *, short);
leftout_record *PositionAppIcon(const char *);
void PositionWindowBox(struct ListerWindow *, struct IBox *);
BOOL PositionAutoBuffer(struct ListerWindow *);
void PositionAutoSave(struct ListerWindow *);
void PositionAutoLeave(struct ListerWindow *);
void PositionAutoRebase(struct ListerWindow *);
void PositionAutoClose(struct ListerWindow *);
void PositionAutoOpen(struct ListerWindow *);
void PositionAutoResize(struct ListerWindow *, short, short);
void PositionAutoResized(struct ListerWindow *);
void PositionAutoIconMode(struct ListerWindow *, short, short);
void CopyPositions(struct ListLock *, struct List *, APTR);
void FreePositions(struct List *);
void SavePositions(struct List *, char *);
void PositionRemove(struct ListerWindow *, BOOL);
#ifdef DOPUS_AXRT
BOOL PositionDiskFind(const char *name, short *x, short *y);
BOOL PositionDiskStore(const char *name, short x, short y);
struct _BackdropObject;
// The view (LISTERMODE_*) of a lister opened from an icon of the desktop:
// the one saved for its directory, else the one of the environment
short PositionDesktopMode(struct _BackdropObject *object, position_rec *pos, short mode, struct IBox *position);
// Save Layout: every open lister saves its view and its place for its
// directory, as Snapshot of the lister does
void PositionSaveListers(void);
#endif

#define GLPF_USE_MODE (1 << 0)	// Mode supplied

#define POSUPF_SAVE (1 << 0)
#define POSUPF_FORMAT (1 << 1)
#define POSUPF_DEFAULT (1 << 2)
#define POSUPF_FAIL (1 << 3)
