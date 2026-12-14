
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
   Protocol services - TCP layer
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

#include <unistd.h>		 /* select read write close */
#include <sys/socket.h>	 /* socket connect setsockopt */
#include <sys/time.h>	 /* timeval */
#include <netdb.h>		 /* gethostbyname */
#include <netinet/in.h>	 /* sockaddr_in */
#include <netinet/tcp.h> /* TCP_NODELAY */
#include <arpa/inet.h>	 /* inet_addr */
#include <errno.h>		 /* errno */

#include "rdesktop.h"
#include "ssl.h"
#include <openssl/err.h>

#include <strings.h>

#include <proto/bsdsocket.h>
#define TCP_CLOSE( _sck ) CloseSocket ( _sck )
#define TCP_STRERROR	  strerror ( errno )
#define TCP_BLOCKS		  ( errno == EWOULDBLOCK )

#ifndef INADDR_NONE
#define INADDR_NONE ( (unsigned long)-1 )
#endif

#ifdef WITH_SCARD
#define STREAM_COUNT 8
#else
#define STREAM_COUNT 1
#endif

static int			 g_sock = -1;
static SSL_CTX *g_tls_context;
static SSL *g_tls;
static struct stream g_in;
static struct stream g_out[STREAM_COUNT];
int					 g_tcp_port_rdp = TCP_PORT_RDP;

// --

/* wait till socket is ready to write or timeout */
static RD_BOOL
tcp_can_send ( int sck, int millis )
{
	struct timeval time;

	fd_set wfds;
	int	   sel_count;

	time.tv_sec	 = millis / 1000;
	time.tv_usec = ( millis * 1000 ) % 1000000;

	FD_ZERO ( &wfds );

	FD_SET ( sck, &wfds );

	sel_count = select ( sck + 1, 0, &wfds, 0, &time );

	if ( sel_count > 0 )
	{
		return ( True );
	}

	return ( False );
}

// --

/* Initialise TCP transport data packet */
STREAM
tcp_init ( U32 maxlen )
{
	static int cur_stream_id = 0;
	STREAM	   result;

	result = NULL;

#ifdef WITH_SCARD
	scard_lock ( SCARD_LOCK_TCP );
#endif
	result		  = &g_out[cur_stream_id];
	cur_stream_id = ( cur_stream_id + 1 ) % STREAM_COUNT;

	if ( maxlen > result->size )
	{
		result->data = (U8 *)xrealloc ( result->data, maxlen );

		result->size = maxlen;
	}

	result->p	= result->data;
	result->end = result->data + result->size;
#ifdef WITH_SCARD
	scard_unlock ( SCARD_LOCK_TCP );
#endif
	return ( result );
}

// --

/* Exact SHA-256 pin for private or self-signed RDP certificates. */
static RD_BOOL
tcp_tls_pin( SSL *tls, const char *fingerprint )
{
	static const char hex[] = "0123456789abcdef";
	X509 *cert;
	char presented[65];
	U8 hash[32];
	unsigned int length;
	size_t i;
	RD_BOOL ok;

	cert = SSL_get1_peer_certificate ( tls );

	if ( ! cert )
	{
		error ( "The server did not present an RDP TLS certificate.\n" );

		return ( False );
	}

	ok = X509_digest ( cert, EVP_sha256 (), hash, &length );

	X509_free ( cert );

	if ( ( ! ok ) || ( length != sizeof ( hash ) ) )
	{
		error ( "Could not compute the RDP certificate's SHA-256 fingerprint.\n" );

		return ( False );
	}

	for ( i = 0; i < sizeof ( hash ); ++i )
	{
		presented[2 * i] = hex[hash[i] >> 4];
		presented[2 * i + 1] = hex[hash[i] & 15];
	}

	presented[sizeof ( presented ) - 1] = '\0';

	if ( strcasecmp ( fingerprint, presented ) )
	{
		error ( "RDP certificate mismatch (CERTSHA256).\nConfigured: %s\nServer: %s\nVerify the fingerprint on the Windows PC.\n",
			fingerprint, presented );

		return ( False );
	}

	return ( True );
}

// --

