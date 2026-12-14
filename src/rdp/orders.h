
/*
** Original rdesktop by Matthew Chapman and contributors.
** Amiga port by Martin Blom, Joerg Strohmayer, and contributors.
** Updated by Rene W. Olsen, 2026.
**
** SPDX-License-Identifier: GPL-3.0-or-later
*/

// --

/*
   rdesktop: A Remote Desktop Protocol client.
   RDP order processing
   Copyright (C) Matthew Chapman 1999-2007

   This program is free software; you can redistribute it and/or modify
   it under the terms of the GNU General Public License as published by
   the Free Software Foundation; either version 2 of the License, or
   (at your option) any later version.

   This program is distributed in the hope that it will be useful,
   but WITHOUT ANY WARRANTY; without even the implied warranty of
   MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
   GNU General Public License for more details.

   You should have received a copy of the GNU General Public License
   along with this program; if not, write to the Free Software
   Foundation, Inc., 675 Mass Ave, Cambridge, MA 02139, USA.
*/

#define RDP_ORDER_STANDARD	 0x01
#define RDP_ORDER_SECONDARY	 0x02
#define RDP_ORDER_BOUNDS	 0x04
#define RDP_ORDER_CHANGE	 0x08
#define RDP_ORDER_DELTA		 0x10
#define RDP_ORDER_LASTBOUNDS 0x20
#define RDP_ORDER_SMALL		 0x40
#define RDP_ORDER_TINY		 0x80

enum RDP_ORDER_TYPE
{
	RDP_ORDER_DESTBLT	= 0,
	RDP_ORDER_PATBLT	= 1,
	RDP_ORDER_SCREENBLT = 2,
	RDP_ORDER_LINE		= 9,
	RDP_ORDER_RECT		= 10,
	RDP_ORDER_DESKSAVE	= 11,
	RDP_ORDER_MEMBLT	= 13,
	RDP_ORDER_TRIBLT	= 14,
	RDP_ORDER_POLYGON	= 20,
	RDP_ORDER_POLYGON2	= 21,
	RDP_ORDER_POLYLINE	= 22,
	RDP_ORDER_ELLIPSE	= 25,
	RDP_ORDER_ELLIPSE2	= 26,
	RDP_ORDER_TEXT2		= 27
};

enum RDP_SECONDARY_ORDER_TYPE
{
	RDP_ORDER_RAW_BMPCACHE	= 0,
	RDP_ORDER_COLCACHE		= 1,
	RDP_ORDER_BMPCACHE		= 2,
	RDP_ORDER_FONTCACHE		= 3,
	RDP_ORDER_RAW_BMPCACHE2 = 4,
	RDP_ORDER_BMPCACHE2		= 5,
	RDP_ORDER_BRUSHCACHE	= 7
};

typedef struct _DESTBLT_ORDER
{
	S16 x;
	S16 y;
	S16 cx;
	S16 cy;
	U8	opcode;

} DESTBLT_ORDER;

typedef struct _PATBLT_ORDER
{
	S16	  x;
	S16	  y;
	S16	  cx;
	S16	  cy;
	U8	  opcode;
	U32	  bgcolour;
	U32	  fgcolour;
	BRUSH brush;

} PATBLT_ORDER;

typedef struct _SCREENBLT_ORDER
{
	S16 x;
	S16 y;
	S16 cx;
	S16 cy;
	U8	opcode;
	S16 srcx;
	S16 srcy;

} SCREENBLT_ORDER;

typedef struct _LINE_ORDER
{
	U16 mixmode;
	S16 startx;
	S16 starty;
	S16 endx;
	S16 endy;
	U32 bgcolour;
	U8	opcode;
	PEN pen;

} LINE_ORDER;

typedef struct _RECT_ORDER
{
	S16 x;
	S16 y;
	S16 cx;
	S16 cy;
	U32 colour;

} RECT_ORDER;

typedef struct _DESKSAVE_ORDER
{
	U32 offset;
	S16 left;
	S16 top;
	S16 right;
	S16 bottom;
	U8	action;

} DESKSAVE_ORDER;

typedef struct _TRIBLT_ORDER
{
	U8	  colour_table;
	U8	  cache_id;
	S16	  x;
	S16	  y;
	S16	  cx;
	S16	  cy;
	U8	  opcode;
	S16	  srcx;
	S16	  srcy;
	U32	  bgcolour;
	U32	  fgcolour;
	BRUSH brush;
	U16	  cache_idx;
	U16	  unknown;

} TRIBLT_ORDER;

typedef struct _MEMBLT_ORDER
{
	U8	colour_table;
	U8	cache_id;
	S16 x;
	S16 y;
	S16 cx;
	S16 cy;
	U8	opcode;
	S16 srcx;
	S16 srcy;
	U16 cache_idx;

} MEMBLT_ORDER;

