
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
   Secure sockets abstraction layer
   Copyright (C) Matthew Chapman 1999-2007
   Copyright (C) Jay Sorg 2006-2007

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

#ifndef _SSL_H
#define _SSL_H

#include <openssl/opensslv.h>
#if ! defined( OPENSSL_VERSION_MAJOR ) || OPENSSL_VERSION_MAJOR < 4
#error RDesktop requires the AmiSSL v6 or newer SDK.
#endif

#include <proto/amissl.h>
#include <openssl/bn.h>
#include <openssl/x509v3.h>

typedef EVP_CIPHER_CTX * SSL_RC4;
typedef EVP_MD_CTX *	 SSL_SHA1;
typedef EVP_MD_CTX *	 SSL_MD5;
typedef EVP_PKEY		 SSL_RKEY;

#define SSL_CERT X509

RD_BOOL	   ssl_init ( void );
void	   ssl_deinit ( void );
void	   ssl_sha1_init ( SSL_SHA1 * sha1 );
void	   ssl_sha1_update ( SSL_SHA1 * sha1, U8 * data, U32 len );
void	   ssl_sha1_final ( SSL_SHA1 * sha1, U8 * out_data );
void	   ssl_md5_init ( SSL_MD5 * md5 );
void	   ssl_md5_update ( SSL_MD5 * md5, U8 * data, U32 len );
void	   ssl_md5_final ( SSL_MD5 * md5, U8 * out_data );
void	   ssl_rc4_set_key ( SSL_RC4 * rc4, U8 * key, U32 len );
void	   ssl_rc4_crypt ( SSL_RC4 * rc4, U8 * in_data, U8 * out_data, U32 len );
void	   ssl_rc4_free ( SSL_RC4 * rc4 );
void	   ssl_rsa_encrypt ( U8 * out, U8 * in, int len, U32 modulus_size, U8 * modulus, U8 * exponent );
SSL_CERT * ssl_cert_read ( U8 * data, U32 len );
void	   ssl_cert_free ( SSL_CERT * cert );
SSL_RKEY * ssl_cert_to_rkey ( SSL_CERT * cert, U32 * key_len );
RD_BOOL	   ssl_certs_ok ( SSL_CERT * server_cert, SSL_CERT * cacert );
int		   ssl_cert_print_fp ( FILE * fp, SSL_CERT * cert );
void	   ssl_rkey_free ( SSL_RKEY * rkey );
int		   ssl_rkey_get_exp_mod ( SSL_RKEY * rkey, U8 * exponent, U32 max_exp_len, U8 * modulus, U32 max_mod_len );
RD_BOOL	   ssl_sig_ok ( U8 * exponent, U32 exp_len, U8 * modulus, U32 mod_len, U8 * signature, U32 sig_len );


SSL *tcp_start_tls( char *server, const char *fingerprint );
RD_BOOL tcp_tls_read( U8 *data, size_t length );
RD_BOOL tcp_tls_write( const U8 *data, size_t length );
RD_BOOL credssp_connect( SSL *tls, const char *server, const char *user, const char *domain, const char *password );

#endif