SSL *
tcp_start_tls( char *server, const char *fingerprint )
{
	struct timeval timeout;

	X509_VERIFY_PARAM *verify;
	RD_BOOL ip_address;

	timeout.tv_sec = 15;
	timeout.tv_usec = 0;

	if ( ( setsockopt(g_sock, SOL_SOCKET, SO_RCVTIMEO, &timeout, sizeof(timeout)) < 0 ) ||
	     ( setsockopt(g_sock, SOL_SOCKET, SO_SNDTIMEO, &timeout, sizeof(timeout)) < 0 ) )
	{
		error("Could not set TLS socket timeouts.\n");

		return ( NULL );
	}

	g_tls_context = SSL_CTX_new(TLS_client_method());

	if ( ( ! g_tls_context ) || ( ! SSL_CTX_set_min_proto_version(g_tls_context, TLS1_2_VERSION) ) )
	{
		error("Could not initialize the RDP TLS context.\n");

		return ( NULL );
	}

	if ( ! fingerprint )
	{
		if ( ! SSL_CTX_set_default_verify_paths(g_tls_context) )
		{
			error("Could not load the AmiSSL trusted certificate store.\n");

			return ( NULL );
		}

		SSL_CTX_set_verify(g_tls_context, SSL_VERIFY_PEER, NULL);
	}

	g_tls = SSL_new(g_tls_context);

	if ( ( ! g_tls ) || ( ! SSL_set_fd(g_tls, g_sock) ) )
	{
		error("Could not attach the RDP connection to AmiSSL.\n");

		return ( NULL );
	}

	ip_address = ( inet_addr(server) != INADDR_NONE ) || ( strchr(server, ':') != NULL );

	if ( ( ! ip_address ) && ( ! SSL_set_tlsext_host_name(g_tls, server) ) )
	{
		error("Could not set the RDP TLS server name.\n");

		return ( NULL );
	}

	if ( ! fingerprint )
	{
		verify = SSL_get0_param(g_tls);

		if ( ! (ip_address ? X509_VERIFY_PARAM_set1_ip_asc(verify, server) :
			X509_VERIFY_PARAM_set1_host(verify, server, 0)) )
		{
			error("Could not configure RDP TLS server identity verification.\n");

			return ( NULL );
		}
	}

	if ( SSL_connect(g_tls) != 1 )
	{
		if ( SSL_get_verify_result(g_tls) != X509_V_OK )
		{
			error("The RDP TLS certificate could not be verified. Use CERTSHA256 with a verified certificate fingerprint.\n");
		}
		else
		{
			error("Could not establish RDP TLS.\n");
		}

		return ( NULL );
	}

	if ( ( fingerprint ) && ( ! tcp_tls_pin ( g_tls, fingerprint ) ) )
	{
		return ( NULL );
	}

	return ( g_tls );
}

// --

RD_BOOL
tcp_tls_read( U8 *data, size_t length )
{
	size_t received;

	while( length )
	{
		if ( SSL_read_ex(g_tls, data, length, &received) != 1 )
		{
			return ( False );
		}

		data += received;
		length -= received;
	}

	return ( True );
}

// --

static void
tcp_trace_tls_error ( const char * operation, int result, int sys_error )
{
	int ssl_error;
	const char * reason;

	ssl_error = SSL_get_error ( g_tls, result );

	reason = ERR_reason_error_string ( ERR_peek_error () );

	rd_trace ( "TLS %s failed (SSL error %d, socket error %d%s%s).", operation, ssl_error, sys_error,
		reason ? ", " : "", reason ? reason : "" );
}

// --

RD_BOOL
tcp_tls_write( const U8 *data, size_t length )
{
	size_t sent;
	int result;

	ERR_clear_error ();

	errno = 0;

	result = SSL_write_ex ( g_tls, data, length, &sent );

	if ( result != 1 )
	{
		tcp_trace_tls_error ( "write", result, errno );

		return ( False );
	}

	return ( sent == length );
}

// --

/* Send TCP transport data packet */
void
tcp_send ( STREAM s )
{
	int length;
	int sent;
	int total;

	length = s->end - s->data;
	total  = 0;

	if ( g_tls )
	{
		if ( ! tcp_tls_write(s->data, length) )
		{
			error("RDP TLS write failed.\n");
		}

		return;
	}

#ifdef WITH_SCARD
	scard_lock ( SCARD_LOCK_TCP );
#endif
	while ( total < length )
	{
		sent = send ( g_sock, s->data + total, length - total, 0 );

		if ( sent <= 0 )
		{
			if ( ( sent == -1 ) && ( TCP_BLOCKS ) )
			{
				tcp_can_send ( g_sock, 100 );

				sent = 0;
			}
			else
			{
				error ( "send: %s\n", TCP_STRERROR );

				return;
			}
		}

		total += sent;
	}
#ifdef WITH_SCARD
	scard_unlock ( SCARD_LOCK_TCP );
#endif
}

