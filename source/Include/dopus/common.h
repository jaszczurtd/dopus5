/* AmigaOS includes & definitions */

#ifndef DOPUS_COMMON_H
#define DOPUS_COMMON_H

// Temporary defines
#undef __chip
#define __chip
// End Temporary defines

#define __ARGS(x) x
#define DOPUS_WIN_NAME "dOpUs5.win"
#define DOPUS_FILETYPE_LOCK_NAME "FILETYPE LOCK"
#define DOPUS_LIVE_SEMAPHORE "DOpus Live Processes"

#ifdef __amigaos4__
	#include <amiga_compiler.h>
#endif
#include <SDI/SDI_compiler.h>
#include <SDI/SDI_lib.h>
#include <SDI/SDI_stdarg.h>

#ifdef __amigaos4__
	#undef DEPRECATED
	#define DEPRECATED
#endif

#include <stdlib.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <ctype.h>
#include <stddef.h>

#if defined(DOPUS_AXRT)
	// Linux: names of up to 255 bytes; the size of a name field, with its 0
	#define MAX_FILENAME_LEN 256
#elif defined(__amigaos4__)
	#define MAX_FILENAME_LEN 255
#else
#define MAX_FILENAME_LEN	107
#endif

#include <proto/exec.h>

#ifdef DOPUS_AXRT
	/* Tasks run in parallel on AxRT. Port owners walk mp_MsgList under Forbid()
	   (IPC_ListQuit(), the filetype sniffer, window message stripping), and
	   Forbid() is a real lock there, so senders to those ports take it too. */
	#define DOPUS_PUTMSG(port, msg) \
		do                          \
		{                           \
			Forbid();               \
			PutMsg((port), (msg));  \
			Permit();               \
		} while (0)
#else
	#define DOPUS_PUTMSG(port, msg) PutMsg((port), (msg))
#endif

#ifdef DOPUS_AXRT
	/* Flags and counters that several processes change must not lose updates
	   when the processes run on different cores. Window and gadget Flags are
	   shared with Intuition's input handler, which runs gadget classes and
	   changes them too: DOpus changes them only through DOPUS_ATOMIC_* and
	   reads them through DOPUS_ATOMIC_LOAD. */
	#define DOPUS_ATOMIC_OR(var, bits) __atomic_or_fetch(&(var), (bits), __ATOMIC_SEQ_CST)
	#define DOPUS_ATOMIC_AND(var, bits) __atomic_and_fetch(&(var), (bits), __ATOMIC_SEQ_CST)
	#define DOPUS_ATOMIC_XOR(var, bits) __atomic_xor_fetch(&(var), (bits), __ATOMIC_SEQ_CST)
	#define DOPUS_ATOMIC_ADD(var, n) __atomic_add_fetch(&(var), (n), __ATOMIC_SEQ_CST)
	/* Clears bits and returns which of them were set */
	#define DOPUS_ATOMIC_TEST_CLEAR(var, bits) (__atomic_fetch_and(&(var), ~(bits), __ATOMIC_SEQ_CST) & (bits))
	/* Reads a value that another process may change at the same time */
	#define DOPUS_ATOMIC_LOAD(var) __atomic_load_n(&(var), __ATOMIC_SEQ_CST)
	/* Stores a value that another process may read at the same time */
	#define DOPUS_ATOMIC_STORE(var, value) __atomic_store_n(&(var), (value), __ATOMIC_SEQ_CST)
	/* A field that several processes read and change: every access, also a
	   plain read or |=, is atomic. The field must be naturally aligned. */
	#define DOPUS_SHARED _Atomic
	/* Replaces the bits of var under mask with those of value */
	#define DOPUS_ATOMIC_MERGE(var, mask, value)                                                          \
		({                                                                                                \
			__typeof__(var) _dopus_cur = __atomic_load_n(&(var), __ATOMIC_SEQ_CST);                       \
			__typeof__(var) _dopus_mask = (mask), _dopus_val = (value);                                   \
			while (!__atomic_compare_exchange_n(&(var),                                                   \
												&_dopus_cur,                                              \
												(_dopus_cur & ~_dopus_mask) | (_dopus_val & _dopus_mask), \
												0,                                                        \
												__ATOMIC_SEQ_CST,                                         \
												__ATOMIC_SEQ_CST))                                        \
				;                                                                                         \
                                                                                                          \
		})
	/* Undoes a temporary change of a window's Flags: puts back only the bits
	   that were changed, so that changes Intuition made meanwhile stay */
	#define DOPUS_WINDOW_RESTORE_FLAGS(window, old, bits) DOPUS_ATOMIC_MERGE((window)->Flags, bits, old)
	/* Clears a pointer only while it still points at old */
	#define DOPUS_ATOMIC_CLEAR_IF(var, old)                                                            \
		({                                                                                             \
			__typeof__(var) _dopus_old = (old);                                                        \
			__atomic_compare_exchange_n(&(var), &_dopus_old, (__typeof__(var))0, 0, __ATOMIC_SEQ_CST, \
										__ATOMIC_SEQ_CST);                                             \
		})
