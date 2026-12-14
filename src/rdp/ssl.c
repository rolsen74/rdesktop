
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

#include "rdesktop.h"
#include "ssl.h"

#include <limits.h>

#include <openssl/core_names.h>
#include <openssl/provider.h>

static OSSL_PROVIDER * ssl_legacy_provider;
static EVP_CIPHER *	   ssl_rc4_cipher;

// --

RD_BOOL
ssl_init ( void )
{
	if ( ssl_rc4_cipher )
	{
		return ( True );
	}

	/* Standard RDP security uses RC4 from the OpenSSL legacy provider. */
	ssl_legacy_provider = OSSL_PROVIDER_try_load ( NULL, "legacy", 1 );

	if ( ! ssl_legacy_provider )
	{
		return ( False );
	}

	ssl_rc4_cipher = EVP_CIPHER_fetch ( NULL, "RC4", NULL );

	if ( ! ssl_rc4_cipher )
	{
		ssl_deinit ();

		return ( False );
	}

	return ( True );
}

// --

void
ssl_deinit ( void )
{
	EVP_CIPHER_free ( ssl_rc4_cipher );

	ssl_rc4_cipher = NULL;

	if ( ssl_legacy_provider )
	{
		OSSL_PROVIDER_unload ( ssl_legacy_provider );

		ssl_legacy_provider = NULL;
	}
}

// --

static void
ssl_fail ( void )
{
	error ( "RDP cryptography failed.\n" );

	exit ( EXIT_FAILURE );
}

// --

static void
ssl_digest_init ( EVP_MD_CTX ** context, const EVP_MD * digest )
{
	*context = EVP_MD_CTX_new ();

	if ( ( ! *context ) || ( ! EVP_DigestInit_ex ( *context, digest, NULL ) ) )
	{
		EVP_MD_CTX_free ( *context );

		ssl_fail ();
	}
}

// --

static void
ssl_digest_final ( EVP_MD_CTX * context, U8 * out_data )
{
	int result;

	result = EVP_DigestFinal_ex ( context, out_data, NULL );

	EVP_MD_CTX_free ( context );

	if ( ! result )
	{
		ssl_fail ();
	}
}

// --

void
ssl_sha1_init ( SSL_SHA1 * sha1 )
{
	ssl_digest_init ( sha1, EVP_sha1 () );
}

// --

void
ssl_sha1_update ( SSL_SHA1 * sha1, U8 * data, U32 len )
{
	if ( ! EVP_DigestUpdate ( *sha1, data, len ) )
	{
		EVP_MD_CTX_free ( *sha1 );

		ssl_fail ();
	}
}

// --

void
ssl_sha1_final ( SSL_SHA1 * sha1, U8 * out_data )
{
	ssl_digest_final ( *sha1, out_data );
}

// --

void
ssl_md5_init ( SSL_MD5 * md5 )
{
	ssl_digest_init ( md5, EVP_md5 () );
}

// --

void
ssl_md5_update ( SSL_MD5 * md5, U8 * data, U32 len )
{
	if ( ! EVP_DigestUpdate ( *md5, data, len ) )
	{
		EVP_MD_CTX_free ( *md5 );

		ssl_fail ();
	}
}

// --

void
ssl_md5_final ( SSL_MD5 * md5, U8 * out_data )
{
	ssl_digest_final ( *md5, out_data );
}

// --

void
ssl_rc4_set_key ( SSL_RC4 * rc4, U8 * key, U32 len )
{
	if ( ! ssl_init () )
	{
		ssl_fail ();
	}

	*rc4 = EVP_CIPHER_CTX_new ();

	if ( ( ! *rc4 ) || ( ! EVP_CipherInit_ex ( *rc4, ssl_rc4_cipher, NULL, NULL, NULL, 1 ) )
		 || ( ! EVP_CIPHER_CTX_set_key_length ( *rc4, len ) ) || ( ! EVP_CipherInit_ex ( *rc4, NULL, NULL, key, NULL, 1 ) ) )
	{
		ssl_rc4_free ( rc4 );

		ssl_fail ();
	}
}

// --

void
ssl_rc4_crypt ( SSL_RC4 * rc4, U8 * in_data, U8 * out_data, U32 len )
{
	int outlen;

	if ( ( len > INT_MAX ) || ( ! EVP_CipherUpdate ( *rc4, out_data, &outlen, in_data, len ) ) || ( (U32)outlen != len ) )
	{
		ssl_rc4_free ( rc4 );

		ssl_fail ();
	}
}

// --

void
ssl_rc4_free ( SSL_RC4 * rc4 )
{
	EVP_CIPHER_CTX_free ( *rc4 );

	*rc4 = NULL;
}

// --

static void
reverse ( U8 * p, int len )
{
	int i;
	int j;
	U8	temp;

	for ( i = 0, j = len - 1; i < j; i++, j-- )
	{
		temp = p[i];
		p[i] = p[j];
		p[j] = temp;
	}
}

// --

