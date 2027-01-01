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

#include "dopuslib.h"

static void decode_ilbm_bounded(char *source,
								unsigned long source_size,
								unsigned short width,
								unsigned short height,
								unsigned short planes,
								struct BitMap *dest,
								unsigned long flags,
								char comp);

static BOOL ilbm_header_usable(const BitMapHeader *header, ULONG flags)
{
	if (header->w == 0 || header->h == 0 || header->nPlanes == 0)
		return FALSE;

	return !(flags & ILBMF_NO_24BIT) || header->nPlanes <= 8;
}

// Memory for the data of a chunk
static APTR alloc_chunk(ILBMHandle *ilbm, ULONG size)
{
	return (size > 0 && size < 0x7fffffffUL) ? L_AllocMemH(ilbm->memory, size) : 0;
}

// Check that the offsets of the planes in an operation 5 delta stay in its data
static BOOL anim_offsets_valid(const ULONG *offsets, short planes, ULONG size)
{
	if (size < planes * sizeof(ULONG))
		return FALSE;

	while (planes--)
	{
#ifdef __AROS__
		if (AROS_BE2LONG(offsets[planes]) >= size)
#else
		if (offsets[planes] >= size)
#endif
			return FALSE;
	}

	return TRUE;
}

// Read the delta of the current frame
static BOOL read_anim_delta(struct _IFFHandle *iff, ILBMHandle *ilbm, ULONG size)
{
	ANIMFrame *frame = ilbm->anim->current;

	if (!(frame->delta = alloc_chunk(ilbm, size)) || L_IFFReadChunkBytes(iff, frame->delta, size) != (long)size)
		return FALSE;

	return frame->header.operation != 5 || !(ilbm->flags & ILBMF_GOT_HEADER) ||
		   anim_offsets_valid((ULONG *)frame->delta, ilbm->header.nPlanes, size);
}

// Read a palette, as 32 bit left justified values
static void read_ilbm_palette(struct _IFFHandle *iff, ILBMHandle *ilbm, ULONG size)
{
	unsigned char *data, val;
	ULONG *palette, entry;

	// Allocate palette data and a temporary buffer
	if (size > 32766 || !(data = alloc_chunk(ilbm, size)))
		return;
	if (!(palette = L_AllocMemH(ilbm->memory, (size + 2) * sizeof(ULONG))))
	{
		L_FreeMemH(data);
		return;
	}

	if (L_IFFReadChunkBytes(iff, data, size) == (long)size)
	{
		palette[0] = (size / 3) << 16;
		for (entry = 0; entry < size; entry++)
		{
			val = data[entry];

			// 4 bit left justified?
			if (!(ilbm->header.flags & BMHDF_CMAPOK) && ilbm->header.nPlanes <= 6)
				val = (val & 0xf0) | (val >> 4);
			palette[entry + 1] = val * 0x01010101UL;
		}

		// The last palette counts
		L_FreeMemH(ilbm->palette);
		ilbm->palette = palette;
		ilbm->flags |= ILBMF_GOT_PALETTE;
	}
	else
		L_FreeMemH(palette);

	L_FreeMemH(data);
}