// --

/* Receive a message on the TCP layer */
STREAM
tcp_recv ( STREAM s, U32 length )
{
	U32 new_length;
	U32 end_offset;
	U32 p_offset;
	int rcvd;
	int socket_error;
	const char * reason;

	rcvd = 0;

	if ( ! s )
	{
		/* read into "new" stream */
		if ( length > g_in.size )
		{
			g_in.data = (U8 *)xrealloc ( g_in.data, length );

			g_in.size = length;
		}

		g_in.end = g_in.p = g_in.data;
		s				  = &g_in;
	}
	else
	{
		/* append to existing stream */
		new_length = ( s->end - s->data ) + length;

		if ( new_length > s->size )
		{
			p_offset   = s->p - s->data;
			end_offset = s->end - s->data;

			s->data = (U8 *)xrealloc ( s->data, new_length );

			s->size = new_length;
			s->p	= s->data + p_offset;
			s->end	= s->data + end_offset;
		}
	}

	while ( length > 0 )
	{
		if ( ( ( ! g_tls ) || ( ! SSL_pending(g_tls) ) ) && ( ! ui_select ( g_sock ) ) )
		/* User quit */
		{
			return ( NULL );
		}

		if ( g_tls )
		{
			ERR_clear_error ();

			errno = 0;

			rcvd = SSL_read ( g_tls, s->end, length );

			if ( rcvd <= 0 )
			{
				tcp_trace_tls_error ( "read", rcvd, errno );

				error("RDP TLS connection closed or read failed.\n");

				return ( NULL );
			}
		}
		else
		{
			rcvd = recv ( g_sock, s->end, length, 0 );
		}

		if ( rcvd < 0 )
		{
			socket_error = Errno ();

			if ( socket_error == EWOULDBLOCK )
			{
				rcvd = 0;
			}
			else
			{
				reason = strerror ( socket_error );

				if ( ( reason ) && ( *reason ) )
				{
					error ( "TCP receive failed (socket error %d: %s).\n", socket_error, reason );
				}
				else
				{
					error ( "TCP receive failed (socket error %d).\n", socket_error );
				}

				return ( NULL );
			}
		}
		else if ( rcvd == 0 )
		{
			error ( "The server closed the TCP connection.\n" );

			return ( NULL );
		}

		s->end += rcvd;
		length -= rcvd;
	}

	return ( s );
}

// --

