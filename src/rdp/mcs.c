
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
   Protocol services - Multipoint Communications Service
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

#include "rdesktop.h"

U16					g_mcs_userid;
extern VCHANNEL		g_channels[];
extern unsigned int g_num_channels;

// --

/* Parse an ASN.1 BER header */
static RD_BOOL
ber_parse_header ( STREAM s, int tagval, int * length )
{
	int tag;
	int len;
	U32 value;

	if ( s->end - s->p < ( tagval > 0xff ? 3 : 2 ) )
	{
		return ( False );
	}

	if ( tagval > 0xff )
	{
		in_uint16_be ( s, tag );
	}
	else
	{
		in_uint8 ( s, tag );
	}

	if ( tag != tagval )
	{
		error ( "expected tag %d, got %d\n", tagval, tag );

		return ( False );
	}

	in_uint8 ( s, len );

	value = len;

	if ( len & 0x80 )
	{
		len &= ~0x80;

		if ( ( len == 0 ) || ( len > 4 ) || ( s->end - s->p < len ) )
		{
			return ( False );
		}

		value = 0;

		while ( len-- )
		{
			next_be ( s, value );
		}
	}

	if ( ( value > INT_MAX ) || ( value > (size_t)( s->end - s->p ) ) )
	{
		return ( False );
	}

	*length = value;

	return ( True );
}

// --

/* Output an ASN.1 BER header */
static void
ber_out_header ( STREAM s, int tagval, int length )
{
	if ( tagval > 0xff )
	{
		out_uint16_be ( s, tagval );
	}
	else
	{
		out_uint8 ( s, tagval );
	}

	if ( length >= 0x80 )
	{
		out_uint8 ( s, 0x82 );

		out_uint16_be ( s, length );
	}
	else
	{
		out_uint8 ( s, length );
	}
}

// --

/* Output an ASN.1 BER integer */
static void
ber_out_integer ( STREAM s, int value )
{
	ber_out_header ( s, BER_TAG_INTEGER, 2 );

	out_uint16_be ( s, value );
}

// --

/* Output a DOMAIN_PARAMS structure (ASN.1 BER) */
static void
mcs_out_domain_params ( STREAM s, int max_channels, int max_users, int max_tokens, int max_pdusize )
{
	ber_out_header ( s, MCS_TAG_DOMAIN_PARAMS, 32 );

	ber_out_integer ( s, max_channels );

	ber_out_integer ( s, max_users );

	ber_out_integer ( s, max_tokens );

	ber_out_integer ( s, 1 ); /* num_priorities */

	ber_out_integer ( s, 0 ); /* min_throughput */

	ber_out_integer ( s, 1 ); /* max_height */

	ber_out_integer ( s, max_pdusize );

	ber_out_integer ( s, 2 ); /* ver_protocol */
}

// --

/* Parse a DOMAIN_PARAMS structure (ASN.1 BER) */
static RD_BOOL
mcs_parse_domain_params ( STREAM s )
{
	int length;

	if ( ! ber_parse_header ( s, MCS_TAG_DOMAIN_PARAMS, &length ) )
	{
		return ( False );
	}

	in_uint8s ( s, length );

	return ( True );
}

// --

/* Send an MCS_CONNECT_INITIAL message (ASN.1 BER) */
static void
mcs_send_connect_initial ( STREAM mcs_data )
{
	int	   datalen;
	int	   length;
	STREAM s;

	datalen = mcs_data->end - mcs_data->data;
	length	= 9 + 3 * 34 + 4 + datalen;

	s = iso_init ( length + 5 );

	ber_out_header ( s, MCS_CONNECT_INITIAL, length );

	ber_out_header ( s, BER_TAG_OCTET_STRING, 1 ); /* calling domain */

	out_uint8 ( s, 1 );

	ber_out_header ( s, BER_TAG_OCTET_STRING, 1 ); /* called domain */

	out_uint8 ( s, 1 );

	ber_out_header ( s, BER_TAG_BOOLEAN, 1 );

	out_uint8 ( s, 0xff ); /* upward flag */

	mcs_out_domain_params ( s, 34, 2, 0, 0xffff ); /* target params */

	mcs_out_domain_params ( s, 1, 1, 1, 0x420 ); /* min params */

	mcs_out_domain_params ( s, 0xffff, 0xfc17, 0xffff, 0xffff ); /* max params */

	ber_out_header ( s, BER_TAG_OCTET_STRING, datalen );

	out_uint8p ( s, mcs_data->data, datalen );

	s_mark_end ( s );

	iso_send ( s );
}

// --