// Read an ILBM image
ILBMHandle *LIBFUNC L_ReadILBM(REG(a0, char *name), REG(d0, ULONG flags))
{
	struct _IFFHandle *iff;
	ILBMHandle *ilbm;
	unsigned char *body = 0;
	unsigned long body_size = 0;
	ULONG chunk, chunksize;
	BOOL fail = 0;

	// Allocate new ILBM handle
	if (!(ilbm = AllocVec(sizeof(ILBMHandle), MEMF_CLEAR)) ||
		!(ilbm->memory = L_NewMemHandle(1024, sizeof(ANIMHandle) + sizeof(ANIMFrame), MEMF_CLEAR)))
	{
		FreeVec(ilbm);
		return 0;
	}

	// Try to open file
	if (!(iff = L_IFFOpen(name, IFF_READ, ID_ILBM)))
	{
		// Not ILBM; is it ANIM?
		if ((iff = L_IFFOpen(name, IFF_READ, ID_ANIM)))
		{
			// Allocate anim data
			if (!(flags & ILBMF_NO_ANIM))
			{
				if ((ilbm->anim = L_AllocMemH(ilbm->memory, sizeof(ANIMHandle))))
				{
					NewList((struct List *)&ilbm->anim->frames);
					ilbm->flags |= ILBMF_IS_ANIM;
				}
			}
		}

		// Not ILBM or ANIM
		else
		{
			L_FreeILBM(ilbm);
			return 0;
		}
	}

	// Parse IFF file
	while (!fail && (chunk = L_IFFNextChunk(iff, 0)))
	{
		// Get chunk size
		chunksize = L_IFFChunkSize(iff);

		// Look at chunk type
		switch (chunk)
		{
		// Bitmap header
		case ID_BMHD:

			// Read header
			if ((L_IFFReadChunkBytes(iff, &ilbm->header, sizeof(BitMapHeader))) == sizeof(BitMapHeader))
			{
#ifdef __AROS__
				ilbm->header.w = AROS_BE2WORD(ilbm->header.w);
				ilbm->header.h = AROS_BE2WORD(ilbm->header.h);
				ilbm->header.x = AROS_BE2WORD(ilbm->header.x);
				ilbm->header.y = AROS_BE2WORD(ilbm->header.y);
				ilbm->header.transparentColor = AROS_BE2WORD(ilbm->header.transparentColor);
				ilbm->header.pageWidth = AROS_BE2WORD(ilbm->header.pageWidth);
				ilbm->header.pageHeight = AROS_BE2WORD(ilbm->header.pageHeight);
#endif

				ilbm->flags |= ILBMF_GOT_HEADER;
				if (!ilbm_header_usable(&ilbm->header, flags))
				{
					ilbm->flags &= ~ILBMF_GOT_HEADER;
					fail = 1;
				}
			}
			break;

		// Mode ID
		case ID_CAMG:

			// Read mode
			L_IFFReadChunkBytes(iff, &ilbm->mode_id, sizeof(ULONG));
#ifdef __AROS__
			ilbm->mode_id = AROS_BE2LONG(ilbm->mode_id);
#endif
			ilbm->flags |= ILBMF_GOT_MODE;
			break;

		// DPAnimChunk
		case ID_DPAN:

			// Do we have animation data?
			if (ilbm->flags & ILBMF_IS_ANIM)
			{
				// Read header
				if ((L_IFFReadChunkBytes(iff, &ilbm->anim->header, sizeof(DPAnimChunk)) != sizeof(DPAnimChunk)))
					ilbm->flags &= ~ILBMF_IS_ANIM;
#ifdef __AROS__
				else
				{
					ilbm->anim->header.version = AROS_BE2WORD(ilbm->anim->header.version);
					ilbm->anim->header.nframes = AROS_BE2WORD(ilbm->anim->header.nframes);
					ilbm->anim->header.flags = AROS_BE2WORD(ilbm->anim->header.flags);
				}
#endif
			}
			break;

		// Anim frame
		case ID_ANHD:

			// Do we have animation data?
			if (ilbm->flags & ILBMF_IS_ANIM)
			{
				// If we haven't had a body yet, ignore this chunk (DPaintV animbrush)
				if (!(ilbm->flags & ILBMF_GOT_BODY))
					break;

				// See if we're allowed this one
				if (!(flags & ILBMF_ANIM_ONE_ONLY) || ilbm->anim->frame_count < 1)
				{
					// Create a new frame
					if ((ilbm->anim->current = L_AllocMemH(ilbm->memory, sizeof(ANIMFrame))))
					{
						// Read frame header
						L_IFFReadChunkBytes(iff, &ilbm->anim->current->header, sizeof(AnimHdr));

#ifdef __AROS__
						ilbm->anim->current->header.w = AROS_BE2WORD(ilbm->anim->current->header.w);
						ilbm->anim->current->header.h = AROS_BE2WORD(ilbm->anim->current->header.h);
						ilbm->anim->current->header.x = AROS_BE2WORD(ilbm->anim->current->header.x);
						ilbm->anim->current->header.y = AROS_BE2WORD(ilbm->anim->current->header.y);
						ilbm->anim->current->header.abstime = AROS_BE2LONG(ilbm->anim->current->header.abstime);
						ilbm->anim->current->header.reltime = AROS_BE2LONG(ilbm->anim->current->header.reltime);
						ilbm->anim->current->header.bits = AROS_BE2LONG(ilbm->anim->current->header.bits);
#endif

						// Add to list
						AddTail((struct List *)&ilbm->anim->frames, (struct Node *)ilbm->anim->current);
					}
				}
			}
			break;

		// Delta
		case ID_DLTA:

			// Do we have animation data and a valid frame?
			if (ilbm->flags & ILBMF_IS_ANIM && ilbm->anim->current)
			{
				// Read delta, increment frame count
				if (read_anim_delta(iff, ilbm, chunksize))
					++ilbm->anim->frame_count;

				// Abandon frame
				else
				{
					Remove((struct Node *)ilbm->anim->current);
					L_FreeMemH(ilbm->anim->current->delta);
					L_FreeMemH(ilbm->anim->current);
				}

				// Clear current frame pointer
				ilbm->anim->current = 0;
			}
			break;

		// Body
		case ID_BODY:

			// Allocate body data
			if (chunksize > 0 && (body = alloc_chunk(ilbm, chunksize)))
			{
				// Read body
				if ((body_size = L_IFFReadChunkBytes(iff, body, chunksize)) == chunksize)
					ilbm->flags |= ILBMF_GOT_BODY;
			}
			break;

		// Palette
		case ID_CMAP:

			// Do we want a palette?
			if (!(flags & ILBMF_NO_PALETTE))
				read_ilbm_palette(iff, ilbm, chunksize);
			break;
		}
	}

	// Finished parsing file
	L_IFFClose(iff);

	// See what we've got
	if (!(ilbm->flags & ILBMF_GOT_HEADER) || !(ilbm->flags & ILBMF_GOT_BODY))
	{
		// Without a header or a body we must fail
		L_FreeILBM(ilbm);
		return 0;
	}

	// See what the customer wants
	if (flags & ILBMF_GET_BODY)
	{
		// Only wants a body
		ilbm->image.body.data = body;
		ilbm->image.body.size = body_size;
	}

	// Don't want body
	else
	{
		// Clear body flag
		ilbm->flags &= ~ILBMF_GOT_BODY;

		// Wants bitmap
		if (flags & ILBMF_GET_BITMAP)
		{
			// Create a bitmap
			if ((ilbm->image.bitmap.bitmap =
					 L_NewBitMap(ilbm->header.w, ilbm->header.h, ilbm->header.nPlanes, BMF_CLEAR | BMF_DISPLAYABLE, 0)))
			{
				// Set flag to say we got bitmap
				ilbm->flags |= ILBMF_GOT_BITMAP;

				// Decode body
				decode_ilbm_bounded((char *)body,
									body_size,
									ilbm->header.w,
									ilbm->header.h,
									ilbm->header.nPlanes,
									ilbm->image.bitmap.bitmap,
									(ilbm->header.masking == 1) ? DIF_MASK : 0,
									ilbm->header.compression);
			}
		}

		// Wants planes (stack-allocated struct BitMap only has 8 Planes slots)
		else if ((flags & ILBMF_GET_PLANES) && ilbm->header.nPlanes <= 8)
		{
			unsigned long planesize =
				(unsigned long)(((ilbm->header.w + 15) >> 4) << 1) * (unsigned long)ilbm->header.h;

			// Allocate space for plane pointers
			if (planesize > 0 && planesize < 0x7fffffffUL &&
				(ilbm->image.planes.planes =
					 L_AllocMemH(ilbm->memory, ilbm->header.nPlanes * sizeof(unsigned short *))))
			{
				short plane;
				struct BitMap fake;

				// Initialise fake bitmap
				InitBitMap(&fake, ilbm->header.nPlanes, ilbm->header.w, ilbm->header.h);

				// Small enough for chip?
				if (planesize * ilbm->header.nPlanes <= 16384)
					ilbm->flags |= ILBMF_CHIP_PLANES;

				// Allocate planes
				for (plane = 0; plane < ilbm->header.nPlanes; plane++)
				{
					// Allocate chip memory if we're allowed to
					if (!(ilbm->flags & ILBMF_CHIP_PLANES) ||
						!(ilbm->image.planes.planes[plane] = AllocVec(planesize, MEMF_CHIP)))
					{
						// Allocate from normal memory
						if ((ilbm->image.planes.planes[plane] = AllocVec(planesize, 0)))
						{
							// Did we end up with chip memory anyway?
							if (plane == 0 && (TypeOfMem(ilbm->image.planes.planes[plane]) & MEMF_CHIP))
							{
								// Allocate all chip memory from now on
								ilbm->flags |= ILBMF_CHIP_PLANES;
							}

							// Otherwise, clear chip flag
							else
								ilbm->flags &= ~ILBMF_CHIP_PLANES;
						}
						else
							break;
					}
				}

				// Did we fail to get all planes?
				if (plane < ilbm->header.nPlanes)
				{
					// Free what we did get
					for (; plane >= 0; plane--)
					{
						FreeVec(ilbm->image.planes.planes[plane]);
					}

					// Free plane pointers
					L_FreeMemH(ilbm->image.planes.planes);
					ilbm->image.planes.planes = 0;
				}

				// Successful
				else
				{
					// Set plane pointers in fake bitmap
					for (plane = 0; plane < ilbm->header.nPlanes; plane++)
						fake.Planes[plane] = (PLANEPTR)ilbm->image.planes.planes[plane];

					// Decode body
					decode_ilbm_bounded((char *)body,
										body_size,
										ilbm->header.w,
										ilbm->header.h,
										ilbm->header.nPlanes,
										&fake,
										(ilbm->header.masking == 1) ? DIF_MASK : 0,
										ilbm->header.compression);

					// Set flag to say we've got planes
					ilbm->flags |= ILBMF_GOT_PLANES;
				}
			}
		}
	}

	// Do we need to free the body?
	if (!(flags & ILBMF_GET_BODY))
	{
		L_FreeMemH(body);
	}

	// Are we an animation?
	if (ilbm->flags & ILBMF_IS_ANIM && ilbm->anim && !IsListEmpty((struct List *)&ilbm->anim->frames))
	{
		// Initialise current frame
		ilbm->anim->current = (ANIMFrame *)ilbm->anim->frames.mlh_Head;

		// Are we an anim brush?
		if (ilbm->anim->current->header.interleave == 1)
			ilbm->flags |= ILBMF_IS_ANIM_BRUSH;
	}

	// Return ILBM handle
	return ilbm;
}

