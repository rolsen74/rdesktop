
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
   Common data types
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

typedef int RD_BOOL;

#ifndef True
#define True  ( 1 )
#define False ( 0 )
#endif

#include "rdp_types.h"

typedef PTR RD_HBITMAP;
typedef PTR RD_HGLYPH;
typedef PTR RD_HCOLOURMAP;
typedef PTR RD_HCURSOR;

typedef struct _RD_POINT
{
	S16 x;
	S16 y;
} RD_POINT;

typedef struct _COLOURENTRY
{
	U8 red;
	U8 green;
	U8 blue;

} COLOURENTRY;

typedef struct _COLOURMAP
{
	U16			  ncolours;
	COLOURENTRY * colours;

} COLOURMAP;

typedef struct _BOUNDS
{
	S16 left;
	S16 top;
	S16 right;
	S16 bottom;

} BOUNDS;

typedef struct _PEN
{
	U8	style;
	U8	width;
	U32 colour;

} PEN;

typedef struct _BRUSH
{
	U8 xorigin;
	U8 yorigin;
	U8 style;
	U8 pattern[8];

} BRUSH;

typedef struct _FONTGLYPH
{
	S16		   offset;
	S16		   baseline;
	U16		   width;
	U16		   height;
	RD_HBITMAP pixmap;

} FONTGLYPH;

typedef struct _DATABLOB
{
	void * data;
	int	   size;

} DATABLOB;

typedef struct _key_translation
{
	/* For normal scancode translations */
	U8	scancode;
	U16 modifiers;
	/* For sequences. If keysym is nonzero, the fields above are not used. */
	U32						  seq_keysym; /* Really KeySym */
	struct _key_translation * next;
} key_translation;

typedef struct _VCHANNEL
{
	U16			  mcs_id;
	char		  name[8];
	U32			  flags;
	struct stream in;
	U32			  in_length;
	void ( *process ) ( STREAM );
} VCHANNEL;

/* PSTCACHE */
typedef U8 HASH_KEY[8];

/* Header for an entry in the persistent bitmap cache file */
typedef struct _PSTCACHE_CELLHEADER
{
	HASH_KEY key;
	U8		 width;
	U8		 height;
	U16		 length;
	U32		 stamp;
} CELLHEADER;

#define MAX_CBSIZE 256

/* RDPSND */
typedef struct _RD_WAVEFORMATEX
{
	U16 wFormatTag;
	U16 nChannels;
	U32 nSamplesPerSec;
	U32 nAvgBytesPerSec;
	U16 nBlockAlign;
	U16 wBitsPerSample;
	U16 cbSize;
	U8	cb[MAX_CBSIZE];
} RD_WAVEFORMATEX;

typedef struct _RDPCOMP
{
	U32			  roff;
	U8			  hist[RDP_MPPC_DICT_SIZE];
	struct stream ns;
} RDPCOMP;

/* RDPDR */
typedef U32 RD_NTSTATUS;
typedef U32 RD_NTHANDLE;

typedef struct _DEVICE_FNS
{
	RD_NTSTATUS ( *create ) ( U32 device, U32 desired_access, U32 share_mode, U32 create_disposition, U32 flags_and_attributes,
							  char * filename, RD_NTHANDLE * handle );
	RD_NTSTATUS ( *close ) ( RD_NTHANDLE handle );
	RD_NTSTATUS ( *read ) ( RD_NTHANDLE handle, U8 * data, U32 length, U32 offset, U32 * result );
	RD_NTSTATUS ( *write ) ( RD_NTHANDLE handle, U8 * data, U32 length, U32 offset, U32 * result );
	RD_NTSTATUS ( *device_control ) ( RD_NTHANDLE handle, U32 request, STREAM in, STREAM out );
} DEVICE_FNS;

typedef struct rdpdr_device_info
{
	U32			device_type;
	RD_NTHANDLE handle;
	char		name[8];
	char *		local_path;
	void *		pdevice_data;
} RDPDR_DEVICE;

typedef struct rdpdr_serial_device_info
{
	int dtr;
	int rts;
	U32 control;
	U32 xonoff;
	U32 onlimit;
	U32 offlimit;
	U32 baud_rate, queue_in_size, queue_out_size, wait_mask, read_interval_timeout, read_total_timeout_multiplier,
		read_total_timeout_constant, write_total_timeout_multiplier, write_total_timeout_constant, posix_wait_mask;
	U8				 stop_bits;
	U8				 parity;
	U8				 word_length;
	U8				 chars[6];
	struct termios * ptermios;
	struct termios * pold_termios;
	int				 event_txempty;
	int				 event_cts;
	int				 event_dsr;
	int				 event_rlsd;
	int				 event_pending;
} SERIAL_DEVICE;

typedef struct rdpdr_parallel_device_info
{
	char * driver;
	char * printer;
	U32	   queue_in_size, queue_out_size, wait_mask, read_interval_timeout, read_total_timeout_multiplier,
		read_total_timeout_constant, write_total_timeout_multiplier, write_total_timeout_constant, posix_wait_mask, bloblen;
	U8 * blob;
} PARALLEL_DEVICE;

typedef struct rdpdr_printer_info
{
	FILE *	printer_fp;
	char *	driver;
	char *	printer;
	U32		bloblen;
	U8 *	blob;
	RD_BOOL default_printer;
} PRINTER;

typedef struct notify_data
{
	time_t		 modify_time;
	time_t		 status_time;
	time_t		 total_time;
	unsigned int num_entries;
} NOTIFY;

#ifndef PATH_MAX
#define PATH_MAX 256
#endif

typedef struct fileinfo
{
	U32				device_id;
	U32				flags_and_attributes;
	U32				accessmask;
	char			path[PATH_MAX];
	DIR *			pdir;
	struct dirent * pdirent;
	char			pattern[PATH_MAX];
	RD_BOOL			delete_on_close;
	NOTIFY			notify;
	U32				info_class;
} FILEINFO;

typedef RD_BOOL ( *str_handle_lines_t ) ( const char * line, void * data );
