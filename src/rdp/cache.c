
/*
** Original rdesktop by Matthew Chapman and contributors.
** Amiga port by Martin Blom, Joerg Strohmayer, and contributors.
** Updated by Rene W. Olsen, 2026.
**
** SPDX-License-Identifier: GPL-3.0-or-later
*/

// --

/* -*- c-basic-offset: 8 -*-
   rdesktop: A Remote Desktop Protocol client.
   Cache routines
   Copyright (C) Matthew Chapman 1999-2007
   Copyright (C) Jeroen Meijer 2005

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

#include "rdesktop.h"

/* BITMAP CACHE */
extern int g_pstcache_fd[];

#define NUM_ELEMENTS( array ) ( sizeof ( array ) / sizeof ( array[0] ) )
#define IS_PERSISTENT( id )	  ( g_pstcache_fd[id] > 0 )
#define TO_TOP				  -1
#define NOT_SET				  -1
#define IS_SET( idx )		  ( idx >= 0 )

/*
 * TODO: Test for optimal value of BUMP_COUNT. TO_TOP gives lowest cpu utilisation but using
 * a positive value will hopefully result in less frequently used bitmaps having a greater chance
 * of being evicted from the cache, and therby reducing the need to load bitmaps from disk.
 * (Jeroen)
 */
#define BUMP_COUNT			  40

struct bmpcache_entry
{
	RD_HBITMAP bitmap;
	S16		   previous;
	S16		   next;
};

static struct bmpcache_entry g_bmpcache[3][0xa00];
static RD_HBITMAP			 g_volatile_bc[3];

static int g_bmpcache_lru[3] = { NOT_SET, NOT_SET, NOT_SET };
static int g_bmpcache_mru[3] = { NOT_SET, NOT_SET, NOT_SET };
static int g_bmpcache_count[3];

// --

/* Setup the bitmap cache lru/mru linked list */
void
cache_rebuild_bmpcache_linked_list ( U8 id, S16 * idx, int count )
{
	int n;
	int c;
	S16 n_idx;

	n = count;
	c = 0;

	/* find top, skip evicted bitmaps */
	while ( ( --n >= 0 ) && ( g_bmpcache[id][idx[n]].bitmap == NULL ) )
	{
		;
	}

	if ( n < 0 )
	{
		g_bmpcache_mru[id] = g_bmpcache_lru[id] = NOT_SET;

		return;
	}

	g_bmpcache_mru[id]			= idx[n];
	g_bmpcache[id][idx[n]].next = NOT_SET;
	n_idx						= idx[n];
	c++;

	/* link list */
	while ( n >= 0 )
	{
		/* skip evicted bitmaps */
		while ( ( --n >= 0 ) && ( g_bmpcache[id][idx[n]].bitmap == NULL ) )
		{
			;
		}

		if ( n < 0 )
		{
			break;
		}

		g_bmpcache[id][n_idx].previous = idx[n];
		g_bmpcache[id][idx[n]].next	   = n_idx;
		n_idx						   = idx[n];
		c++;
	}

	g_bmpcache[id][n_idx].previous = NOT_SET;
	g_bmpcache_lru[id]			   = n_idx;

	if ( c != g_bmpcache_count[id] )
	{
		error ( "Oops. %d in bitmap cache linked list, %d in ui cache...\n", c, g_bmpcache_count[id] );
		exit ( 1 );
	}
}

// --