// Free an ILBM image
void LIBFUNC L_FreeILBM(REG(a0, ILBMHandle *ilbm))
{
	// Valid?
	if (ilbm)
	{
		// Do we have a bitmap?
		if (ilbm->flags & ILBMF_GOT_BITMAP)
		{
			// Free bitmap
			L_DisposeBitMap(ilbm->image.bitmap.bitmap);
		}

		// Or do we got planes?
		else if (ilbm->flags & ILBMF_GOT_PLANES)
		{
			short plane;

			// Free planes
			for (plane = 0; plane < ilbm->header.nPlanes; plane++)
				FreeVec(ilbm->image.planes.planes[plane]);
		}

		// Free handle memory
		L_FreeMemHandle(ilbm->memory);
		FreeVec(ilbm);
	}
}

// Decode an IFF body
void LIBFUNC L_DecodeILBM(REG(a0, char *source),
						  REG(d0, unsigned short width),
						  REG(d1, unsigned short height),
						  REG(d2, unsigned short planes),
						  REG(a1, struct BitMap *dest),
						  REG(d3, unsigned long flags),
						  REG(d4, char comp))
{
	decode_ilbm_bounded(source, 0, width, height, planes, dest, flags, comp);
}

// Where the decoder of an ILBM writes chunky rows
typedef struct
{
	struct RastPort rp;
	struct RastPort temprp;
	UBYTE *buffer;
	unsigned short width;
	BOOL is_24bit;
	BOOL is_p96;
	BOOL is_cgx;
} ILBMRowTarget;

