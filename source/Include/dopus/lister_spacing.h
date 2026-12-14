#ifndef DOPUS_LISTER_SPACING_H
#define DOPUS_LISTER_SPACING_H

/* Linux: two pixels between the rows of a text lister by default; the Amiga
   platforms keep their rows as tall as the font unless the user adds some */
#ifdef DOPUS_AXRT
	#define LISTER_SPACING_DEFAULT 2
#else
	#define LISTER_SPACING_DEFAULT 0
#endif
#define LISTER_SPACING_MAX 12

/* The environment stores pixels + 1. Older files leave the byte at zero. */
static inline unsigned int lister_spacing_pixels(unsigned int stored)
{
	return stored && stored <= LISTER_SPACING_MAX + 1 ? stored - 1 : LISTER_SPACING_DEFAULT;
}

#define LISTER_ICON_SPACING_MAX 24

static inline unsigned int lister_icon_spacing_pixels(unsigned int stored)
{
	return stored && stored <= LISTER_ICON_SPACING_MAX + 1 ? stored - 1 : 6;
}

/* Linux: opacity of hidden files and folders in percent, stored + 1 */
#define LISTER_HIDDEN_OPACITY_DEFAULT 30

static inline unsigned int lister_hidden_opacity(unsigned int stored)
{
	return stored && stored <= 101 ? stored - 1 : LISTER_HIDDEN_OPACITY_DEFAULT;
}

#endif
