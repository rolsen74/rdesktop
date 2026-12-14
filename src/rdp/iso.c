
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
   Protocol services - ISO layer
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
#include "ssl.h"

RD_BOOL g_nla;
const char *g_certsha256;
U32 g_rdp_security;

// --

/* Send a self-contained ISO PDU */
static void
iso_send_msg ( U8 code )
{
	STREAM s;

	s = tcp_init ( 11 );

	out_uint8 ( s, 3 ); /* version */

	out_uint8 ( s, 0 ); /* reserved */

	out_uint16_be ( s, 11 ); /* length */

	out_uint8 ( s, 6 ); /* hdrlen */

	out_uint8 ( s, code );

	out_uint16 ( s, 0 ); /* dst_ref */

	out_uint16 ( s, 0 ); /* src_ref */

	out_uint8 ( s, 0 ); /* class */

	s_mark_end ( s );

	tcp_send ( s );
}

// --

static void
iso_send_connection_request ( char * username )
{
	STREAM s;
	int	   length;

	length = 30 + strlen ( username ) + (g_nla ? 8 : 0);

	s = tcp_init ( length );

	out_uint8 ( s, 3 ); /* version */

	out_uint8 ( s, 0 ); /* reserved */

	out_uint16_be ( s, length ); /* length */

	out_uint8 ( s, length - 5 ); /* hdrlen */

	out_uint8 ( s, ISO_PDU_CR );

	out_uint16 ( s, 0 ); /* dst_ref */

	out_uint16 ( s, 0 ); /* src_ref */

	out_uint8 ( s, 0 ); /* class */

	out_uint8p ( s, "Cookie: mstshash=", strlen ( "Cookie: mstshash=" ) );

	out_uint8p ( s, username, strlen ( username ) );

	out_uint8 ( s, 0x0d ); /* Unknown */

	out_uint8 ( s, 0x0a ); /* Unknown */

	if ( g_nla )
	{
		out_uint8(s, 1); /* RDP_NEG_REQ */
		out_uint8(s, 0);
		out_uint16_le(s, 8);
		out_uint32_le(s, RDP_PROTOCOL_TLS | RDP_PROTOCOL_HYBRID | RDP_PROTOCOL_HYBRID_EX);
	}

	s_mark_end ( s );

	tcp_send ( s );
}

// --

/* Receive a message on the ISO layer, return code */
static STREAM
iso_recv_msg ( U8 * code, U8 * rdpver )
{
	STREAM s;
	U16	   length;
	U8	   version;

	s = tcp_recv ( NULL, 4 );

	if ( ! s )
	{
		return ( NULL );
	}

	in_uint8 ( s, version );

	if ( rdpver != NULL )
	{
		*rdpver = version;
	}

	if ( version == 3 )
	{
		in_uint8s ( s, 1 ); /* pad */

		in_uint16_be ( s, length );
	}
	else
	{
		in_uint8 ( s, length );

		if ( length & 0x80 )
		{
			length &= ~0x80;

			next_be ( s, length );
		}
	}

	if ( length < ( version == 3 ? 7 : 4 ) )
	{
		error ( "Bad packet header\n" );

		return ( NULL );
	}

	s = tcp_recv ( s, length - 4 );

	if ( ! s )
	{
		return ( NULL );
	}

	if ( version != 3 )
	{
		return ( s );
	}

	in_uint8s ( s, 1 ); /* hdrlen */

	in_uint8 ( s, *code );

	if ( *code == ISO_PDU_DT )
	{
		in_uint8s ( s, 1 ); /* eot */

		return ( s );
	}

	if ( s->end - s->p < 5 )
	{
		return ( NULL );
	}

	in_uint8s ( s, 5 ); /* dst_ref, src_ref, class */

	return ( s );
}

// --

/* Initialise ISO transport data packet */
STREAM
iso_init ( int length )
{
	STREAM s;

	s = tcp_init ( length + 7 );

	s_push_layer ( s, iso_hdr, 7 );

	return ( s );
}

// --