#else
	#define DOPUS_ATOMIC_OR(var, bits) ((var) |= (bits))
	#define DOPUS_ATOMIC_AND(var, bits) ((var) &= (bits))
	#define DOPUS_ATOMIC_XOR(var, bits) ((var) ^= (bits))
	#define DOPUS_ATOMIC_ADD(var, n) ((var) += (n))
	#define DOPUS_ATOMIC_LOAD(var) (var)
	#define DOPUS_ATOMIC_STORE(var, value) ((var) = (value))
	#define DOPUS_SHARED
	#define DOPUS_ATOMIC_MERGE(var, mask, value) ((var) = ((var) & ~(mask)) | ((value) & (mask)))
	#define DOPUS_WINDOW_RESTORE_FLAGS(window, old, bits) ((window)->Flags = (old))
	#define DOPUS_ATOMIC_TEST_CLEAR(var, bits) \
		({                                     \
			__typeof__(var) _dopus_old = (var); \
			(var) &= ~(bits);                   \
			_dopus_old & (bits);                \
		})
	#define DOPUS_ATOMIC_CLEAR_IF(var, old) \
		do                                  \
		{                                   \
			if ((var) == (old))             \
				(var) = 0;                  \
		} while (0)
#endif

#ifndef IsMinListEmpty
	#define IsMinListEmpty(x) (((x)->mlh_TailPred) == (struct MinNode *)(x))
#endif

#ifdef DOPUS_AXRT
	/* Changes to a layer's DamageList. Intuition and layers make theirs under
	   LockLayer(); Forbid() keeps them out only on a single CPU. Never held
	   across BeginRefresh(), which takes LockLayerInfo() before the layer. */
	#define DOPUS_DAMAGE_LOCK(layer) LockLayer(0, (layer))
	#define DOPUS_DAMAGE_UNLOCK(layer) UnlockLayer(layer)
#else
	#define DOPUS_DAMAGE_LOCK(layer) ((void)0)
	#define DOPUS_DAMAGE_UNLOCK(layer) ((void)0)
#endif
#include <proto/dos.h>
#include <proto/locale.h>
#include <proto/graphics.h>
#include <proto/intuition.h>
#include <proto/wb.h>
#include <proto/icon.h>
#include <proto/iffparse.h>
#include <proto/locale.h>
#include <proto/commodities.h>
#include <proto/asl.h>
#include <proto/gadtools.h>
#include <proto/console.h>
#include <proto/timer.h>
#include <proto/diskfont.h>
#include <proto/input.h>
#include <proto/datatypes.h>
#include <proto/layers.h>
#include <proto/rexxsyslib.h>
#include <proto/Picasso96.h>
/* cybergraphics.library kept as a fallback for systems without Picasso96;
 * 24-bit ILBM write path in read_ilbm.c uses it when P96Base is NULL.
 * MorphOS / AROS need the cybergraphx header explicitly for RECTFMT_*
 * constants; on OS3 / OS4 the proto header pulls them in. */