// Write a decoded row. The type of the bitmap decides, not the libraries which are open: P96 can be there
// while this bitmap comes from CGX
static void ilbm_write_row(ILBMRowTarget *target, unsigned short row)
{
#if !defined(__AROS__)
	if (target->is_p96)
	{
		struct RenderInfo ri;

		ri.Memory = target->buffer;
		ri.BytesPerRow = (target->is_24bit) ? target->width * 3 : target->width;
		ri.pad = 0;
		ri.RGBFormat = (target->is_24bit) ? RGBFB_R8G8B8 : RGBFB_CLUT;
		p96WritePixelArray(&ri, 0, 0, &target->rp, 0, row, target->width, 1);
		return;
	}
#endif

	if (target->is_cgx)
		WritePixelArray(target->buffer,
						0,
						0,
						target->width,
						&target->rp,
						0,
						row,
						target->width,
						1,
						(target->is_24bit) ? RECTFMT_RGB : RECTFMT_LUT8);

	// Destination isn't RTG-capable
	else
		WritePixelLine8(&target->rp, 0, row, target->width, target->buffer, &target->temprp);
}

// Are there that many bytes left in the source? No end means that its size is not known
static BOOL ilbm_has_bytes(const signed char *src, const signed char *end, long count)
{
	return !end || end - src >= count;
}

// Skip a compressed plane row, or see that it stays in its row and in the source. Returns its end, 0 if it is damaged
static signed char *ilbm_row_end(signed char *src, const signed char *end, short bpr)
{
	short col = 0, count, bytes;

	while (col < bpr)
	{
		if (!ilbm_has_bytes(src, end, 1))
			return 0;

		// -128 is no operation
		if ((count = *src++) == -128)
			continue;

		bytes = (count >= 0) ? count + 1 : 1;
		col += (count >= 0) ? count + 1 : 1 - count;
		if (col > bpr || !ilbm_has_bytes(src, end, bytes))
			return 0;
		src += bytes;
	}

	return src;
}

