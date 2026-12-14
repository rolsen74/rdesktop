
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
   RDP licensing negotiation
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

extern char g_username[64];
extern char g_hostname[16];

static U8 g_licence_key[16];
static U8 g_licence_sign_key[16];

RD_BOOL g_licence_issued = False;

// --

/* Generate a session key and RC4 keys, given client and server randoms */
static void
licence_generate_keys ( U8 * client_random, U8 * server_random, U8 * pre_master_secret )
{
	U8 master_secret[48];
	U8 key_block[48];

	/* Generate master secret and then key material */
	sec_hash_48 ( master_secret, pre_master_secret, client_random, server_random, 'A' );

	sec_hash_48 ( key_block, master_secret, server_random, client_random, 'A' );

	/* Store first 16 bytes of session key as MAC secret */
	memcpy ( g_licence_sign_key, key_block, 16 );

	/* Generate RC4 key from next 16 bytes */
	sec_hash_16 ( g_licence_key, &key_block[16], client_random, server_random );
}

// --

static void
licence_generate_hwid ( U8 * hwid )
{
	buf_out_uint32 ( hwid, 2 );

	strncpy ( (char *)( hwid + 4 ), g_hostname, LICENCE_HWID_SIZE - 4 );
}

// --

/* Present an existing licence to the server */
static void
licence_present ( U8 * client_random, U8 * rsa_data, U8 * licence_data, int licence_size, U8 * hwid, U8 * signature )
{
	U32	   sec_flags;
	U16	   length;
	STREAM s;

	sec_flags = SEC_LICENCE_NEG;
	length
		= 16 + SEC_RANDOM_SIZE + SEC_MODULUS_SIZE + SEC_PADDING_SIZE + licence_size + LICENCE_HWID_SIZE + LICENCE_SIGNATURE_SIZE;

	s = sec_init ( sec_flags, length + 4 );

	out_uint8 ( s, LICENCE_TAG_PRESENT );

	out_uint8 ( s, 2 ); /* version */

	out_uint16_le ( s, length );

	out_uint32_le ( s, 1 );

	out_uint16 ( s, 0 );

	out_uint16_le ( s, 0x0201 );

	out_uint8p ( s, client_random, SEC_RANDOM_SIZE );

	out_uint16 ( s, 0 );

	out_uint16_le ( s, ( SEC_MODULUS_SIZE + SEC_PADDING_SIZE ) );

	out_uint8p ( s, rsa_data, SEC_MODULUS_SIZE );

	out_uint8s ( s, SEC_PADDING_SIZE );

	out_uint16_le ( s, 1 );

	out_uint16_le ( s, licence_size );

	out_uint8p ( s, licence_data, licence_size );

	out_uint16_le ( s, 1 );

	out_uint16_le ( s, LICENCE_HWID_SIZE );

	out_uint8p ( s, hwid, LICENCE_HWID_SIZE );

	out_uint8p ( s, signature, LICENCE_SIGNATURE_SIZE );

	s_mark_end ( s );

	sec_send ( s, sec_flags );
}

// --

/* Send a licence request packet */
static void
licence_send_request ( U8 * client_random, U8 * rsa_data, char * user, char * host )
{
	U32	   sec_flags;
	U16	   userlen;
	U16	   hostlen;
	U16	   length;
	STREAM s;

	sec_flags = SEC_LICENCE_NEG;
	userlen	  = strlen ( user ) + 1;
	hostlen	  = strlen ( host ) + 1;
	length	  = 128 + userlen + hostlen;

	s = sec_init ( sec_flags, length + 2 );

	out_uint8 ( s, LICENCE_TAG_REQUEST );

	out_uint8 ( s, 2 ); /* version */

	out_uint16_le ( s, length );

	out_uint32_le ( s, 1 );

	out_uint16 ( s, 0 );

	out_uint16_le ( s, 0xff01 );

	out_uint8p ( s, client_random, SEC_RANDOM_SIZE );

	out_uint16 ( s, 0 );

	out_uint16_le ( s, ( SEC_MODULUS_SIZE + SEC_PADDING_SIZE ) );

	out_uint8p ( s, rsa_data, SEC_MODULUS_SIZE );

	out_uint8s ( s, SEC_PADDING_SIZE );

	out_uint16_le ( s, LICENCE_TAG_USER );

	out_uint16_le ( s, userlen );

	out_uint8p ( s, user, userlen );

	out_uint16_le ( s, LICENCE_TAG_HOST );

	out_uint16_le ( s, hostlen );

	out_uint8p ( s, host, hostlen );

	s_mark_end ( s );

	sec_send ( s, sec_flags );
}