#if defined(__MORPHOS__) || defined(__AROS__)
	#include <cybergraphx/cybergraphics.h>
#endif
#include <proto/cybergraphics.h>

#ifdef __amigaos4__
	#include <dos/obsolete.h>
#endif
#include <exec/execbase.h>
#include <exec/memory.h>
#include <exec/resident.h>
#include <dos/dostags.h>
#include <dos/filehandler.h>
#include <devices/trackdisk.h>
#include <graphics/gfxmacros.h>
#include <intuition/gadgetclass.h>
#include <intuition/imageclass.h>
#include <intuition/icclass.h>
#include <intuition/cghooks.h>
#include <intuition/sghooks.h>
#include <workbench/startup.h>
#include <workbench/icon.h>
#include <prefs/wbpattern.h>
#include <prefs/prefhdr.h>
#include <prefs/font.h>
#include <datatypes/animationclass.h>
#include <datatypes/textclass.h>

#ifdef __amigaos3__
	#include <clib/alib_protos.h>
	#include <intuition/intuitionbase.h>
	// Declare Utilitybase ourselves as NDK3.9 and NDK 3.2 can't agree on the type.
	#define __NOLIBBASE__
	#include <proto/utility.h>
	extern struct Library *
	# ifdef __CONSTLIBBASEDECL__
	__CONSTLIBBASEDECL__
	# endif /* __CONSTLIBBASEDECL__ */
		UtilityBase;
	#undef __NOLIBBASE__
#else
	#include <proto/utility.h>
#endif

#ifdef __MORPHOS__
	#include <intuition/intuitionbase.h>
	#include <clib/alib_protos.h>
#endif

#ifdef __AROS__
	#include <proto/alib.h>
	#include <graphics/gfxbase.h>
	#include <aros/preprocessor/variadic/cast2iptr.hpp>
#endif

#include <dopus/debug.h>
#include <dopus/version.h>
#include <dopus/stack.h>

#ifdef __amigaos4__
	#include <exec/emulation.h>	 // necessary 68k emul-based parts
	#include <dos/stdio.h>		 // for #define Flush(x) FFlush(x)
	#define REG68K_d0 REG68K_D0	 // make macros work for all builds
	#define REG68K_d1 REG68K_D1
	#define REG68K_a0 REG68K_A0
	#define REG68K_a1 REG68K_A1
	#define REG68K_a2 REG68K_A2
	#define REG68K_a3 REG68K_A3
	#define REG68K_a4 REG68K_A4
#endif

#ifndef RAWKEY_WHEEL_UP
	#define RAWKEY_WHEEL_UP 0x7a
#endif
#ifndef RAWKEY_WHEEL_DOWN
	#define RAWKEY_WHEEL_DOWN 0x7b
#endif
#ifndef RAWKEY_WHEEL_LEFT
	#define RAWKEY_WHEEL_LEFT 0x7c
#endif
#ifndef RAWKEY_WHEEL_RIGHT
	#define RAWKEY_WHEEL_RIGHT 0x7d
#endif

#define DOPUS_NATIVE_WHEEL_MIN_VERSION 47
#define DOPUS_NATIVE_WHEEL_SUPPORTED() \
	((BOOL)(((struct Library *)IntuitionBase)->lib_Version >= DOPUS_NATIVE_WHEEL_MIN_VERSION))

/* Intuition 47.44+ (AmigaOS 3.2) draws a propgclass knob with a BOOPSI image
 * passed as PGA_KnobImage. GadTools 47 gives its scrollers a frameiclass
 * FRAME_PROPKNOB image (vertical orientation = 1) under the same version
 * check, so this knob follows the system look. Intuition sizes the image
 * through IM_DRAWFRAME; the caller disposes it after the gadget.
 * Only for scrollers inside the window: Intuition also honours the image
 * on border scrollers, where it replaces the system border knob. */
