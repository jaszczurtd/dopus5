/* AxRuntime probe: the fonts a program gets from the font preferences of the
   runtime (ENV:Sys/font.prefs, read when it starts): the system default font
   (GfxBase->DefaultFont) and the font of the Workbench screen.
   FONTS_EXPECT=linux: the desktop fonts of axrt/linuxfonts.py. "Linux
   Monospace" is the system font, fixed width (every cell tf_XSize wide);
   "Linux Desktop" is the screen font, proportional, its tf_XSize near the
   mean width of its lower-case letters (the unit of the layouts of DOpus);
   both at the YSize the preferences name, glyphs 0-255 in ISO-8859-2 (0xA1
   is the wide capital A with ogonek, not the narrow inverted exclamation
   mark of ISO-8859-1), the capital H 0.6 to 0.85 em high for FONTS_EM (em in
   pixels, 13 for 10 points at 96 DPI; the fonts the tests give have their
   capitals about 0.72 em high). Otherwise neither font is one of them. */
#include <proto/exec.h>
#include <proto/dos.h>
#include <proto/graphics.h>
#include <proto/diskfont.h>
#include <proto/intuition.h>
#include <graphics/gfxbase.h>
#include <graphics/text.h>
#include <intuition/screens.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static int fails;

static void check(const char *what, int ok)
{
	printf("%s %s\n", ok ? "PASS" : "FAIL", what);
	if (!ok)
		fails++;
}

/* name and YSize of the FONT chunks of font.prefs, by fp_Type 0-2 */
static char pref_name[3][130];
static int pref_ysize[3];

static void read_prefs(void)
{
	static UBYTE buf[2048];
	BPTR fh = Open("ENV:Sys/font.prefs", MODE_OLDFILE);
	LONG len, i;

	if (!fh)
		return;
	len = Read(fh, buf, sizeof(buf));
	Close(fh);
	for (i = 12; i + 8 <= len;)
	{
		ULONG n = (buf[i + 4] << 24) | (buf[i + 5] << 16) | (buf[i + 6] << 8) | buf[i + 7];
		UBYTE *b = buf + i + 8;

		if (!memcmp(buf + i, "FONT", 4) && n == 156 && i + 8 + n <= (ULONG)len)
		{
			int type = (b[14] << 8) | b[15];

			if (type >= 0 && type < 3)
			{
				memcpy(pref_name[type], b + 28, 128);
				pref_ysize[type] = (b[24] << 8) | b[25];
			}
		}
		i += 8 + n + (n & 1);
	}
}

static LONG len_of(struct RastPort *rp, const char *s)
{
	return TextLength(rp, (STRPTR)s, strlen(s));
}

/* the rows a text inks, drawn into a bitmap of one plane (TextExtent()
   gives the cell of the font, not the ink) */
static LONG ink_rows(struct TextFont *tf, const char *s)
{
	struct BitMap *bm = AllocBitMap(64, 64, 1, BMF_CLEAR, NULL);
	struct RastPort rp;
	LONG x, y, top = -1, bottom = -1;

	if (!bm)
		return -1;
	InitRastPort(&rp);
	rp.BitMap = bm;
	SetFont(&rp, tf);
	SetAPen(&rp, 1);
	SetDrMd(&rp, JAM1);
	Move(&rp, 4, 4 + tf->tf_Baseline);
	Text(&rp, (STRPTR)s, strlen(s));
	for (y = 0; y < 64; y++)
		for (x = 0; x < 64; x++)
			if (ReadPixel(&rp, x, y) > 0)
			{
				if (top < 0)
					top = y;
				bottom = y;
				break;
			}
	FreeBitMap(bm);
	return top < 0 ? 0 : bottom - top + 1;
}