static void decode_ilbm_bounded(char *source,
								unsigned long source_size,
								unsigned short width,
								unsigned short height,
								unsigned short planes,
								struct BitMap *dest,
								unsigned long flags,
								char comp)
{
	register short bpr;
	unsigned short plane, row;
	unsigned short dest_rows, dest_depth;
	unsigned long bufsize = 0;
	unsigned long bmoffset = 0;
	ILBMRowTarget target;
	struct BitMap *tempbm = 0;
	UBYTE *buffer = 0;
	signed char *src = (signed char *)source;  // needed for signedness issue
	signed char *src_end = (source_size > 0) ? (src + source_size) : 0, *row_end;
	BOOL dest_is_p96, dest_is_cgx;
	unsigned short colour_planes;

	// Check valid source and destination
	if (!source || !dest || width == 0 || height == 0 || planes == 0)
		return;

	// `planes` arrives as the BMHD nPlanes (colour planes only). DIF_MASK
	// then bumps it by one so the per-plane decoder also walks the mask
	// row in the source stream. Capture the colour-plane count separately:
	// every "is this 24-bit RGB?" decision below (buffer sizing, RGBFormat
	// selection, RECTFMT_RGB vs RECTFMT_LUT8) must look at the colour
	// planes, NOT the mask-inflated total - otherwise a masked 24-bit
	// ILBM (planes == 25) silently falls through the 8-bit branch and
	// renders as corrupt indexed data on RTG destinations.
	colour_planes = planes;
	if (flags & DIF_MASK)
		++planes;

	// Get bytes per row for source
	bpr = ((width + 15) >> 4) << 1;

	// Under 39?
	if (((struct Library *)GfxBase)->lib_Version >= 39)
	{
		// Get bitmap info
		dest_rows = GetBitMapAttr(dest, BMA_HEIGHT);
		dest_depth = GetBitMapAttr(dest, BMA_DEPTH);
	}

	// Normal
	else
	{
		dest_rows = dest->Rows;
		dest_depth = dest->Depth;
	}

	// Check height doesn't exceed destination bitmap
	if (height > dest_rows)
		height = dest_rows;

	// Allocate temporary bitmap if WritePixel needed.
	// Prefer P96's WritePixelArray path on a P96 destination; if the
	// destination isn't a P96 bitmap but cybergraphics claims it, use
	// CGX's WritePixelArray; otherwise use a planar temp bitmap +
	// WritePixelLine8 (cannot carry 24-bit data).
	//
	// Probing the destination bitmap itself (not just "is any library
	// resident?") matters on mixed setups where Picasso96API is loaded
	// but a given BitMap was allocated through CyberGraphX or is plain
	// planar - routing the row through the wrong API corrupts output.
	dest_is_p96 = FALSE;
	dest_is_cgx = FALSE;
#if !defined(__AROS__)
	if (P96Base && p96GetBitMapAttr(dest, P96BMA_ISP96))
		dest_is_p96 = TRUE;
#endif
	if (!dest_is_p96 && CyberGfxBase && GetCyberMapAttr(dest, CYBRMATTR_ISCYBERGFX))
		dest_is_cgx = TRUE;

	// Note: 24-plane ILBMs decoded into a non-RTG destination fall through
	// to the planar copy path below. That path correctly populates a true
	// 24-plane planar destination (the L_ReadILBM ILBMF_GET_BITMAP /
	// ILBMF_GET_PLANES callers create one); it is lossy only when
	// dest_depth < planes, which is the same behaviour as master. The
	// 24-bit DIF_WRITEPIX-into-8-bit-buffer overflow is prevented separately
	// by the buffer-allocation guard right below: 24-bit only allocates a
	// chunky buffer when an RTG dest is available, otherwise leaves
	// `buffer` NULL so DIF_WRITEPIX is cleared and the planar copy runs.

	if (flags & DIF_WRITEPIX)
	{
		if (colour_planes > 8 && colour_planes != 24)
			return;

		if (colour_planes == 24)
		{
			// 24-bit ILBM rows are RGB triples - that needs a P96 or
			// CGX destination able to take 3 bytes per pixel. The planar
			// tempbm + WritePixelLine8 path can only hold 1 byte per
			// pixel; trying to feed it the 24-bit decode would overrun
			// an 8-bit buffer (the decoder always advances ptr += 3 in
			// the 24-bit branch). If no RTG dest is available, leave
			// `buffer` NULL so DIF_WRITEPIX gets cleared below and the
			// decoder falls back to the legacy planar copy path.
			if (dest_is_p96 || dest_is_cgx)
				buffer = AllocVec((bufsize = (unsigned long)bpr * 24UL), 0);
		}
		// 8bpp path: RTG write or planar tempbm fallback
		else if (dest_is_p96 || dest_is_cgx || (tempbm = L_NewBitMap(width, 1, dest_depth, 0, 0)))
		{
			buffer = AllocVec((bufsize = (unsigned long)bpr << 3), 0);
		}

		// Got buffer?
		if (buffer)
		{
			// Set up dummy rastport
			InitRastPort(&target.rp);
			target.rp.BitMap = dest;
			target.buffer = buffer;
			target.width = width;
			target.is_24bit = (colour_planes == 24);
			target.is_p96 = dest_is_p96;
			target.is_cgx = dest_is_cgx;

			// Set up temporary rastport
			if (tempbm)
			{
				InitRastPort(&target.temprp);
				target.temprp.BitMap = tempbm;
			}
		}
		else if (dest_is_p96 || dest_is_cgx)
		{
			// Never fall back to planar dest->Planes[] access on an RTG bitmap.
			return;
		}
		else
			flags &= ~DIF_WRITEPIX;
	}
	else if (dest_is_p96 || dest_is_cgx)
	{
		// RTG bitmaps do not expose valid planar pointers for the legacy path.
		return;
	}

	// Run-length encoding?
	if (comp == 1)
	{
		// Go through image rows
		for (row = 0; row < height; row++)
		{
			// Write pixel?
			if (flags & DIF_WRITEPIX)
			{
				unsigned long col;

				// Clear buffer
				for (col = 0; col < bufsize; col++)
					buffer[col] = 0;
			}

			// Go through planes
			for (plane = 0; plane < planes; plane++)
			{
				// Give up at a damaged row
				if (!(row_end = ilbm_row_end(src, src_end, bpr)))
					goto decode_done;

				// Decode this plane if either:
				//   - DIF_WRITEPIX is set AND it is a colour plane: every
				//     source colour plane goes into the chunky `buffer`,
				//     which is sized for `colour_planes` (not `dest_depth`).
				//     Skipping colour planes here would silently drop bits
				//     before the RTG writer (e.g. a 24-bit ILBM into an
				//     8-bit RTG dest would only get the low 8 bits of R)
				//     and ship a corrupt RGB row through p96/CGX
				//     WritePixelArray. Mask planes (plane >= colour_planes)
				//     fall through to the source-byte consume branch
				//     below - we must not OR mask bits into the chunky
				//     buffer.
				//   - Else (legacy planar copy): the destination must
				//     actually have a plane pointer at this index.
				if (((flags & DIF_WRITEPIX) && plane < colour_planes) ||
					(!(flags & DIF_WRITEPIX) && plane < dest_depth && dest->Planes[plane]))
				{
					register char *ptr;
					register short copy, col, count;
					short pnum = 0;

					// Get destination pointer
					if (flags & DIF_WRITEPIX)
					{
						// 24 bit?
						if (colour_planes == 24)
						{
							// Get start
							if (plane < 8)
							{
								ptr = (char *)buffer;
								pnum = plane;
							}
							else if (plane < 16)
							{
								ptr = (char *)buffer + 1;
								pnum = plane - 8;
							}
							else
							{
								ptr = (char *)buffer + 2;
								pnum = plane - 16;
							}
						}
						else
							ptr = (char *)buffer;
					}
					else
						ptr = (char *)(dest->Planes[plane] + bmoffset);

					// Go through columns
					for (col = 0; col < bpr;)
					{
						// >=0 bytes copied
						if ((count = *src++) >= 0)
						{
							copy = count + 1;
							col += copy;
							if (flags & DIF_WRITEPIX)
							{
								while (copy--)
								{
									register unsigned char val;
									register short a;

									// Get value
									val = *src++;

									// 24 bit?
									if (colour_planes == 24)
									{
										// 8 pixels in value
										for (a = 0; a < 8; a++, ptr += 3)
											if (val & (1 << (7 - a)))
												*ptr |= 1 << pnum;
									}

									// 8 pixels in value
									else
										for (a = 0; a < 8; a++, ptr++)
											if (val & (1 << (7 - a)))
												*ptr |= 1 << plane;
								}
							}
							else
								while (copy--)
									*ptr++ = *src++;
						}

						// -128<0 byte run
						else if (count != -128)
						{
							copy = 1 - count;
							col += copy;
							if (flags & DIF_WRITEPIX)
							{
								register unsigned char val;

								// Get value
								val = *src;

								while (copy--)
								{
									register short a;

									// 24 bit?
									if (colour_planes == 24)
									{
										// 8 pixels in value
										for (a = 0; a < 8; a++, ptr += 3)
											if (val & (1 << (7 - a)))
												*ptr |= 1 << pnum;
									}

									// 8 pixels in value
									else
										for (a = 0; a < 8; a++, ++ptr)
											if (val & (1 << (7 - a)))
												*ptr |= 1 << plane;
								}
							}
							else
								while (copy--)
									*ptr++ = *src;
							++src;
						}
					}
				}

				// Destination invalid
				else
					src = row_end;
			}

			// Writepixel?
			if (flags & DIF_WRITEPIX)
				ilbm_write_row(&target, row);

			// Increment bitmap offset
			else
				bmoffset += dest->BytesPerRow;
		}
	}

	// No encoding
	else if (comp == 0)
	{
		// Two sub-paths, mirroring the RLE branch above:
		//   - DIF_WRITEPIX  : decode planar source rows into the chunky
		//                     `buffer`, then dispatch through the same
		//                     P96 / CGX / WritePixelLine8 writers. This
		//                     is what makes uncompressed ILBM into an
		//                     RTG destination work.
		//   - !DIF_WRITEPIX : legacy per-plane CopyMem into dest->Planes,
		//                     guarded by `dest->Planes[plane]` so an RTG
		//                     dest (NULL plane pointers) isn't corrupted
		//                     if a caller somehow lands here without
		//                     DIF_WRITEPIX.
		for (row = 0; row < height; row++)
		{
			if (flags & DIF_WRITEPIX)
			{
				unsigned long col;
				for (col = 0; col < bufsize; col++)
					buffer[col] = 0;
			}

			for (plane = 0; plane < planes; plane++)
			{
				if (!ilbm_has_bytes(src, src_end, bpr))
					goto decode_done;
				// Same gating rule as the comp == 1 branch above:
				//   DIF_WRITEPIX colour-plane (plane < colour_planes) -> decode
				//                into chunky buffer (regardless of dest_depth,
				//                so 24-bit RGB stays intact on smaller RTG dests)
				//   DIF_WRITEPIX mask-plane (plane >= colour_planes) -> consume
				//                source bytes only, do NOT touch the buffer
				//   !DIF_WRITEPIX -> legacy planar copy gated on the destination's
				//                actual plane pointer
				if (((flags & DIF_WRITEPIX) && plane < colour_planes) ||
					(!(flags & DIF_WRITEPIX) && plane < dest_depth && dest->Planes[plane]))
				{
					if (flags & DIF_WRITEPIX)
					{
						register char *ptr;
						register short col;
						short pnum = 0;

						// Same chunky-buffer plane-byte / pixel-bit
						// layout as the RLE branch above.
						if (colour_planes == 24)
						{
							if (plane < 8)        { ptr = (char *)buffer;     pnum = plane; }
							else if (plane < 16)  { ptr = (char *)buffer + 1; pnum = plane - 8; }
							else                  { ptr = (char *)buffer + 2; pnum = plane - 16; }
						}
						else
							ptr = (char *)buffer;

						// ILBM rows are padded to a 16-bit boundary, so bpr can
						// cover more bits than `width`. Only decode the leading
						// `width` pixels per plane; consume but ignore any
						// trailing padding bits so they don't poison the
						// chunky buffer beyond pixel `width`.
						for (col = 0; col < bpr; col++)
						{
							register unsigned char val;
							register short a, bits;

							val = *src++;

							bits = (short)(width - col * 8);
							if (bits > 8)
								bits = 8;
							else if (bits < 0)
								bits = 0;

							if (colour_planes == 24)
							{
								for (a = 0; a < bits; a++, ptr += 3)
									if (val & (1 << (7 - a)))
										*ptr |= 1 << pnum;
							}
							else
							{
								for (a = 0; a < bits; a++, ptr++)
									if (val & (1 << (7 - a)))
										*ptr |= 1 << plane;
							}
						}
					}
					else
					{
						CopyMem(src, (char *)dest->Planes[plane] + bmoffset, bpr);
						src += bpr;
					}
				}
				else
				{
					// Skip this plane in the source stream (caller had
					// no destination room for it, or RTG dest with NULL
					// plane pointers and !DIF_WRITEPIX).
					src += bpr;
				}
			}

			if (flags & DIF_WRITEPIX)
				ilbm_write_row(&target, row);
			else
				bmoffset += dest->BytesPerRow;
		}
	}

	// Free buffers, etc
decode_done:
	if (tempbm)
		L_DisposeBitMap(tempbm);
	if (buffer)
		FreeVec(buffer);
}