#ifdef __amigaos3__
	#define DOPUS_PROP_KNOB_SUPPORTED()                                       \
		((BOOL)(((struct Library *)IntuitionBase)->lib_Version > 47 ||        \
				(((struct Library *)IntuitionBase)->lib_Version == 47 &&      \
				 ((struct Library *)IntuitionBase)->lib_Revision >= 44)))
	#define DOPUS_NEW_PROP_KNOB(vertical)                                     \
		((APTR)(DOPUS_PROP_KNOB_SUPPORTED()                                   \
					? NewObject(0,                                            \
								"frameiclass",                                \
								IA_FrameType,                                 \
								FRAME_PROPKNOB,                               \
								IA_Orientation,                               \
								(vertical) ? 1 : 0,                           \
								TAG_END)                                      \
					: 0))
	#define DOPUS_PROP_KNOB_TAG(knob) ((knob) ? PGA_KnobImage : TAG_IGNORE)
#else
	#define DOPUS_NEW_PROP_KNOB(vertical) ((APTR)0)
	#define DOPUS_PROP_KNOB_TAG(knob) TAG_IGNORE
#endif

/* Icon label style for a font prefs FP_WBFONT entry. AmigaOS 3.2 and OS4 keep
 * Workbench's outline/shadow choice in fp_SpecialDrawMode (asl.library's
 * FO_SPECIALMODE_* values); Opus stores them as label styles 3 (outline) and
 * 2 (shadow). Headers without the field only have fp_DrawMode. */
#ifdef FO_SPECIALMODE_OUTLINE
	#define DOPUS_FONTPREFS_ICON_STYLE(fp)                                   \
		((UBYTE)(((fp)->fp_SpecialDrawMode == FO_SPECIALMODE_OUTLINE)  ? 3  \
				 : ((fp)->fp_SpecialDrawMode == FO_SPECIALMODE_SHADOW) ? 2  \
																		: (fp)->fp_DrawMode))
#else
	#define DOPUS_FONTPREFS_ICON_STYLE(fp) ((UBYTE)(fp)->fp_DrawMode)
#endif

/* Long word alignement (mainly used to get
 * FIB or DISK_INFO as auto variables)
 */