// --

/* Process a licence demand packet */
static void
licence_process_demand ( STREAM s )
{
	U8		null_data[SEC_MODULUS_SIZE];
	U8 *	server_random;
	U8		signature[LICENCE_SIGNATURE_SIZE];
	U8		hwid[LICENCE_HWID_SIZE];
	U8 *	licence_data;
	int		licence_size;
	SSL_RC4 crypt_key;

	/* Retrieve the server random from the incoming packet */
	if ( s->end - s->p < SEC_RANDOM_SIZE )
	{
		return;
	}

	in_uint8p ( s, server_random, SEC_RANDOM_SIZE );

	/* We currently use null client keys. This is a bit naughty but, hey,
	   the security of licence negotiation isn't exactly paramount. */
	memset ( null_data, 0, sizeof ( null_data ) );

	licence_generate_keys ( null_data, server_random, null_data );

	licence_size = load_licence ( &licence_data );

	if ( licence_size > 0 )
	{
		/* Generate a signature for the HWID buffer */
		licence_generate_hwid ( hwid );

		sec_sign ( signature, 16, g_licence_sign_key, 16, hwid, sizeof ( hwid ) );

		/* Now encrypt the HWID */
		ssl_rc4_set_key ( &crypt_key, g_licence_key, 16 );

		ssl_rc4_crypt ( &crypt_key, hwid, hwid, sizeof ( hwid ) );

		ssl_rc4_free ( &crypt_key );

		licence_present ( null_data, null_data, licence_data, licence_size, hwid, signature );

		xfree ( licence_data );

		return;
	}

	licence_send_request ( null_data, null_data, g_username, g_hostname );
}

// --

/* Send an authentication response packet */
static void
licence_send_authresp ( U8 * token, U8 * crypt_hwid, U8 * signature )
{
	U32	   sec_flags;
	U16	   length;
	STREAM s;

	sec_flags = SEC_LICENCE_NEG;
	length	  = 58;

	s = sec_init ( sec_flags, length + 2 );

	out_uint8 ( s, LICENCE_TAG_AUTHRESP );

	out_uint8 ( s, 2 ); /* version */

	out_uint16_le ( s, length );

	out_uint16_le ( s, 1 );

	out_uint16_le ( s, LICENCE_TOKEN_SIZE );

	out_uint8p ( s, token, LICENCE_TOKEN_SIZE );

	out_uint16_le ( s, 1 );

	out_uint16_le ( s, LICENCE_HWID_SIZE );

	out_uint8p ( s, crypt_hwid, LICENCE_HWID_SIZE );

	out_uint8p ( s, signature, LICENCE_SIGNATURE_SIZE );

	s_mark_end ( s );

	sec_send ( s, sec_flags );
}

// --

/* Parse an authentication request packet */
static RD_BOOL
licence_parse_authreq ( STREAM s, U8 ** token, U8 ** signature )
{
	U16 tokenlen;

	if ( s->end - s->p < 8 )
	{
		return ( False );
	}

	in_uint8s ( s, 6 ); /* unknown: f8 3d 15 00 04 f6 */

	in_uint16_le ( s, tokenlen );

	if ( tokenlen != LICENCE_TOKEN_SIZE )
	{
		error ( "token len %d\n", tokenlen );

		return ( False );
	}

	if ( s->end - s->p != tokenlen + LICENCE_SIGNATURE_SIZE )
	{
		return ( False );
	}

	in_uint8p ( s, *token, tokenlen );

	in_uint8p ( s, *signature, LICENCE_SIGNATURE_SIZE );

	return ( s_check_end ( s ) );
}

// --