void
ssl_rsa_encrypt ( U8 * out, U8 * in, int len, U32 modulus_size, U8 * modulus, U8 * exponent )
{
	BN_CTX * ctx;
	BIGNUM * mod;
	BIGNUM * exp;
	BIGNUM * x;
	BIGNUM * y;
	U8		 inr[SEC_MAX_MODULUS_SIZE];
	int		 outlen;

	if ( ( modulus_size > SEC_MAX_MODULUS_SIZE ) || ( len < 0 ) || ( len > (int)modulus_size ) )
	{
		ssl_fail ();
	}

	reverse ( modulus, modulus_size );

	reverse ( exponent, SEC_EXPONENT_SIZE );

	memcpy ( inr, in, len );

	reverse ( inr, len );

	ctx = BN_CTX_new ();

	if ( ! ctx )
	{
		ssl_fail ();
	}

	BN_CTX_start ( ctx );

	mod = BN_CTX_get ( ctx );

	exp = BN_CTX_get ( ctx );

	x = BN_CTX_get ( ctx );

	y = BN_CTX_get ( ctx );

	if ( ( ! y ) || ( ! BN_bin2bn ( modulus, modulus_size, mod ) ) || ( ! BN_bin2bn ( exponent, SEC_EXPONENT_SIZE, exp ) )
		 || ( ! BN_bin2bn ( inr, len, x ) ) || ( ! BN_mod_exp ( y, x, exp, mod, ctx ) ) )
	{
		BN_CTX_end ( ctx );

		BN_CTX_free ( ctx );

		ssl_fail ();
	}

	outlen = BN_bn2bin ( y, out );

	reverse ( out, outlen );

	if ( outlen < (int)modulus_size )
	{
		memset ( out + outlen, 0, modulus_size - outlen );
	}

	BN_clear ( x );

	BN_CTX_end ( ctx );

	BN_CTX_free ( ctx );
}

// --

/* returns newly allocated SSL_CERT or NULL */
SSL_CERT *
ssl_cert_read ( U8 * data, U32 len )
{
	const U8 * cursor;

	cursor = data;

	return ( d2i_X509 ( NULL, &cursor, len ) );
}

// --

void
ssl_cert_free ( SSL_CERT * cert )
{
	X509_free ( cert );
}

// --

/* returns newly allocated SSL_RKEY or NULL */
SSL_RKEY *
ssl_cert_to_rkey ( SSL_CERT * cert, U32 * key_len )
{
	EVP_PKEY *			key;
	const X509_PUBKEY * public_key;
	ASN1_OBJECT *		algorithm;
	const U8 *			data;
	int					length;
	int					nid;
	int					size;

	public_key = X509_get_X509_PUBKEY ( cert );

	if ( ( ! public_key ) || ( ! X509_PUBKEY_get0_param ( &algorithm, &data, &length, NULL, public_key ) ) )
	{
		return ( NULL );
	}

	nid = OBJ_obj2nid ( algorithm );

	/* Some RDP certificates label a PKCS#1 RSA public key with a signature OID. */
	if ( ( nid == NID_md5WithRSAEncryption ) || ( nid == NID_shaWithRSAEncryption ) )
	{
		key = d2i_PublicKey ( EVP_PKEY_RSA, NULL, &data, length );
	}
	else
	{
		key = X509_PUBKEY_get ( public_key );
	}

	if ( ( ! key ) || ( ! EVP_PKEY_is_a ( key, "RSA" ) ) )
	{
		EVP_PKEY_free ( key );

		return ( NULL );
	}

	size = EVP_PKEY_get_size ( key );

	if ( size <= 0 )
	{
		EVP_PKEY_free ( key );

		return ( NULL );
	}

	*key_len = size;

	return ( key );
}

// --

/* returns boolean */
RD_BOOL
ssl_certs_ok ( SSL_CERT * server_cert, SSL_CERT * cacert )
{
	/* Currently, we don't use the CA Certificate.
	   FIXME:
	   *) Verify the server certificate (server_cert) with the
	   CA certificate.
	   *) Store the CA Certificate with the hostname of the
	   server we are connecting to as key, and compare it
	   when we connect the next time, in order to prevent
	   MITM-attacks.
	 */
	return ( True );
}

// --

int
ssl_cert_print_fp ( FILE * fp, SSL_CERT * cert )
{
	BIO *  bio;
	char * data;
	long   length;
	int	   result;

	/* AmiSSL and the application can use different C runtimes. */
	bio = BIO_new ( BIO_s_mem () );

	if ( ! bio )
	{
		return ( 0 );
	}

	result = X509_print ( bio, cert );

	if ( result )
	{
		length = BIO_get_mem_data ( bio, &data );

		result = ( ( length > 0 ) && ( fwrite ( data, 1, length, fp ) == (size_t)length ) );
	}

	BIO_free ( bio );

	return ( result );
}

// --

void
ssl_rkey_free ( SSL_RKEY * rkey )
{
	EVP_PKEY_free ( rkey );
}

// --

/* returns error */
int
ssl_rkey_get_exp_mod ( SSL_RKEY * rkey, U8 * exponent, U32 max_exp_len, U8 * modulus, U32 max_mod_len )
{
	BIGNUM * pub_exp;
	BIGNUM * pub_mod;
	int		 result;

	pub_exp = NULL;
	pub_mod = NULL;

	result
		= ( ! EVP_PKEY_get_bn_param ( rkey, OSSL_PKEY_PARAM_RSA_E, &pub_exp )
			|| ! EVP_PKEY_get_bn_param ( rkey, OSSL_PKEY_PARAM_RSA_N, &pub_mod )
			|| BN_bn2lebinpad ( pub_exp, exponent, max_exp_len ) < 0 || BN_bn2lebinpad ( pub_mod, modulus, max_mod_len ) < 0 );

	BN_free ( pub_exp );

	BN_free ( pub_mod );

	return ( result );
}

// --

/* returns boolean */
RD_BOOL
ssl_sig_ok ( U8 * exponent, U32 exp_len, U8 * modulus, U32 mod_len, U8 * signature, U32 sig_len )
{
	/* Currently, we don't check the signature
	   FIXME:
	 */
	return ( True );
}

// --