#define MAX_DATA 256

typedef struct _POLYGON_ORDER
{
	S16 x;
	S16 y;
	U8	opcode;
	U8	fillmode;
	U32 fgcolour;
	U8	npoints;
	U8	datasize;
	U8	data[MAX_DATA];

} POLYGON_ORDER;

typedef struct _POLYGON2_ORDER
{
	S16	  x;
	S16	  y;
	U8	  opcode;
	U8	  fillmode;
	U32	  bgcolour;
	U32	  fgcolour;
	BRUSH brush;
	U8	  npoints;
	U8	  datasize;
	U8	  data[MAX_DATA];

} POLYGON2_ORDER;

typedef struct _POLYLINE_ORDER
{
	S16 x;
	S16 y;
	U8	opcode;
	U32 fgcolour;
	U8	lines;
	U8	datasize;
	U8	data[MAX_DATA];

} POLYLINE_ORDER;

typedef struct _ELLIPSE_ORDER
{
	S16 left;
	S16 top;
	S16 right;
	S16 bottom;
	U8	opcode;
	U8	fillmode;
	U32 fgcolour;

} ELLIPSE_ORDER;

typedef struct _ELLIPSE2_ORDER
{
	S16	  left;
	S16	  top;
	S16	  right;
	S16	  bottom;
	U8	  opcode;
	U8	  fillmode;
	BRUSH brush;
	U32	  bgcolour;
	U32	  fgcolour;

} ELLIPSE2_ORDER;

#define MAX_TEXT 256

typedef struct _TEXT2_ORDER
{
	U8	  font;
	U8	  flags;
	U8	  opcode;
	U8	  mixmode;
	U32	  bgcolour;
	U32	  fgcolour;
	S16	  clipleft;
	S16	  cliptop;
	S16	  clipright;
	S16	  clipbottom;
	S16	  boxleft;
	S16	  boxtop;
	S16	  boxright;
	S16	  boxbottom;
	BRUSH brush;
	S16	  x;
	S16	  y;
	U8	  length;
	U8	  text[MAX_TEXT];

} TEXT2_ORDER;

typedef struct _RDP_ORDER_STATE
{
	U8	   order_type;
	BOUNDS bounds;

	DESTBLT_ORDER	destblt;
	PATBLT_ORDER	patblt;
	SCREENBLT_ORDER screenblt;
	LINE_ORDER		line;
	RECT_ORDER		rect;
	DESKSAVE_ORDER	desksave;
	MEMBLT_ORDER	memblt;
	TRIBLT_ORDER	triblt;
	POLYGON_ORDER	polygon;
	POLYGON2_ORDER	polygon2;
	POLYLINE_ORDER	polyline;
	ELLIPSE_ORDER	ellipse;
	ELLIPSE2_ORDER	ellipse2;
	TEXT2_ORDER		text2;

} RDP_ORDER_STATE;

typedef struct _RDP_RAW_BMPCACHE_ORDER
{
	U8	 cache_id;
	U8	 pad1;
	U8	 width;
	U8	 height;
	U8	 bpp;
	U16	 bufsize;
	U16	 cache_idx;
	U8 * data;

} RDP_RAW_BMPCACHE_ORDER;

typedef struct _RDP_BMPCACHE_ORDER
{
	U8	 cache_id;
	U8	 pad1;
	U8	 width;
	U8	 height;
	U8	 bpp;
	U16	 bufsize;
	U16	 cache_idx;
	U16	 pad2;
	U16	 size;
	U16	 row_size;
	U16	 final_size;
	U8 * data;

} RDP_BMPCACHE_ORDER;

/* RDP_BMPCACHE2_ORDER */
#define ID_MASK			0x0007
#define MODE_MASK		0x0038
#define SQUARE			0x0080
#define PERSIST			0x0100
#define FLAG_51_UNKNOWN 0x0800

#define MODE_SHIFT		3

#define LONG_FORMAT		0x80
#define BUFSIZE_MASK	0x3FFF /* or 0x1FFF? */

#define MAX_GLYPH		32

typedef struct _RDP_FONT_GLYPH
{
	U16 character;
	U16 unknown;
	U16 baseline;
	U16 width;
	U16 height;
	U8	data[MAX_GLYPH];

} RDP_FONT_GLYPH;

#define MAX_GLYPHS 256

typedef struct _RDP_FONTCACHE_ORDER
{
	U8			   font;
	U8			   nglyphs;
	RDP_FONT_GLYPH glyphs[MAX_GLYPHS];

} RDP_FONTCACHE_ORDER;

typedef struct _RDP_COLCACHE_ORDER
{
	U8		  cache_id;
	COLOURMAP map;

} RDP_COLCACHE_ORDER;
