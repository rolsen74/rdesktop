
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
   Protocol services - Virtual channels
   Copyright (C) Erik Forsberg <forsberg@cendio.se> 2003
   Copyright (C) Matthew Chapman 2003-2007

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

#define MAX_CHANNELS			   6
#define CHANNEL_CHUNK_LENGTH	   1600
#define CHANNEL_FLAG_FIRST		   0x01
#define CHANNEL_FLAG_LAST		   0x02
#define CHANNEL_FLAG_SHOW_PROTOCOL 0x10

extern RD_BOOL g_use_rdp5;
extern RD_BOOL g_encryption;

VCHANNEL	 g_channels[MAX_CHANNELS];
unsigned int g_num_channels;

// --

/* FIXME: We should use the information in TAG_SRV_CHANNELS to map RDP5
   channels to MCS channels.

   The format of TAG_SRV_CHANNELS seems to be

   global_channel_no (uint16le)
   number_of_other_channels (uint16le)
   ..followed by uint16les for the other channels.
*/

VCHANNEL *
channel_register ( char * name, U32 flags, void ( *callback ) ( STREAM ) )
{
	VCHANNEL * channel;

	if ( ! g_use_rdp5 )
	{
		return ( NULL );
	}

	if ( g_num_channels >= MAX_CHANNELS )
	{
		error ( "Channel table full, increase MAX_CHANNELS\n" );

		return ( NULL );
	}

	channel			= &g_channels[g_num_channels];
	channel->mcs_id = MCS_GLOBAL_CHANNEL + 1 + g_num_channels;

	strncpy ( channel->name, name, 8 );

	channel->flags	 = flags;
	channel->process = callback;
	g_num_channels++;

	return ( channel );
}

// --

STREAM
channel_init ( VCHANNEL * channel, U32 length )
{
	STREAM s;

	s = sec_init ( g_encryption ? SEC_ENCRYPT : 0, length + 8 );

	s_push_layer ( s, channel_hdr, 8 );

	return ( s );
}

// --

void
channel_send ( STREAM s, VCHANNEL * channel )
{
	U32	 length;
	U32	 flags;
	U32	 thislength;
	U32	 remaining;
	U8 * data;

#ifdef WITH_SCARD
	scard_lock ( SCARD_LOCK_CHANNEL );
#endif

	/* first fragment sent in-place */
	s_pop_layer ( s, channel_hdr );

	length = s->end - s->p - 8;

	DEBUG_CHANNEL ( ( "channel_send, length = %d\n", length ) );

	thislength = MIN ( length, CHANNEL_CHUNK_LENGTH );
	/* Note: In the original clipboard implementation, this number was
   1592, not 1600. However, I don't remember the reason and 1600 seems
   to work so.. This applies only to *this* length, not the length of
   continuation or ending packets. */
	remaining = length - thislength;
	flags	  = ( remaining == 0 ) ? CHANNEL_FLAG_FIRST | CHANNEL_FLAG_LAST : CHANNEL_FLAG_FIRST;

	if ( channel->flags & CHANNEL_OPTION_SHOW_PROTOCOL )
	{
		flags |= CHANNEL_FLAG_SHOW_PROTOCOL;
	}

	out_uint32_le ( s, length );

	out_uint32_le ( s, flags );

	data = s->end = s->p + thislength;

	DEBUG_CHANNEL ( ( "Sending %d bytes with FLAG_FIRST\n", thislength ) );

	sec_send_to_channel ( s, g_encryption ? SEC_ENCRYPT : 0, channel->mcs_id );

	/* subsequent segments copied (otherwise would have to generate headers backwards) */
	while ( remaining > 0 )
	{
		thislength = MIN ( remaining, CHANNEL_CHUNK_LENGTH );

		remaining -= thislength;
		flags = ( remaining == 0 ) ? CHANNEL_FLAG_LAST : 0;

		if ( channel->flags & CHANNEL_OPTION_SHOW_PROTOCOL )
		{
			flags |= CHANNEL_FLAG_SHOW_PROTOCOL;
		}

		DEBUG_CHANNEL ( ( "Sending %d bytes with flags %d\n", thislength, flags ) );

		s = sec_init ( g_encryption ? SEC_ENCRYPT : 0, thislength + 8 );

		out_uint32_le ( s, length );

		out_uint32_le ( s, flags );

		out_uint8p ( s, data, thislength );

		s_mark_end ( s );

		sec_send_to_channel ( s, g_encryption ? SEC_ENCRYPT : 0, channel->mcs_id );

		data += thislength;
	}

#ifdef WITH_SCARD
	scard_unlock ( SCARD_LOCK_CHANNEL );
#endif
}

// --

void
channel_process ( STREAM s, U16 mcs_channel )
{
	U32			 length;
	U32			 flags;
	U32			 thislength;
	U32			 received;
	U32			 needed;
	U32			 capacity;
	VCHANNEL *	 channel;
	unsigned int i;
	STREAM		 in;

	channel = NULL;

	for ( i = 0; i < g_num_channels; i++ )
	{
		channel = &g_channels[i];

		if ( channel->mcs_id == mcs_channel )
		{
			break;
		}
	}

	if ( i >= g_num_channels )
	{
		return;
	}

	if ( s->end - s->p < 8 )
	{
		channel->in_length = 0;

		return;
	}

	in_uint32_le ( s, length );

	in_uint32_le ( s, flags );

	thislength = s->end - s->p;

	if ( ( flags & CHANNEL_FLAG_FIRST ) && ( flags & CHANNEL_FLAG_LAST ) )
	{
		channel->in_length = 0;

		if ( thislength == length )
		{
			channel->process ( s );
		}

		return;
	}

	in = &channel->in;

	if ( flags & CHANNEL_FLAG_FIRST )
	{
		channel->in_length = length;
		in->p			   = in->data;
	}

	if ( ( channel->in_length == 0 ) || ( thislength == 0 ) || ( channel->in_length != length ) )
	{
		channel->in_length = 0;

		return;
	}

	received = in->p ? in->p - in->data : 0;

	if ( thislength > length - received )
	{
		channel->in_length = 0;

		return;
	}

	needed = received + thislength;

	if ( ( needed == length ) != ! ! ( flags & CHANNEL_FLAG_LAST ) )
	{
		channel->in_length = 0;

		return;
	}

	/* Grow from received bytes, up to the announced message length. */
	if ( needed > in->size )
	{
		capacity = in->size <= length / 2 ? in->size * 2 : length;

		in->size = MAX ( needed, capacity );

		in->data = (U8 *)xrealloc ( in->data, in->size );
	}

	memcpy ( in->data + received, s->p, thislength );

	in->p = in->data + needed;

	if ( flags & CHANNEL_FLAG_LAST )
	{
		channel->in_length = 0;
		in->end			   = in->p;
		in->p			   = in->data;

		channel->process ( in );
	}
}

// --

void
channel_reset_state ( void )
{
	unsigned int i;

	for ( i = 0; i < g_num_channels; i++ )
	{
		xfree ( g_channels[i].in.data );

		memset ( &g_channels[i].in, 0, sizeof ( g_channels[i].in ) );

		g_channels[i].in_length = 0;
	}
}

// --