#define D_S(type, name)              \
	char a_##name[sizeof(type) + 3]; \
	type *name = (type *)((IPTR)(a_##name + 3) & ~3);

// no need for old functions
#undef UDivMod32
#define UDivMod32(x, y) (((ULONG)x) / ((ULONG)y))
#undef SDivMod32
#define SDivMod32(x, y) (((LONG)x) / ((LONG)y))
#undef UMult32
#define UMult32(x, y) (((ULONG)x) * ((ULONG)y))

#ifdef __AROS__
	#define DOPUS_VARIADIC_IPTR(...) AROS_PP_VARIADIC_CAST2IPTR(__VA_ARGS__)
#else
	#define DOPUS_VARIADIC_IPTR(...) __VA_ARGS__
#endif

/* IsListEmpty equivalent for struct MinList; using IsListEmpty with a
 * (struct List *) cast triggers -Wstrict-aliasing on GCC even though
 * the layout matches. This macro accesses the MinList fields directly
 * so the strict-aliasing rules stay clean. */
#ifndef IsMinListEmpty
	#define IsMinListEmpty(l) ((l)->mlh_TailPred == (struct MinNode *)(l))
#endif

/* Replacement functions for functions not available in some SDKs/GCCs */
#if !defined(__MORPHOS__) && !defined(__AROS__)
	#undef stccpy
int stccpy(char *p, const char *q, int n);
#endif

#if defined(__amigaos3__)
	#define lsprintf(buf, fmt, ...)                                                \
		({                                                                         \
			static ULONG StuffChar = 0x16c04e75;                                   \
			IPTR vargs[] = {DOPUS_VARIADIC_IPTR(__VA_ARGS__)};                    \
			RawDoFmt((STRPTR)(IPTR)fmt, (APTR)&vargs, (void(*)) & StuffChar, (APTR)buf); \
		})
	#define LSprintf(buffer, string, data)                         \
		({                                                         \
			static ULONG StuffChar = 0x16c04e75;                   \
			RawDoFmt(string, data, (void(*)) & StuffChar, buffer); \
		})
#elif defined(__AROS__) && defined(__LP64__)
	#define DOPUS_FORMAT_IPTR

	/* The argument arrays built here and by our callers hold one IPTR per
	 * argument, but the AROS formatters read only 32 bits for "%ld", "%lu", "%lx"
	 * and "%lc". On 64-bit systems every argument after such a number would then be
	 * taken from the wrong place. The AROS 'i' size reads a whole IPTR, so use
	 * it for all numbers and characters.
	 *
	 * Returns 'local' if the new format fits in there, otherwise a buffer to
	 * FreeVec() (requester texts can be longer than the stack), or 0. */
	#define DOPUS_FORMAT_LOCAL 256

static __attribute__((unused)) char *dopus_format_iptr(char *local, const char *fmt)
{
	const char *ptr;
	char *start = local, *out;
	unsigned long size = 1;

	// Each conversion can grow by one character
	for (ptr = fmt; *ptr; ptr++)
		size += (*ptr == '%') ? 2 : 1;

	if (size > DOPUS_FORMAT_LOCAL && !(start = AllocVec(size, 0)))
		return 0;

	out = start;
	while (*fmt)
	{
		if ((*out++ = *fmt++) != '%')
			continue;

		// Flags, widths and argument positions
		while (*fmt && strchr("-.$0123456789", *fmt))
			*out++ = *fmt++;

		// Size
		while (*fmt == 'l' || *fmt == 'i')
			++fmt;
		if (*fmt && strchr("cdDuUxX", *fmt))
			*out++ = 'i';

		// Type; also steps over the second half of "%%"
		if (*fmt)
			*out++ = *fmt++;
	}
	*out = 0;

	return start;
}

static __attribute__((unused)) void dopus_rawfmt_iptr(char *buf, const char *fmt, const void *args)
{
	char local[DOPUS_FORMAT_LOCAL], *iptr_fmt;

	if (!(iptr_fmt = dopus_format_iptr(local, fmt)))
	{
		*buf = 0;
		return;
	}

	RawDoFmt(iptr_fmt, (RAWARG)args, NULL, buf);

	if (iptr_fmt != local)
		FreeVec(iptr_fmt);
}

	#define lsprintf(buf, fmt, ...)                                                   \
		({                                                                            \
			IPTR vargs[] = {DOPUS_VARIADIC_IPTR(__VA_ARGS__)};                        \
			dopus_rawfmt_iptr((char *)(IPTR)(buf), (const char *)(IPTR)(fmt), vargs); \
		})
	#define LSprintf(buffer, string, data) dopus_rawfmt_iptr((char *)(buffer), (const char *)(string), (data))
#else
	#define lsprintf(buf, fmt, ...)                               \
		({                                                        \
			IPTR vargs[] = {DOPUS_VARIADIC_IPTR(__VA_ARGS__)};    \
			RawDoFmt((STRPTR)(IPTR)fmt, (APTR)&vargs, NULL, (APTR)buf); \
		})
	#ifdef __AROS__
		#define LSprintf(buffer, string, data) RawDoFmt(string, (RAWARG)data, NULL, buffer)
	#else
		#define LSprintf(buffer, string, data) RawDoFmt(string, data, NULL, buffer)
	#endif
#endif

#endif /* DOPUS_COMMON_H */