/* Send an ISO data PDU */
void
iso_send ( STREAM s )
{
	U16 length;

	s_pop_layer ( s, iso_hdr );

	length = s->end - s->p;

	out_uint8 ( s, 3 ); /* version */

	out_uint8 ( s, 0 ); /* reserved */

	out_uint16_be ( s, length );

	out_uint8 ( s, 2 ); /* hdrlen */

	out_uint8 ( s, ISO_PDU_DT ); /* code */

	out_uint8 ( s, 0x80 ); /* eot */

	tcp_send ( s );
}

// --

/* Receive ISO transport data packet */
STREAM
iso_recv ( U8 * rdpver )
{
	STREAM s;
	U8	   code;

	code = 0;

	s = iso_recv_msg ( &code, rdpver );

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

	if ( code != ISO_PDU_DT )
	{
		error ( "expected DT, got 0x%x\n", code );

		return ( NULL );
	}

	return ( s );
}

// --

/* Establish a connection up to the ISO layer */
RD_BOOL
iso_connect ( char * server, char * username, const char *domain, const char *password )
{
	SSL *tls;
	STREAM reply;
	U32 status;
	U16 length;
	U8 code;
	U8 type;
	U8 result[4];

	code = 0;
	g_rdp_security = 0;

	if ( ! tcp_connect ( server ) )
	{
		return ( False );
	}

	rd_trace ( "Negotiating the RDP connection." );

	iso_send_connection_request ( username );

	reply = iso_recv_msg ( &code, NULL );

	if ( ( ! reply ) || ( code != ISO_PDU_CC ) )
	{
		error ( "The server did not confirm the RDP connection%s.\n",
			g_nla ? " before TLS certificate verification" : "" );

		goto error;
	}

	if ( g_nla )
	{
		if ( reply->end - reply->p != 8 )
		{
			error("The server did not negotiate NLA.\n");

			goto error;
		}

		in_uint8(reply, type);
		in_uint8s(reply, 1);
		in_uint16_le(reply, length);
		in_uint32_le(reply, status);

		if ( ( type != 2 ) || ( length != 8 ) ||
		     ( ( status != RDP_PROTOCOL_HYBRID ) && ( status != RDP_PROTOCOL_HYBRID_EX ) ) )
		{
			error("The server did not select CredSSP (RDP negotiation code 0x%08lx).\n", (unsigned long)status);

			goto error;
		}

		rd_trace ( "Establishing TLS and checking the server certificate." );

		tls = tcp_start_tls ( server, g_certsha256 );

		if ( ( ! tls ) || ( ! credssp_connect(tls, server, username, domain, password) ) )
		{
			goto error;
		}

		if ( status == RDP_PROTOCOL_HYBRID_EX )
		{
			if ( ( ! tcp_tls_read(result, sizeof(result)) ) ||
			     ( result[0] | result[1] | result[2] | result[3] ) )
			{
				error("Windows denied RDP session authorization.\n");

				goto error;
			}
		}

		g_rdp_security = status;

		rd_trace ( "NLA authentication complete." );
	}

	return ( True );

error:
	tcp_disconnect ();

	tcp_reset_state ();

	return ( False );
}

// --

/* Establish a reconnection up to the ISO layer */
RD_BOOL
iso_reconnect ( char * server )
{
	U8 code;

	code = 0;

	if ( ! tcp_connect ( server ) )
	{
		return ( False );
	}

	iso_send_msg ( ISO_PDU_CR );

	if ( iso_recv_msg ( &code, NULL ) == NULL )
	{
		goto error;
	}

	if ( code != ISO_PDU_CC )
	{
		error ( "expected CC, got 0x%x\n", code );

		goto error;
	}

	return ( True );

error:
	tcp_disconnect ();

	tcp_reset_state ();

	return ( False );
}

// --

/* Disconnect from the ISO layer */
void
iso_disconnect ( void )
{
	iso_send_msg ( ISO_PDU_DR );

	tcp_disconnect ();

	tcp_reset_state ();
}

// --

/* reset the state to support reconnecting */
void
iso_reset_state ( void )
{
	tcp_reset_state ();
}

// --