/*
// Decode an IFF body
void LIBFUNC L_DecodeILBM(
	REG(a0, unsigned char *source),
	REG(d0, unsigned short width),
	REG(d1, unsigned short height),
	REG(d2, unsigned short depth),
	REG(a1, struct BitMap *dest),
	REG(d3, char mask),
	REG(d4, char comp))
{
	RLEinfo picinfo;

	// Check valid source and destination
	if (!source || !dest) return;

	// Fill out RLEinfo structure
	picinfo.sourceptr=source;
	picinfo.destplanes=dest->Planes;
	picinfo.imagebpr=((width+15)/16)*2;
	picinfo.imageheight=height;
	picinfo.imagedepth=depth;
	picinfo.destbpr=dest->BytesPerRow;
	picinfo.destheight=dest->Rows;
	picinfo.destdepth=dest->Depth;
	picinfo.masking=mask;
	picinfo.compression=comp;
	picinfo.offset=0;

	// Decode it
	L_DecodeRLE(&picinfo);
}
*/

// Decode a row, or skip it if there is no destination. Stops at a run which does not fit
static char *rle_decode_row(char *source, char *dest, short bpr)
{
	short col = 0, count, run;

	while (col < bpr)
	{
		// -128 is no operation
		if ((count = (signed char)*source++) == -128)
			continue;

		run = (count >= 0) ? count + 1 : 1 - count;
		if (run > bpr - col)
			break;

		// >=0 bytes copied, otherwise a byte run
		if (dest && count >= 0)
			CopyMem(source, dest + col, run);
		else if (dest)
			memset(dest + col, *source, run);

		source += (count >= 0) ? run : 1;
		col += run;
	}

	return source;
}