/* Expect a MCS_CONNECT_RESPONSE message (ASN.1 BER) */
static RD_BOOL
mcs_recv_connect_response ( void )
{
	U8	   result;
	int	   length;
	STREAM s;

	s = iso_recv ( NULL );

	if ( ! s )
	{
		return ( False );
	}

	if ( ( ! ber_parse_header ( s, MCS_CONNECT_RESPONSE, &length ) ) || ( length != s->end - s->p ) )
	{
		return ( False );
	}

	if ( ( ! ber_parse_header ( s, BER_TAG_RESULT, &length ) ) || ( length != 1 ) )
	{
		return ( False );
	}

	in_uint8 ( s, result );

	if ( result != 0 )
	{
		error ( "MCS connect: %d\n", result );

		return ( False );
	}

	if ( ! ber_parse_header ( s, BER_TAG_INTEGER, &length ) )
	{
		return ( False );
	}

	in_uint8s ( s, length ); /* connect id */

	if ( ! mcs_parse_domain_params ( s ) )
	{
		return ( False );
	}

	if ( ( ! ber_parse_header ( s, BER_TAG_OCTET_STRING, &length ) ) || ( length != s->end - s->p ) )
	{
		return ( False );
	}

	return ( sec_process_mcs_data ( s ) );
}

// --

/* Send an EDrq message (ASN.1 PER) */
static void
mcs_send_edrq ( void )
{
	STREAM s;

	s = iso_init ( 5 );

	out_uint8 ( s, ( MCS_EDRQ << 2 ) );

	out_uint16_be ( s, 1 ); /* height */

	out_uint16_be ( s, 1 ); /* interval */

	s_mark_end ( s );

	iso_send ( s );
}

// --

/* Send an AUrq message (ASN.1 PER) */
static void
mcs_send_aurq ( void )
{
	STREAM s;

	s = iso_init ( 1 );

	out_uint8 ( s, ( MCS_AURQ << 2 ) );

	s_mark_end ( s );

	iso_send ( s );
}

// --

/* Expect a AUcf message (ASN.1 PER) */
static RD_BOOL
mcs_recv_aucf ( U16 * mcs_userid )
{
	U8	   opcode;
	U8	   result;
	STREAM s;

	s = iso_recv ( NULL );

	if ( ! s )
	{
		return ( False );
	}

	in_uint8 ( s, opcode );

	if ( ( opcode >> 2 ) != MCS_AUCF )
	{
		error ( "expected AUcf, got %d\n", opcode );

		return ( False );
	}

	in_uint8 ( s, result );

	if ( result != 0 )
	{
		error ( "AUrq: %d\n", result );

		return ( False );
	}

	if ( opcode & 2 )
	{
		in_uint16_be ( s, *mcs_userid );
	}

	return ( s_check_end ( s ) );
}

// --

/* Send a CJrq message (ASN.1 PER) */
static void
mcs_send_cjrq ( U16 chanid )
{
	STREAM s;

	DEBUG_RDP5 ( ( "Sending CJRQ for channel #%d\n", chanid ) );

	s = iso_init ( 5 );

	out_uint8 ( s, ( MCS_CJRQ << 2 ) );

	out_uint16_be ( s, g_mcs_userid );

	out_uint16_be ( s, chanid );

	s_mark_end ( s );

	iso_send ( s );
}

// --

/* Expect a CJcf message (ASN.1 PER) */
static RD_BOOL
mcs_recv_cjcf ( void )
{
	U8	   opcode;
	U8	   result;
	STREAM s;

	s = iso_recv ( NULL );

	if ( ! s )
	{
		return ( False );
	}

	in_uint8 ( s, opcode );

	if ( ( opcode >> 2 ) != MCS_CJCF )
	{
		error ( "expected CJcf, got %d\n", opcode );

		return ( False );
	}

	in_uint8 ( s, result );

	if ( result != 0 )
	{
		error ( "CJrq: %d\n", result );

		return ( False );
	}

	in_uint8s ( s, 4 ); /* mcs_userid, req_chanid */

	if ( opcode & 2 )
	{
		in_uint8s ( s, 2 );
	} /* join_chanid */

	return ( s_check_end ( s ) );
}

// --

/* Initialise an MCS transport data packet */
STREAM
mcs_init ( int length )
{
	STREAM s;

	s = iso_init ( length + 8 );

	s_push_layer ( s, mcs_hdr, 8 );

	return ( s );
}

// --

