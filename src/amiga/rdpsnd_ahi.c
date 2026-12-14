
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
   Sound Channel Process Functions - Amiga/AHI
   Copyright (C) Martin Blom 2004-2005
   Copyright (C) Matthew Chapman 2003
   Copyright (C) GuoJunBo guojunbo@ict.ac.cn 2003
   Copyright (C) Michael Gernoth mike@zerfleddert.de 2003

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
#include "rdpsnd.h"

#include <devices/ahi.h>
#include <exec/memory.h>
#include <proto/exec.h>

#define AHI_REQUEST_COUNT 2

int amiga_audio_unit;
int amiga_audio_signal = -1;

static struct MsgPort *	   ahi_port;
static struct AHIRequest * ahi_requests[AHI_REQUEST_COUNT];
static U8 *				   ahi_buffers[AHI_REQUEST_COUNT];
static unsigned int		   ahi_next;
static ULONG			   ahi_type;
static ULONG			   ahi_frequency;
static ULONG			   ahi_volume;
static ULONG			   ahi_pan;
static U16				   ahi_sample_bits;
static U16				   ahi_frame_size;
static RD_BOOL			   ahi_open;

// --

static void
ahi_finish_request ( unsigned int slot, RD_BOOL cancel )
{
	struct IORequest * request;

	LONG status;

	if ( ! ahi_buffers[slot] )
	{
		return;
	}

	request = (struct IORequest *)ahi_requests[slot];

	if ( ( cancel ) && ( ! CheckIO ( request ) ) )
	{
		AbortIO ( request );
	}

	status = WaitIO ( request );

	FreeVec ( ahi_buffers[slot] );

	ahi_buffers[slot] = NULL;

	if ( ( ! cancel ) && ( status != 0 ) )
	{
		warning ( "AHI write failed with error %ld.\n", status );
	}
}

// --

static void
ahi_out_close ( void )
{
	ahi_finish_request ( ahi_next ^ 1U, True );

	ahi_finish_request ( ahi_next, True );

	if ( ahi_open )
	{
		CloseDevice ( (struct IORequest *)ahi_requests[0] );

		ahi_open = False;
	}

	if ( ahi_requests[1] )
	{
		FreeSysObject ( ASOT_IOREQUEST, ahi_requests[1] );

		ahi_requests[1] = NULL;
	}

	if ( ahi_requests[0] )
	{
		FreeSysObject ( ASOT_IOREQUEST, ahi_requests[0] );

		ahi_requests[0] = NULL;
	}

	if ( ahi_port )
	{
		FreeSysObject ( ASOT_PORT, ahi_port );

		ahi_port = NULL;
	}

	amiga_audio_signal = -1;
}

// --

static RD_BOOL
ahi_out_open ( void )
{
	ahi_next   = 0;
	ahi_volume = 0x10000;
	ahi_pan	   = 0x8000;

	ahi_port = AllocSysObjectTags ( ASOT_PORT, TAG_END );

	if ( ahi_port )
	{
		ahi_requests[0] = AllocSysObjectTags ( ASOT_IOREQUEST, ASOIOR_ReplyPort, ahi_port, ASOIOR_Size,
											   sizeof ( *ahi_requests[0] ), TAG_END );

		if ( ahi_requests[0] )
		{
			ahi_requests[0]->ahir_Version = 4;

			if ( OpenDevice ( AHINAME, amiga_audio_unit, (struct IORequest *)ahi_requests[0], 0 ) == 0 )
			{
				ahi_open = True;

				ahi_requests[1] = AllocSysObjectTags ( ASOT_IOREQUEST, ASOIOR_Size, sizeof ( *ahi_requests[1] ),
													   ASOIOR_Duplicate, ahi_requests[0], ASOIOR_ReplyPort, ahi_port, TAG_END );

				if ( ahi_requests[1] )
				{
					amiga_audio_signal = ahi_port->mp_SigBit;

					return ( True );
				}
			}
		}
	}

	ahi_out_close ();

	return ( False );
}

// --

static RD_BOOL
ahi_out_format_supported ( RD_WAVEFORMATEX * format )
{
	return ( ( format->wFormatTag == WAVE_FORMAT_PCM ) && ( ( format->nChannels == 1 ) || ( format->nChannels == 2 ) )
			 && ( ( format->wBitsPerSample == 8 ) || ( format->wBitsPerSample == 16 ) ) && ( format->nSamplesPerSec != 0 ) );
}