// Do RLE decoding
void LIBFUNC L_DecodeRLE(REG(a0, RLEinfo *rle))
{
	register char *source;
	register short bpr;
	unsigned short plane, row, planes, depth, height, destbpr;
	unsigned long bmoffset;
	PLANEPTR *planeptrs;

	if (!rle || !rle->sourceptr || !rle->destplanes)
		return;

	planes = rle->imagedepth;
	if (rle->masking == 1)
		++planes;
	source = (char *)rle->sourceptr;
	bpr = rle->imagebpr;
	destbpr = rle->destbpr;

	if (bpr <= 0)
		return;

	// Get height to do
	if (rle->imageheight > rle->destheight)
		height = rle->destheight;
	else
		height = rle->imageheight;

	// Get depth to do
	depth = rle->destdepth;

	// Get plane pointers
	planeptrs = rle->destplanes;

	// Look at compression type
	switch (rle->compression)
	{
	// Run-length encoding
	case 1:

		// Start offset in this bitmap
		bmoffset = rle->offset;

		// Go through image rows
		for (row = 0; row < height; row++)
		{
			// Go through planes
			for (plane = 0; plane < planes; plane++)
			{
				// Only a plane which is there can be decoded into, but the others have to be skipped
				source = rle_decode_row(
					source, (plane < depth && planeptrs[plane]) ? (char *)planeptrs[plane] + bmoffset : 0, bpr);
			}
			bmoffset += destbpr;
		}
		break;

	// No encoding
	case 0:
		bmoffset = rle->offset;
		for (row = 0; row < rle->imageheight; row++)
		{
			if (row >= height)
				break;
			for (plane = 0; plane < planes; plane++)
			{
				if (plane < depth)
					CopyMem(source, (char *)planeptrs[plane] + bmoffset, bpr);
				source += bpr;
			}
			bmoffset += destbpr;
		}
		break;
	}
}