int main(void)
{
	const char *expect = getenv("FONTS_EXPECT");
	const char *em_var = getenv("FONTS_EM");
	int linux_fonts = expect && !strcmp(expect, "linux");
	int em = em_var ? atoi(em_var) : 13;
	struct TextFont *sys = GfxBase->DefaultFont, *scr_font = NULL;
	struct Screen *scr;
	char screen_name[130] = "";
	int screen_ysize = 0;
	char line[200];

	setvbuf(stdout, NULL, _IOLBF, 0);
	read_prefs();
	if ((scr = LockPubScreen(NULL)))
	{
		if (scr->Font && scr->Font->ta_Name)
		{
			strncpy(screen_name, (char *)scr->Font->ta_Name, sizeof(screen_name) - 1);
			screen_ysize = scr->Font->ta_YSize;
			scr_font = OpenDiskFont(scr->Font);
		}
		UnlockPubScreen(NULL, scr);
	}
	printf("system font %s/%d, screen font %s/%d; preferences: system %s/%d, screen %s/%d\n",
		   sys->tf_Message.mn_Node.ln_Name,
		   sys->tf_YSize,
		   screen_name,
		   screen_ysize,
		   pref_name[1],
		   pref_ysize[1],
		   pref_name[2],
		   pref_ysize[2]);

	if (!linux_fonts)
	{
		check("the system font is not Linux Monospace",
			  strcmp(sys->tf_Message.mn_Node.ln_Name, "Linux Monospace.font") != 0);
		check("the screen font is not Linux Desktop", strcmp(screen_name, "Linux Desktop.font") != 0);
	}
	else
	{
		struct RastPort rp;
		double mean;
		LONG w, h;

		check("the preferences name Linux Monospace and Linux Desktop",
			  !strcmp(pref_name[1], "Linux Monospace.font") && !strcmp(pref_name[2], "Linux Desktop.font"));
		check("the system font is Linux Monospace at the size of the preferences",
			  !strcmp(sys->tf_Message.mn_Node.ln_Name, "Linux Monospace.font") && sys->tf_YSize == pref_ysize[1]);
		InitRastPort(&rp);
		SetFont(&rp, sys);
		snprintf(line,
				 sizeof(line),
				 "Linux Monospace is fixed width, every cell %d pixels (M %ld, i %ld for 10)",
				 sys->tf_XSize,
				 (long)len_of(&rp, "MMMMMMMMMM"),
				 (long)len_of(&rp, "iiiiiiiiii"));
		check(line,
			  !(sys->tf_Flags & FPF_PROPORTIONAL) && len_of(&rp, "MMMMMMMMMM") == 10 * sys->tf_XSize &&
				  len_of(&rp, "iiiiiiiiii") == 10 * sys->tf_XSize);
		check("the screen font is Linux Desktop at the size of the preferences",
			  !strcmp(screen_name, "Linux Desktop.font") && screen_ysize == pref_ysize[2] && scr_font);
		if (scr_font)
		{
			SetFont(&rp, scr_font);
			mean = len_of(&rp, "abcdefghijklmnopqrstuvwxyz") / 26.0;
			snprintf(line,
					 sizeof(line),
					 "Linux Desktop is proportional, tf_XSize %d near the mean letter %.1f, wider than its space %ld",
					 scr_font->tf_XSize,
					 mean,
					 (long)len_of(&rp, " "));
			check(line,
				  (scr_font->tf_Flags & FPF_PROPORTIONAL) && scr_font->tf_XSize >= mean * 0.75 &&
					  scr_font->tf_XSize <= mean * 1.25 + 1 && len_of(&rp, " ") < scr_font->tf_XSize);
			w = len_of(&rp, "\xa1");
			snprintf(line,
					 sizeof(line),
					 "glyph 0xA1 is the capital A with ogonek (%ld pixels, A %ld)",
					 (long)w,
					 (long)len_of(&rp, "A"));
			check(line, w * 10 >= len_of(&rp, "A") * 8);
			h = ink_rows(scr_font, "H");
			snprintf(line, sizeof(line), "capital H %ld pixels high for em %d", (long)h, em);
			check(line, h * 100 >= em * 60 && h * 100 <= em * 85);
		}
	}
	if (scr_font)
		CloseFont(scr_font);
	printf("result: %s\n", fails ? "FAIL" : "PASS");
	return fails ? 1 : 0;
}