// --

static RD_BOOL
ahi_out_set_format ( RD_WAVEFORMATEX * format )
{
	if ( ! ahi_out_format_supported ( format ) )
	{
		return ( False );
	}

	ahi_sample_bits = format->wBitsPerSample;
	ahi_frame_size	= format->nChannels * ( ahi_sample_bits / 8 );
	ahi_frequency	= format->nSamplesPerSec;

	if ( ahi_sample_bits == 8 )
	{
		ahi_type = format->nChannels == 1 ? AHIST_M8S : AHIST_S8S;
	}
	else
	{
		ahi_type = format->nChannels == 1 ? AHIST_M16S : AHIST_S16S;
	}

	return ( True );
}

// --

static void
ahi_out_volume ( U16 left, U16 right )
{
	U32 total;

	total	   = (U32)left + right;
	ahi_volume = total / 2;
	ahi_pan	   = total ? ( (U32)right << 16 ) / total : 0x8000;

	if ( ahi_volume == 65535 )
	{
		ahi_volume = 65536;
	}
}

// --

static void
ahi_out_play ( void )
{
	struct AHIRequest *	  request;
	struct audio_packet * packet;

	unsigned int previous;
	U8 *		 buffer;
	U32			 length;
	U32			 i;

	if ( ! ahi_open )
	{
		return;
	}

	for ( i = 0; i < AHI_REQUEST_COUNT; ++i )
	{
		if ( ( ahi_buffers[i] ) && ( CheckIO ( (struct IORequest *)ahi_requests[i] ) ) )
		{
			ahi_finish_request ( i, False );
		}
	}

	while ( ( ! rdpsnd_queue_empty () ) && ( ! ahi_buffers[ahi_next] ) )
	{
		packet = rdpsnd_queue_current_packet ();

		length = packet->s.end - packet->s.p;
		length -= length % ahi_frame_size;

		if ( ! length )
		{
			rdpsnd_queue_next ( 0 );

			continue;
		}

		buffer = AllocVecTags ( length, AVT_Type, MEMF_SHARED, TAG_END );

		if ( ! buffer )
		{
			warning ( "Could not allocate the AHI playback buffer.\n" );

			rdpsnd_queue_next ( 0 );

			continue;
		}

		memcpy ( buffer, packet->s.p, length );

		/* AHI's eight-bit PCM types take signed samples. */
		if ( ahi_sample_bits == 8 )
		{
			for ( i = 0; i < length; ++i )
			{
				buffer[i] ^= 0x80;
			}
		}

		request						 = ahi_requests[ahi_next];
		previous					 = ahi_next ^ 1U;
		request->ahir_Std.io_Command = CMD_WRITE;
		request->ahir_Std.io_Data	 = buffer;
		request->ahir_Std.io_Length	 = length;
		request->ahir_Std.io_Offset	 = 0;
		request->ahir_Frequency		 = ahi_frequency;
		request->ahir_Type			 = ahi_type;
		request->ahir_Volume		 = ahi_volume;
		request->ahir_Position		 = ahi_pan;
		request->ahir_Link			 = NULL;

		if ( ( ahi_buffers[previous] ) && ( ! CheckIO ( (struct IORequest *)ahi_requests[previous] ) ) )
		{
			request->ahir_Link = ahi_requests[previous];
		}

		/* Keep the device buffer alive after the core acknowledges submission. */
		ahi_buffers[ahi_next] = buffer;
		ahi_next			  = previous;

		SendIO ( (struct IORequest *)request );

		rdpsnd_queue_next ( 0 );
	}
}

// --

static void
ahi_check_fds ( fd_set * rfds, fd_set * wfds )
{
	ahi_out_play ();
}

// --

static struct audio_driver ahi_driver = { .check_fds				 = ahi_check_fds,
										  .wave_out_open			 = ahi_out_open,
										  .wave_out_close			 = ahi_out_close,
										  .wave_out_format_supported = ahi_out_format_supported,
										  .wave_out_set_format		 = ahi_out_set_format,
										  .wave_out_volume			 = ahi_out_volume,
										  .wave_out_play			 = ahi_out_play,
										  .name						 = "ahi",
										  .description				 = "AHI output driver, default device: 0",
										  .need_byteswap_on_be		 = 1 };

// --

struct audio_driver *
ahi_register ( char * options )
{
	return ( &ahi_driver );
}

// --