// Give an ILBM a copy of a palette
static void copy_ilbm_palette(ILBMHandle *ilbm, const ULONG *palette)
{
	ULONG colours = palette[0] >> 16, size = (colours * 3 + 2) * sizeof(ULONG);

	// No more than a CMAP chunk can have
	if (colours > 32766 / 3 || !(ilbm->palette = L_AllocMemH(ilbm->memory, size)))
		return;

	CopyMem((char *)palette, (char *)ilbm->palette, size);
	ilbm->flags |= ILBMF_GOT_PALETTE;
}

// Fake an ILBM structure from data
ILBMHandle *LIBFUNC L_FakeILBM(REG(a0, UWORD *imagedata),
							   REG(a1, ULONG *palette),
							   REG(d0, short width),
							   REG(d1, short height),
							   REG(d2, short depth),
							   REG(d3, ULONG flags))
{
	ILBMHandle *ilbm;

	if (width <= 0 || height <= 0 || depth <= 0 || !imagedata)
		return 0;

	// Allocate new ILBM handle
	if (!(ilbm = AllocVec(sizeof(ILBMHandle), MEMF_CLEAR)) ||
		!(ilbm->memory = L_NewMemHandle(1024, sizeof(ANIMHandle) + sizeof(ANIMFrame), MEMF_CLEAR)))
	{
		FreeVec(ilbm);
		return 0;
	}

	// Bitmap header
	ilbm->header.w = width;
	ilbm->header.h = height;
	ilbm->header.nPlanes = depth;
	ilbm->flags |= ILBMF_GOT_HEADER;

	// Do we want a palette?
	if (!(flags & ILBMF_NO_PALETTE) && palette)
		copy_ilbm_palette(ilbm, palette);

	// Allocate space for plane pointers
	if ((ilbm->image.planes.planes = L_AllocMemH(ilbm->memory, depth * sizeof(unsigned short *))))
	{
		short plane;
		unsigned long planesize;

		// Get size of bitplane
		planesize = RASSIZE(width, height);

		// Set flag for chip memory
		ilbm->flags |= ILBMF_CHIP_PLANES;

		// Allocate planes
		for (plane = 0; plane < depth; plane++)
		{
			// Allocate plane
			if (!(ilbm->image.planes.planes[plane] = AllocVec(planesize, MEMF_CHIP)))
				break;
		}

		// Did we fail to get all planes?
		if (plane < depth)
		{
			// Free what we did get
			for (; plane >= 0; plane--)
			{
				FreeVec(ilbm->image.planes.planes[plane]);
			}

			// Free plane pointers
			L_FreeMemH(ilbm->image.planes.planes);
			ilbm->image.planes.planes = 0;
		}

		// Successful
		else
		{
			// Fill in bitmap
			for (plane = 0; plane < ilbm->header.nPlanes; plane++)
			{
				// Copy to bitplane
				CopyMem(((char *)imagedata) + (planesize * plane), (char *)ilbm->image.planes.planes[plane], planesize);
			}

			// Set flag to say we've got planes
			ilbm->flags |= ILBMF_GOT_PLANES;
		}
	}

	// Return ILBM handle
	return ilbm;
}