/* Process an authentication request packet */
static void
licence_process_authreq ( STREAM s )
{
	U8 * in_token;
	U8 * in_sig;

	in_token = NULL;

	U8		out_token[LICENCE_TOKEN_SIZE];
	U8		decrypt_token[LICENCE_TOKEN_SIZE];
	U8		hwid[LICENCE_HWID_SIZE];
	U8		crypt_hwid[LICENCE_HWID_SIZE];
	U8		sealed_buffer[LICENCE_TOKEN_SIZE + LICENCE_HWID_SIZE];
	U8		out_sig[LICENCE_SIGNATURE_SIZE];
	SSL_RC4 crypt_key;

	/* Parse incoming packet and save the encrypted token */
	if ( ! licence_parse_authreq ( s, &in_token, &in_sig ) )
	{
		return;
	}

	memcpy ( out_token, in_token, LICENCE_TOKEN_SIZE );

	/* Decrypt the token. It should read TEST in Unicode. */
	ssl_rc4_set_key ( &crypt_key, g_licence_key, 16 );

	ssl_rc4_crypt ( &crypt_key, in_token, decrypt_token, LICENCE_TOKEN_SIZE );

	ssl_rc4_free ( &crypt_key );

	/* Generate a signature for a buffer of token and HWID */
	licence_generate_hwid ( hwid );

	memcpy ( sealed_buffer, decrypt_token, LICENCE_TOKEN_SIZE );

	memcpy ( sealed_buffer + LICENCE_TOKEN_SIZE, hwid, LICENCE_HWID_SIZE );

	sec_sign ( out_sig, 16, g_licence_sign_key, 16, sealed_buffer, sizeof ( sealed_buffer ) );

	/* Now encrypt the HWID */
	ssl_rc4_set_key ( &crypt_key, g_licence_key, 16 );

	ssl_rc4_crypt ( &crypt_key, hwid, crypt_hwid, LICENCE_HWID_SIZE );

	ssl_rc4_free ( &crypt_key );

	licence_send_authresp ( out_token, crypt_hwid, out_sig );
}

// --

/* Process an licence issue packet */
static void
licence_process_issue ( STREAM s )
{
	struct stream blob;

	SSL_RC4 crypt_key;
	U32		length;
	U16		check;
	int		i;

	if ( s->end - s->p < 4 )
	{
		return;
	}

	in_uint8s ( s, 2 ); /* 3d 45 - unknown */

	in_uint16_le ( s, length );

	if ( ( length < 4 ) || ( length > (size_t)( s->end - s->p ) ) )
	{
		return;
	}

	blob	 = *s;
	blob.end = blob.p + length;

	ssl_rc4_set_key ( &crypt_key, g_licence_key, 16 );

	ssl_rc4_crypt ( &crypt_key, s->p, s->p, length );

	ssl_rc4_free ( &crypt_key );

	in_uint16_le ( &blob, check );

	if ( check != 0 )
	{
		return;
	}

	in_uint8s ( &blob, 2 ); /* pad */

	/* advance to fourth string */
	length = 0;

	for ( i = 0; i < 4; i++ )
	{
		in_uint8s ( &blob, length );

		if ( blob.end - blob.p < 4 )
		{
			return;
		}

		in_uint32_le ( &blob, length );

		if ( length > (size_t)( blob.end - blob.p ) )
		{
			return;
		}
	}

	g_licence_issued = True;

	rd_trace ( "Server issued an RDP license." );

	save_licence ( blob.p, length );
}

// --

/* Process the result and its error information blob. */
static void
licence_process_result ( STREAM s, U16 length )
{
	U32 status;
	U32 transition;
	U16 blob_length;

	/* Length includes the four-byte licensing preamble. */
	if ( ( length < 16 ) || ( length - 4 > s->end - s->p ) )
	{
		rd_trace ( "Invalid RDP licensing result length." );

		return;
	}

	in_uint32_le ( s, status );

	in_uint32_le ( s, transition );

	in_uint8s ( s, 2 ); /* error blob type */

	in_uint16_le ( s, blob_length );

	if ( blob_length != length - 16 )
	{
		rd_trace ( "Invalid RDP licensing error info length." );

		return;
	}

	if ( ( status == LICENCE_STATUS_VALID_CLIENT ) && ( transition == LICENCE_ST_NO_TRANSITION ) )
	{
		g_licence_issued = True;

		rd_trace ( "Server accepted RDP licensing." );
	}
	else
	{
		rd_trace ( "Server licensing result 0x%08lx (transition 0x%08lx).",
			(unsigned long)status, (unsigned long)transition );
	}
}

// --

/* Process a licence packet */
void
licence_process ( STREAM s )
{
	U8	tag;
	U16 length;

	if ( s->end - s->p < 4 )
	{
		rd_trace ( "Truncated RDP licensing preamble." );

		return;
	}

	in_uint8 ( s, tag );

	in_uint8s ( s, 1 ); /* version */

	in_uint16_le ( s, length );

	switch ( tag )
	{
		case LICENCE_TAG_DEMAND:
			licence_process_demand ( s );

			break;

		case LICENCE_TAG_AUTHREQ:
			licence_process_authreq ( s );

			break;

		case LICENCE_TAG_ISSUE:
			licence_process_issue ( s );

			break;

		case LICENCE_TAG_RESULT:
			licence_process_result ( s, length );

			break;

		case LICENCE_TAG_REISSUE:
			break;

		default:
			unimpl ( "licence tag 0x%x\n", tag );
	}
}

// --