/* Move a bitmap to a new position in the linked list. */
void
cache_bump_bitmap ( U8 id, U16 idx, int bump )
{
	int p_idx;
	int n_idx;
	int n;

	if ( ! IS_PERSISTENT ( id ) )
	{
		return;
	}

	if ( g_bmpcache_mru[id] == idx )
	{
		return;
	}

	DEBUG_RDP5 ( ( "bump bitmap: id=%d, idx=%d, bump=%d\n", id, idx, bump ) );

	n_idx = g_bmpcache[id][idx].next;
	p_idx = g_bmpcache[id][idx].previous;

	if ( IS_SET ( n_idx ) )
	{
		/* remove */
		--g_bmpcache_count[id];

		if ( IS_SET ( p_idx ) )
		{
			g_bmpcache[id][p_idx].next = n_idx;
		}
		else
		{
			g_bmpcache_lru[id] = n_idx;
		}

		if ( IS_SET ( n_idx ) )
		{
			g_bmpcache[id][n_idx].previous = p_idx;
		}
		else
		{
			g_bmpcache_mru[id] = p_idx;
		}
	}
	else
	{
		p_idx = NOT_SET;
		n_idx = g_bmpcache_lru[id];
	}

	if ( bump >= 0 )
	{
		for ( n = 0; n < bump && IS_SET ( n_idx ); n++ )
		{
			p_idx = n_idx;
			n_idx = g_bmpcache[id][p_idx].next;
		}
	}
	else
	{
		p_idx = g_bmpcache_mru[id];
		n_idx = NOT_SET;
	}

	/* insert */
	++g_bmpcache_count[id];
	g_bmpcache[id][idx].previous = p_idx;
	g_bmpcache[id][idx].next	 = n_idx;

	if ( p_idx >= 0 )
	{
		g_bmpcache[id][p_idx].next = idx;
	}
	else
	{
		g_bmpcache_lru[id] = idx;
	}

	if ( n_idx >= 0 )
	{
		g_bmpcache[id][n_idx].previous = idx;
	}
	else
	{
		g_bmpcache_mru[id] = idx;
	}
}

// --

/* Evict the least-recently used bitmap from the cache */
void
cache_evict_bitmap ( U8 id )
{
	U16 idx;
	int n_idx;

	if ( ! IS_PERSISTENT ( id ) )
	{
		return;
	}

	idx	  = g_bmpcache_lru[id];
	n_idx = g_bmpcache[id][idx].next;

	DEBUG_RDP5 ( ( "evict bitmap: id=%d idx=%d n_idx=%d bmp=%p\n", id, idx, n_idx, g_bmpcache[id][idx].bitmap ) );

	ui_destroy_bitmap ( g_bmpcache[id][idx].bitmap );

	--g_bmpcache_count[id];
	g_bmpcache[id][idx].bitmap = 0;

	g_bmpcache_lru[id]			   = n_idx;
	g_bmpcache[id][n_idx].previous = NOT_SET;

	pstcache_touch_bitmap ( id, idx, 0 );
}

// --

/* Retrieve a bitmap from the cache */
RD_HBITMAP
cache_get_bitmap ( U8 id, U16 idx )
{
	if ( ( id < NUM_ELEMENTS ( g_bmpcache ) ) && ( idx < NUM_ELEMENTS ( g_bmpcache[0] ) ) )
	{
		if ( ( g_bmpcache[id][idx].bitmap ) || ( pstcache_load_bitmap ( id, idx ) ) )
		{
			if ( IS_PERSISTENT ( id ) )
			{
				cache_bump_bitmap ( id, idx, BUMP_COUNT );
			}

			return ( g_bmpcache[id][idx].bitmap );
		}
	}
	else if ( ( id < NUM_ELEMENTS ( g_volatile_bc ) ) && ( idx == 0x7fff ) )
	{
		return ( g_volatile_bc[id] );
	}

	error ( "get bitmap %d:%d\n", id, idx );

	return ( NULL );
}

// --

/* Store a bitmap in the cache */
void
cache_put_bitmap ( U8 id, U16 idx, RD_HBITMAP bitmap )
{
	RD_HBITMAP old;

	if ( ( id < NUM_ELEMENTS ( g_bmpcache ) ) && ( idx < NUM_ELEMENTS ( g_bmpcache[0] ) ) )
	{
		old = g_bmpcache[id][idx].bitmap;

		if ( old != NULL )
		{
			ui_destroy_bitmap ( old );
		}

		g_bmpcache[id][idx].bitmap = bitmap;

		if ( IS_PERSISTENT ( id ) )
		{
			if ( ! old )
			{
				g_bmpcache[id][idx].previous = g_bmpcache[id][idx].next = NOT_SET;
			}

			cache_bump_bitmap ( id, idx, TO_TOP );

			if ( g_bmpcache_count[id] > BMPCACHE2_C2_CELLS )
			{
				cache_evict_bitmap ( id );
			}
		}
	}
	else if ( ( id < NUM_ELEMENTS ( g_volatile_bc ) ) && ( idx == 0x7fff ) )
	{
		old = g_volatile_bc[id];

		if ( old != NULL )
		{
			ui_destroy_bitmap ( old );
		}

		g_volatile_bc[id] = bitmap;
	}
	else
	{
		error ( "put bitmap %d:%d\n", id, idx );
	}
}