/* Send an MCS transport data packet to a specific channel */
void
mcs_send_to_channel ( STREAM s, U16 channel )
{
	U16 length;

	s_pop_layer ( s, mcs_hdr );

	length = s->end - s->p - 8;
	length |= 0x8000;

	out_uint8 ( s, ( MCS_SDRQ << 2 ) );

	out_uint16_be ( s, g_mcs_userid );

	out_uint16_be ( s, channel );

	out_uint8 ( s, 0x70 ); /* flags */

	out_uint16_be ( s, length );

	iso_send ( s );
}

// --

/* Send an MCS transport data packet to the global channel */
void
mcs_send ( STREAM s )
{
	mcs_send_to_channel ( s, MCS_GLOBAL_CHANNEL );
}

// --

/* Receive an MCS transport data packet */
STREAM
mcs_recv ( U16 * channel, U8 * rdpver )
{
	U8	   opcode;
	U8	   appid;
	U8	   length;
	STREAM s;

	s = iso_recv ( rdpver );

	if ( ! s )
	{
		return ( NULL );
	}

	if ( rdpver != NULL )
	{
		if ( *rdpver != 3 )
		{
			return ( s );
		}
	}

	in_uint8 ( s, opcode );

	appid = opcode >> 2;

	if ( appid != MCS_SDIN )
	{
		if ( appid != MCS_DPUM )
		{
			error ( "expected data, got %d\n", opcode );
		}
		else
		{
			rd_trace ( "Server sent an MCS disconnect." );
		}

		return ( NULL );
	}

	in_uint8s ( s, 2 ); /* userid */

	in_uint16_be ( s, *channel );

	in_uint8s ( s, 1 ); /* flags */

	in_uint8 ( s, length );

	if ( length & 0x80 )
	{
		in_uint8s ( s, 1 );
	} /* second byte of length */

	return ( s );
}

// --

/* Establish a connection up to the MCS layer */
RD_BOOL
mcs_connect ( STREAM mcs_data )
{
	unsigned int i;

	mcs_send_connect_initial ( mcs_data );

	if ( ! mcs_recv_connect_response () )
	{
		rd_trace ( "MCS Connect Response failed." );

		goto error;
	}

	mcs_send_edrq ();

	mcs_send_aurq ();

	if ( ! mcs_recv_aucf ( &g_mcs_userid ) )
	{
		rd_trace ( "MCS Attach User failed." );

		goto error;
	}

	mcs_send_cjrq ( g_mcs_userid + MCS_USERCHANNEL_BASE );

	if ( ! mcs_recv_cjcf () )
	{
		rd_trace ( "MCS user channel join failed." );

		goto error;
	}

	mcs_send_cjrq ( MCS_GLOBAL_CHANNEL );

	if ( ! mcs_recv_cjcf () )
	{
		rd_trace ( "MCS global channel join failed." );

		goto error;
	}

	for ( i = 0; i < g_num_channels; i++ )
	{
		mcs_send_cjrq ( g_channels[i].mcs_id );

		if ( ! mcs_recv_cjcf () )
		{
			rd_trace ( "MCS virtual channel %u join failed.", (unsigned int)g_channels[i].mcs_id );

			goto error;
		}
	}

	return ( True );

error:
	iso_disconnect ();

	return ( False );
}

// --

/* Establish a connection up to the MCS layer */
RD_BOOL
mcs_reconnect ( char * server, STREAM mcs_data )
{
	unsigned int i;

	if ( ! iso_reconnect ( server ) )
	{
		return ( False );
	}

	mcs_send_connect_initial ( mcs_data );

	if ( ! mcs_recv_connect_response () )
	{
		goto error;
	}

	mcs_send_edrq ();

	mcs_send_aurq ();

	if ( ! mcs_recv_aucf ( &g_mcs_userid ) )
	{
		goto error;
	}

	mcs_send_cjrq ( g_mcs_userid + MCS_USERCHANNEL_BASE );

	if ( ! mcs_recv_cjcf () )
	{
		goto error;
	}

	mcs_send_cjrq ( MCS_GLOBAL_CHANNEL );

	if ( ! mcs_recv_cjcf () )
	{
		goto error;
	}

	for ( i = 0; i < g_num_channels; i++ )
	{
		mcs_send_cjrq ( g_channels[i].mcs_id );

		if ( ! mcs_recv_cjcf () )
		{
			goto error;
		}
	}

	return ( True );

error:
	iso_disconnect ();

	return ( False );
}

// --

/* Disconnect from the MCS layer */
void
mcs_disconnect ( void )
{
	iso_disconnect ();
}

// --

/* reset the state of the mcs layer */
void
mcs_reset_state ( void )
{
	g_mcs_userid = 0;

	iso_reset_state ();
}

// --