/* Establish a connection on the TCP layer */
RD_BOOL
tcp_connect ( char * server )
{
	socklen_t option_len;
	U32		  option_value;
	int		  i;

#ifdef IPv6

	struct addrinfo	  hints;
	struct addrinfo * res;
	struct addrinfo * ressave;

	int	 n;
	char tcp_port_rdp_s[10];

	snprintf ( tcp_port_rdp_s, 10, "%d", g_tcp_port_rdp );

	memset ( &hints, 0, sizeof ( struct addrinfo ) );

	hints.ai_family	  = AF_UNSPEC;
	hints.ai_socktype = SOCK_STREAM;

	if ( n = getaddrinfo ( server, tcp_port_rdp_s, &hints, &res ) )
	{
		error ( "getaddrinfo: %s\n", gai_strerror ( n ) );

		return ( False );
	}

	ressave = res;
	g_sock	= -1;

	while ( res )
	{
		g_sock = socket ( res->ai_family, res->ai_socktype, res->ai_protocol );

		if ( ! ( g_sock < 0 ) )
		{
			if ( connect ( g_sock, res->ai_addr, res->ai_addrlen ) == 0 )
			{
				break;
			}

			TCP_CLOSE ( g_sock );

			g_sock = -1;
		}

		res = res->ai_next;
	}

	freeaddrinfo ( ressave );

	if ( g_sock == -1 )
	{
		error ( "%s: unable to connect\n", server );

		return ( False );
	}

#else /* no IPv6 support */

	struct hostent *   nslookup;
	struct sockaddr_in servaddr;

	if ( ( nslookup = gethostbyname ( server ) ) != NULL )
	{
		memcpy ( &servaddr.sin_addr, nslookup->h_addr, sizeof ( servaddr.sin_addr ) );
	}
	else if ( ( servaddr.sin_addr.s_addr = inet_addr ( server ) ) == INADDR_NONE )
	{
		error ( "%s: unable to resolve host\n", server );

		return ( False );
	}

	if ( ( g_sock = socket ( AF_INET, SOCK_STREAM, 0 ) ) < 0 )
	{
		error ( "socket: %s\n", TCP_STRERROR );

		return ( False );
	}

	servaddr.sin_family = AF_INET;

	servaddr.sin_port = htons ( (U16)g_tcp_port_rdp );

	if ( connect ( g_sock, (struct sockaddr *)&servaddr, sizeof ( struct sockaddr ) ) < 0 )
	{
		error ( "connect: %s\n", TCP_STRERROR );

		TCP_CLOSE ( g_sock );

		return ( False );
	}

#endif /* IPv6 */

	option_value = 1;
	option_len	 = sizeof ( option_value );

	setsockopt ( g_sock, IPPROTO_TCP, TCP_NODELAY, (void *)&option_value, option_len );
	/* receive buffer must be a least 16 K */
	if ( getsockopt ( g_sock, SOL_SOCKET, SO_RCVBUF, (void *)&option_value, &option_len ) == 0 )
	{
		if ( option_value < ( 1024 * 16 ) )
		{
			option_value = 1024 * 16;
			option_len	 = sizeof ( option_value );

			setsockopt ( g_sock, SOL_SOCKET, SO_RCVBUF, (void *)&option_value, option_len );
		}
	}

	g_in.size = 4096;

	g_in.data = (U8 *)xmalloc ( g_in.size );

	for ( i = 0; i < STREAM_COUNT; i++ )
	{
		g_out[i].size = 4096;

		g_out[i].data = (U8 *)xmalloc ( g_out[i].size );
	}

	return ( True );
}

// --

/* Disconnect on the TCP layer */
void
tcp_disconnect ( void )
{
	SSL_free(g_tls);

	SSL_CTX_free(g_tls_context);

	g_tls = NULL;
	g_tls_context = NULL;

	if ( g_sock >= 0 )
	{
		TCP_CLOSE ( g_sock );

		g_sock = -1;
	}
}

// --

char *
tcp_get_address ()
{
	static char		   ipaddr[32];
	struct sockaddr_in sockaddr;

	socklen_t len;

	len = sizeof ( sockaddr );

	if ( getsockname ( g_sock, (struct sockaddr *)&sockaddr, &len ) == 0 )
	{
		U8 * ip;

		ip = (U8 *)&sockaddr.sin_addr;

		sprintf ( ipaddr, "%d.%d.%d.%d", ip[0], ip[1], ip[2], ip[3] );
	}
	else
	{
		strcpy ( ipaddr, "127.0.0.1" );
	}

	return ( ipaddr );
}

/* reset the state of the tcp layer */
// --

/* Support for Session Directory */
void
tcp_reset_state ( void )
{
	int i;

	g_sock = -1; /* reset socket */

	/* Clear the incoming stream */
	if ( g_in.data != NULL )
	{
		xfree ( g_in.data );
	}

	g_in.p			 = NULL;
	g_in.end		 = NULL;
	g_in.data		 = NULL;
	g_in.size		 = 0;
	g_in.iso_hdr	 = NULL;
	g_in.mcs_hdr	 = NULL;
	g_in.sec_hdr	 = NULL;
	g_in.rdp_hdr	 = NULL;
	g_in.channel_hdr = NULL;

	/* Clear the outgoing stream(s) */
	for ( i = 0; i < STREAM_COUNT; i++ )
	{
		if ( g_out[i].data != NULL )
		{
			xfree ( g_out[i].data );
		}

		g_out[i].p			 = NULL;
		g_out[i].end		 = NULL;
		g_out[i].data		 = NULL;
		g_out[i].size		 = 0;
		g_out[i].iso_hdr	 = NULL;
		g_out[i].mcs_hdr	 = NULL;
		g_out[i].sec_hdr	 = NULL;
		g_out[i].rdp_hdr	 = NULL;
		g_out[i].channel_hdr = NULL;
	}
}

// --