// --

/* Updates the persistent bitmap cache MRU information on exit */
void
cache_save_state ( void )
{
	U32 id;
	U32 t;
	int idx;

	id = 0;
	t  = 0;

	for ( id = 0; id < NUM_ELEMENTS ( g_bmpcache ); id++ )
	{
		if ( IS_PERSISTENT ( id ) )
		{
			DEBUG_RDP5 ( ( "Saving cache state for bitmap cache %d...", id ) );

			idx = g_bmpcache_lru[id];

			while ( idx >= 0 )
			{
				pstcache_touch_bitmap ( id, idx, ++t );

				idx = g_bmpcache[id][idx].next;
			}

			DEBUG_RDP5 ( ( " %d stamps written.\n", t ) );
		}
	}
}

/* FONT CACHE */
static FONTGLYPH g_fontcache[12][256];

// --

/* Retrieve a glyph from the font cache */
FONTGLYPH *
cache_get_font ( U8 font, U16 character )
{
	FONTGLYPH * glyph;

	if ( ( font < NUM_ELEMENTS ( g_fontcache ) ) && ( character < NUM_ELEMENTS ( g_fontcache[0] ) ) )
	{
		glyph = &g_fontcache[font][character];

		if ( glyph->pixmap != NULL )
		{
			return ( glyph );
		}
	}

	error ( "get font %d:%d\n", font, character );

	return ( NULL );
}

// --

/* Store a glyph in the font cache */
void
cache_put_font ( U8 font, U16 character, U16 offset, U16 baseline, U16 width, U16 height, RD_HGLYPH pixmap )
{
	FONTGLYPH * glyph;

	if ( ( font < NUM_ELEMENTS ( g_fontcache ) ) && ( character < NUM_ELEMENTS ( g_fontcache[0] ) ) )
	{
		glyph = &g_fontcache[font][character];

		if ( glyph->pixmap != NULL )
		{
			ui_destroy_glyph ( glyph->pixmap );
		}

		glyph->offset	= offset;
		glyph->baseline = baseline;
		glyph->width	= width;
		glyph->height	= height;
		glyph->pixmap	= pixmap;
	}
	else
	{
		error ( "put font %d:%d\n", font, character );
	}
}

/* TEXT CACHE */
static DATABLOB g_textcache[256];

// --

/* Retrieve a text item from the cache */
DATABLOB *
cache_get_text ( U8 cache_id )
{
	DATABLOB * text;

	text = &g_textcache[cache_id];

	return ( text );
}

// --

/* Store a text item in the cache */
void
cache_put_text ( U8 cache_id, void * data, int length )
{
	DATABLOB * text;

	text = &g_textcache[cache_id];

	if ( text->data != NULL )
	{
		xfree ( text->data );
	}

	text->data = xmalloc ( length );

	text->size = length;

	memcpy ( text->data, data, length );
}

/* DESKTOP CACHE */
static U8 g_deskcache[0x38400 * 4];

// --

/* Retrieve desktop data from the cache */
U8 *
cache_get_desktop ( U32 offset, int cx, int cy, int bytes_per_pixel )
{
	int length;

	length = cx * cy * bytes_per_pixel;

	if ( offset > sizeof ( g_deskcache ) )
	{
		offset = 0;
	}

	if ( ( offset + length ) <= sizeof ( g_deskcache ) )
	{
		return ( &g_deskcache[offset] );
	}

	error ( "get desktop %d:%d\n", offset, length );

	return ( NULL );
}

// --

