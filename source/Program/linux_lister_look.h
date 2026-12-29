/* Directory Opus 5, AxRT (Linux) port. */
#ifndef DOPUS_LINUX_LISTER_LOOK_H
#define DOPUS_LINUX_LISTER_LOOK_H

/* The look GTK of a lister that DOpus draws itself: the list, the mouse, the
   keys and the selection are those of every other lister, only colours and
   spacing follow the GTK theme, whatever Environment says about them. The
   colours come with the skin of the look GTK (LISTER_THEME_COLOURS_KEY of
   linux_scrollbar_theme.h); without them, and in the looks Amiga and Mixed,
   everything here is neutral: the pens are those of the screen and each
   extra space is 0. */

/* Main process: before the listers and toolbars of an opened display and for
   a new theme (does nothing when it has the colours already); before the
   screen closes */
void lister_look_open(void);
void lister_look_close(void);

/* Do the listers DOpus draws have the look GTK now? */
BOOL lister_look_drawn(void);
/* Also those a window of GTK widgets shows otherwise (linux_lister_view.c):
   with DOPUS_GTK_LISTER=opus */
BOOL lister_look_replaces_view(void);
/* A new theme (LISTER_NEW_SKIN), called by the process of the lister */
void lister_look_changed(Lister *lister);

/* The pens of the parts of a lister that are not its list */
struct DrawInfo *lister_look_info(void);
/* The pen of the borders of an active window */
short lister_look_frame_pen(void);
/* The pen of a colour element of a lister (ENVCOL_*), -1 for the
   configured one */
short lister_look_list_pen(short col, short num);
/* The colours of the path field: the tag when DOpus draws the look, else
   TAG_IGNORE, and its pens for STRINGA_Pens */
Tag lister_look_tag(Tag tag);
ULONG lister_look_path_pens(void);
/* A colour of the preview panel (0xffRRGGBB) */
typedef enum {
	LOOK_BASE,
	LOOK_TEXT,
	LOOK_SELECTED,
	LOOK_SELECTED_TEXT,
	LOOK_WINDOW,
	LOOK_WINDOW_TEXT,
	LOOK_BORDER,
	LOOK_HEADER,
	LOOK_BUTTON,
	LOOK_TIP,
	LOOK_TIP_TEXT,
	LOOK_THEME_COLOURS,
	LOOK_LABEL = LOOK_THEME_COLOURS,
	LOOK_STRIPE,
	LOOK_SOURCE,
	LOOK_DEST,
	LOOK_BADGE_TEXT,
	LOOK_COLOURS
} LookColour;
ULONG lister_look_rgb(LookColour colour, ULONG standard);

/* An icon view: the pens of a label, for JAM2 (of a selected one for its
   inverse), and the pen of the background without a picture, 0 for the
   usual one */
BOOL lister_look_label(struct _BackdropInfo *info, BOOL selected, UBYTE *fpen, UBYTE *bpen);
short lister_look_backfill(const struct _BackdropInfo *info);

/* Extra spaces in pixels */
short lister_look_bar_space(void);	 /* above and below the text of the status bar and the field titles */
short lister_look_tools_space(void); /* above and below the toolbar */
short lister_look_cell_space(void);	 /* before the text of each column of the list */
short lister_look_path_space(void);	 /* around the text of the path field */
short lister_look_path_margin(void); /* around the path field */
/* Instead of the spaces of Environment */
short lister_look_row_space(short spacing);	 /* between the rows */
short lister_look_icon_space(short spacing); /* between an icon and its name */
/* The side of an icon in rows of this height */
short lister_look_icon_size(short row_height);

/* Places the buttons of the status bar */
void lister_look_place_status(Lister *lister);
/* The parts that look different; each returns FALSE when DOpus draws them
   as usual */
BOOL lister_look_show_bars(Lister *lister);
BOOL lister_look_clear_list(Lister *lister);
BOOL lister_look_show_status(Lister *lister);
BOOL lister_look_show_tools(struct RastPort *rp, short left, short right, short top, short height);
/* Bold field titles on their own background; the caller ends the bold */
void lister_look_begin_titles(struct RastPort *rp);
void lister_look_clear_title(struct RastPort *rp, short left, short top, short right, short bottom);
BOOL lister_look_sort_arrow(struct RastPort *rp, const struct Rectangle *title, BOOL reverse);
/* The frame of a path field and its background in <room> */
void lister_look_show_path(Lister *lister, const struct Rectangle *room);

#endif