/* Store desktop data in the cache */
void
cache_put_desktop ( U32 offset, int cx, int cy, int scanline, int bytes_per_pixel, U8 * data )
{
	int length;

	length = cx * cy * bytes_per_pixel;

	if ( offset > sizeof ( g_deskcache ) )
	{
		offset = 0;
	}

	if ( ( offset + length ) <= sizeof ( g_deskcache ) )
	{
		cx *= bytes_per_pixel;

		while ( cy-- )
		{
			memcpy ( &g_deskcache[offset], data, cx );

			data += scanline;
			offset += cx;
		}
	}
	else
	{
		error ( "put desktop %d:%d\n", offset, length );
	}
}

/* CURSOR CACHE */
static RD_HCURSOR g_cursorcache[0x20];

// --

/* Retrieve cursor from cache */
RD_HCURSOR
cache_get_cursor ( U16 cache_idx )
{
	RD_HCURSOR cursor;

	if ( cache_idx < NUM_ELEMENTS ( g_cursorcache ) )
	{
		cursor = g_cursorcache[cache_idx];

		if ( cursor != NULL )
		{
			return ( cursor );
		}
	}

	error ( "get cursor %d\n", cache_idx );

	return ( NULL );
}

// --

/* Store cursor in cache */
void
cache_put_cursor ( U16 cache_idx, RD_HCURSOR cursor )
{
	RD_HCURSOR old;

	if ( cache_idx < NUM_ELEMENTS ( g_cursorcache ) )
	{
		old = g_cursorcache[cache_idx];

		if ( old != NULL )
		{
			ui_destroy_cursor ( old );
		}

		g_cursorcache[cache_idx] = cursor;
	}
	else
	{
		error ( "put cursor %d\n", cache_idx );
	}
}

// --

/* Initialize the cache */
void
cache_create ( void )
{
	memset ( g_bmpcache, 0, sizeof ( g_bmpcache ) );

	memset ( g_fontcache, 0, sizeof ( g_fontcache ) );

	memset ( g_textcache, 0, sizeof ( g_textcache ) );

	memset ( g_deskcache, 0, sizeof ( g_deskcache ) );

	memset ( g_cursorcache, 0, sizeof ( g_cursorcache ) );
}

// --

/* Free all cached objects */
void
cache_destroy ( void )
{
	struct bmpcache_entry * bmc_entry;

	size_t		 cache_id;
	size_t		 cache_idx;
	int			 i;
	RD_HBITMAP * bitmap;
	FONTGLYPH *	 font;
	DATABLOB *	 text;
	RD_HCURSOR * cursor;

	for ( i = 0, bitmap = (RD_HBITMAP)g_volatile_bc; (size_t)i < sizeof ( g_volatile_bc ) / sizeof ( RD_HBITMAP );
		  ++i, ++bitmap )
	{
		if ( *bitmap != NULL )
		{
			ui_destroy_bitmap ( *bitmap );

			*bitmap = NULL;
		}
	}

	for ( cache_id = 0; cache_id < NUM_ELEMENTS ( g_bmpcache ); ++cache_id )
	{
		for ( cache_idx = 0; cache_idx < NUM_ELEMENTS ( g_bmpcache[0] ); ++cache_idx )
		{
			bmc_entry = &g_bmpcache[cache_id][cache_idx];

			if ( bmc_entry->bitmap != NULL )
			{
				ui_destroy_bitmap ( bmc_entry->bitmap );

				bmc_entry->bitmap = NULL;
			}
		}
	}

	for ( i = 0, font = (FONTGLYPH *)g_fontcache; (size_t)i < sizeof ( g_fontcache ) / sizeof ( FONTGLYPH ); ++i, ++font )
	{
		if ( font->pixmap != NULL )
		{
			ui_destroy_glyph ( font->pixmap );

			font->pixmap = NULL;
		}
	}

	for ( i = 0, text = (DATABLOB *)g_textcache; (size_t)i < sizeof ( g_textcache ) / sizeof ( DATABLOB ); ++i, ++text )
	{
		if ( text->data != NULL )
		{
			xfree ( text->data );

			text->data = NULL;
		}
	}

	for ( i = 0, cursor = (RD_HCURSOR *)g_cursorcache; (size_t)i < sizeof ( g_cursorcache ) / sizeof ( RD_HCURSOR );
		  ++i, ++cursor )
	{
		if ( *cursor != NULL )
		{
			ui_destroy_cursor ( *cursor );

			*cursor = NULL;
		}
	}
}

// --
