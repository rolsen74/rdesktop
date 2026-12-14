
/*
** Original rdesktop by Matthew Chapman and contributors.
** Amiga port by Martin Blom, Joerg Strohmayer, and contributors.
** Updated by Rene W. Olsen, 2026.
**
** SPDX-License-Identifier: GPL-3.0-or-later
*/

// --

#include "rdesktop.h"
#include "ssl.h"
#include "ntlm.h"

#define CREDSSP_LIMIT 8192

struct der_input
{
	const U8 * data;
	size_t	   length;
};

struct der_output
{
	U8 *	data;
	size_t	begin;
	size_t	end;
	RD_BOOL failed;
};

struct ts_request
{
	struct der_input token;
	struct der_input binding;
	U32				 version;
	U32				 error;
};

struct credssp
{
	struct ntlm_seal send;
	struct ntlm_seal receive;
	U8				 input[CREDSSP_LIMIT];
	U8				 output[CREDSSP_LIMIT];
	U8				 buffer[4608];
	U8				 token[4608];
	U8				 identity[256];
	U8				 password[128];
	U8				 nonce[32];
	U8				 bindings[16];
	U8				 digest[32];
	U8				 binding[48];
};

static const U8 spnego_oid[] = { 0x06, 0x06, 0x2b, 0x06, 0x01, 0x05, 0x05, 0x02 };
static const U8 ntlm_list[]	 = { 0x30, 0x0c, 0x06, 0x0a, 0x2b, 0x06, 0x01, 0x04, 0x01, 0x82, 0x37, 0x02, 0x02, 0x0a };

// --

static RD_BOOL
der_get ( struct der_input * in, U8 tag, struct der_input * value )
{
	size_t length;
	size_t bytes;
	size_t head;
	size_t i;

	if ( ( in->length < 2 ) || ( in->data[0] != tag ) )
	{
		return ( False );
	}

	length = in->data[1];
	head   = 2;

	if ( length >= 128 )
	{
		bytes = length & 127;

		if ( ( ! bytes ) || ( bytes > 2 ) || ( bytes > in->length - head ) || ( ! in->data[2] ) )
		{
			return ( False );
		}

		length = 0;

		for ( i = 0; i < bytes; ++i )
		{
			length = ( length << 8 ) | in->data[head++];
		}

		if ( length < 128 )
		{
			return ( False );
		}
	}

	if ( length > in->length - head )
	{
		return ( False );
	}

	value->data	  = in->data + head;
	value->length = length;
	in->data += head + length;
	in->length -= head + length;

	return ( True );
}

// --

static RD_BOOL
der_integer ( struct der_input * in, U8 tag, RD_BOOL signed_value, U32 * value )
{
	struct der_input integer;

	size_t i;

	if ( ( ! der_get ( in, tag, &integer ) ) || ( in->length ) || ( ! integer.length ) || ( integer.length > 5 )
		 || ( ( ! signed_value ) && ( integer.data[0] & 0x80 ) ) || ( ( integer.length == 5 ) && ( integer.data[0] != 0 ) ) )
	{
		return ( False );
	}

	*value = ( integer.data[0] & 0x80 ) ? UINT32_MAX : 0;

	for ( i = 0; i < integer.length; ++i )
	{
		*value = ( *value << 8 ) | integer.data[i];
	}

	return ( True );
}

// --

static void
der_prepend ( struct der_output * out, const U8 * data, size_t length )
{
	if ( length > out->begin )
	{
		out->failed = True;

		return;
	}

	out->begin -= length;

	memcpy ( out->data + out->begin, data, length );
}

// --

static void
der_header ( struct der_output * out, U8 tag, size_t end )
{
	U8	   header[4];
	size_t length;
	size_t head;

	length	  = end - out->begin;
	header[0] = tag;

	if ( length < 128 )
	{
		header[1] = length;
		head	  = 2;
	}
	else if ( length < 256 )
	{
		header[1] = 0x81;
		header[2] = length;
		head	  = 3;
	}
	else
	{
		header[1] = 0x82;
		header[2] = length >> 8;
		header[3] = length;
		head	  = 4;
	}

	der_prepend ( out, header, head );
}

// --

static void
der_field ( struct der_output * out, U8 tag, U8 inner, const U8 * data, size_t length )
{
	size_t end;

	end = out->begin;

	der_prepend ( out, data, length );

	der_header ( out, inner, end );

	der_header ( out, tag, end );
}

// --

static void
der_start ( struct der_output * out, U8 * data, size_t length )
{
	out->data  = data;
	out->begin = out->end = length;
	out->failed			  = False;
}

// --

static RD_BOOL
ts_send ( struct credssp * ctx, const U8 * token, size_t token_len, const U8 * binding, const U8 * auth, size_t auth_len )
{
	struct der_output out;

	size_t end;
	U8	   version;

	der_start ( &out, ctx->output, sizeof ( ctx->output ) );

	if ( binding )
	{
		der_field ( &out, 0xa5, 0x04, ctx->nonce, sizeof ( ctx->nonce ) );

		der_field ( &out, 0xa3, 0x04, binding, sizeof ( ctx->binding ) );
	}

	if ( auth )
	{
		der_field ( &out, 0xa2, 0x04, auth, auth_len );
	}

	if ( token )
	{
		end = out.begin;

		der_field ( &out, 0xa0, 0x04, token, token_len );

		der_header ( &out, 0x30, end );

		der_header ( &out, 0x30, end );

		der_header ( &out, 0xa1, end );
	}

	version = 6;

	der_field ( &out, 0xa0, 0x02, &version, 1 );

	der_header ( &out, 0x30, out.end );

	return ( ( ! out.failed ) && ( tcp_tls_write ( out.data + out.begin, out.end - out.begin ) ) );
}

// --

static RD_BOOL
ts_receive ( struct credssp * ctx, struct ts_request * req )
{
	struct der_input input;
	struct der_input seq;
	struct der_input field;
	struct der_input list;
	struct der_input item;

	size_t size;
	size_t head;
	size_t octets;
	size_t i;
	U8	   tag;
	U8	   next_tag;

	memset ( req, 0, sizeof ( *req ) );

	if ( ( ! tcp_tls_read ( ctx->input, 2 ) ) || ( ctx->input[0] != 0x30 ) )
	{
		return ( False );
	}

	size = ctx->input[1];
	head = 2;

	if ( size >= 128 )
	{
		octets = size & 127;

		if ( ( ! octets ) || ( octets > 2 ) || ( ! tcp_tls_read ( ctx->input + head, octets ) ) )
		{
			return ( False );
		}

		size = 0;

		for ( i = 0; i < octets; ++i )
		{
			size = ( size << 8 ) | ctx->input[head++];
		}
	}

	if ( ( size > sizeof ( ctx->input ) - head ) || ( ! tcp_tls_read ( ctx->input + head, size ) ) )
	{
		return ( False );
	}

	input.data	 = ctx->input;
	input.length = head + size;

	if ( ( ! der_get ( &input, 0x30, &seq ) ) || ( input.length ) || ( ! der_get ( &seq, 0xa0, &field ) )
		 || ( ! der_integer ( &field, 0x02, False, &req->version ) ) )
	{
		return ( False );
	}

	next_tag = 0xa1;

	while ( seq.length )
	{
		tag = seq.data[0];

		if ( ( tag < next_tag ) || ( ! der_get ( &seq, tag, &field ) ) )
		{
			return ( False );
		}

		next_tag = tag + 1;

		switch ( tag )
		{
			case 0xa1:
				if ( ( ! der_get ( &field, 0x30, &list ) ) || ( field.length ) || ( ! der_get ( &list, 0x30, &item ) )
					 || ( list.length ) || ( ! der_get ( &item, 0xa0, &field ) ) || ( item.length )
					 || ( ! der_get ( &field, 0x04, &req->token ) ) || ( field.length ) )
				{
					return ( False );
				}
				break;
			case 0xa3:
				if ( ( ! der_get ( &field, 0x04, &req->binding ) ) || ( field.length ) )
				{
					return ( False );
				}
				break;
			case 0xa4:
				if ( ! der_integer ( &field, 0x02, True, &req->error ) )
				{
					return ( False );
				}
				break;
			default:
				return ( False );
		}
	}

	return ( ( req->error == 0 ) && ( req->version >= 5 ) );
}

// --

static RD_BOOL
spnego_response ( struct der_input token, struct der_input * ntlm, struct der_input * mic )
{
	struct der_input seq;
	struct der_input field;
	struct der_input mechanism;

	U32 status;
	U8	tag;
	U8	next_tag;

	next_tag	 = 0xa0;
	ntlm->length = 0;
	mic->length	 = 0;

	if ( ( ! der_get ( &token, 0xa1, &field ) ) || ( token.length ) || ( ! der_get ( &field, 0x30, &seq ) ) || ( field.length ) )
	{
		return ( False );
	}

	while ( seq.length )
	{
		tag = seq.data[0];

		if ( ( tag < next_tag ) || ( ! der_get ( &seq, tag, &field ) ) )
		{
			return ( False );
		}

		next_tag = tag + 1;

		switch ( tag )
		{
			case 0xa0:
				if ( ( ! der_integer ( &field, 0x0a, False, &status ) ) || ( status == 2 ) || ( status > 3 ) )
				{
					return ( False );
				}
				break;
			case 0xa1:
				if ( ( ! der_get ( &field, 0x06, &mechanism ) ) || ( field.length )
					 || ( mechanism.length != sizeof ( ntlm_list ) - 4 )
					 || ( memcmp ( mechanism.data, ntlm_list + 4, mechanism.length ) != 0 ) )
				{
					return ( False );
				}
				break;
			case 0xa2:
				if ( ( ! der_get ( &field, 0x04, ntlm ) ) || ( field.length ) )
				{
					return ( False );
				}
				break;
			case 0xa3:
				if ( ( ! der_get ( &field, 0x04, mic ) ) || ( field.length ) || ( mic->length != 16 ) )
				{
					return ( False );
				}
				break;
			default:
				return ( False );
		}
	}

	return ( True );
}

// --

static RD_BOOL
credssp_cert_data ( X509 * cert, U8 bindings[16] )
{
	static const char prefix[] = "tls-server-end-point:";
	const EVP_MD *	  md;
	U8				  channel[20 + sizeof ( prefix ) - 1 + EVP_MAX_MD_SIZE];
	unsigned int	  length;
	int				  nid;

	md = NULL;

	if ( X509_get_signature_info ( cert, &nid, NULL, NULL, NULL ) )
	{
		if ( ( nid != NID_md5 ) && ( nid != NID_sha1 ) )
		{
			md = EVP_get_digestbynid ( nid );
		}
	}

	if ( ! md )
	{
		md = EVP_sha256 ();
	}

	if ( ! X509_digest ( cert, md, channel + 20 + sizeof ( prefix ) - 1, &length ) )
	{
		return ( False );
	}

	memset ( channel, 0, 20 );

	channel[16] = sizeof ( prefix ) - 1 + length;

	memcpy ( channel + 20, prefix, sizeof ( prefix ) - 1 );

	return ( EVP_Q_digest ( NULL, "MD5", NULL, channel, 20 + channel[16], bindings, NULL ) );
}

// --

static RD_BOOL
credssp_binding ( struct credssp * ctx, X509 * cert, const char * label )
{
	const ASN1_BIT_STRING * key;
	EVP_MD_CTX *			digest;
	RD_BOOL					ok;

	key = X509_get0_pubkey_bitstr ( cert );

	digest = EVP_MD_CTX_new ();

	ok = ( key ) && ( digest ) && ( EVP_DigestInit_ex ( digest, EVP_sha256 (), NULL ) )
		 && ( EVP_DigestUpdate ( digest, label, strlen ( label ) + 1 ) )
		 && ( EVP_DigestUpdate ( digest, ctx->nonce, sizeof ( ctx->nonce ) ) )
		 && ( EVP_DigestUpdate ( digest, ASN1_STRING_get0_data ( key ), ASN1_STRING_get_length ( key ) ) )
		 && ( EVP_DigestFinal_ex ( digest, ctx->digest, NULL ) );

	EVP_MD_CTX_free ( digest );

	return ( ok );
}

// --

/* Amiga command-line strings are Latin-1. NTLM account case mapping is ASCII. */
static size_t
credssp_unicode ( U8 * out, const char * text, size_t limit )
{
	size_t i;

	for ( i = 0; text[i] && i < limit; ++i )
	{
		out[2 * i]	   = text[i];
		out[2 * i + 1] = 0;
	}

	return ( 2 * i );
}

// --

RD_BOOL
credssp_connect ( SSL * tls, const char * server, const char * user, const char * domain, const char * password )
{
	struct credssp *  ctx;
	struct der_output out;
	struct ts_request response;
	struct der_input  token;
	struct der_input  mic;

	X509 *		 cert;
	const char * failure;
	U8			 mech_mic[16];
	U8			 negotiation_state;
	U8			 cred_type;
	size_t		 user_len;
	size_t		 domain_len;
	size_t		 password_len;
	size_t		 length;
	size_t		 i;
	RD_BOOL		 ok;

	user_len	   = strlen ( user );
	domain_len	   = strlen ( domain );
	password_len   = strlen ( password );
	ok			   = False;
	response.error = 0;

	if ( ( ! user_len ) || ( user_len > 63 ) || ( domain_len > 63 ) || ( password_len > 63 ) )
	{
		error ( "NLA requires USER and supports up to 63 bytes per credential field.\n" );

		return ( False );
	}

	for ( i = 0; i < user_len; ++i )
	{
		if ( (U8)user[i] >= 128 )
		{
			error ( "NLA currently requires an ASCII account name.\n" );

			return ( False );
		}
	}

	ctx = calloc ( 1, sizeof ( *ctx ) );

	if ( ! ctx )
	{
		error ( "Could not allocate the NLA exchange buffers.\n" );

		return ( False );
	}

	failure = "Could not read the TLS certificate for NLA.";

	cert = SSL_get1_peer_certificate ( tls );

	if ( ( ! cert ) || ( ! credssp_cert_data ( cert, ctx->bindings ) ) )
	{
		goto done;
	}

	der_start ( &out, ctx->token, sizeof ( ctx->token ) );

	der_field ( &out, 0xa2, 0x04, ntlm_negotiate, sizeof ( ntlm_negotiate ) );

	i = out.begin;

	der_prepend ( &out, ntlm_list, sizeof ( ntlm_list ) );

	der_header ( &out, 0xa0, i );

	der_header ( &out, 0x30, out.end );

	der_header ( &out, 0xa0, out.end );

	der_prepend ( &out, spnego_oid, sizeof ( spnego_oid ) );

	der_header ( &out, 0x60, out.end );

	failure = "Windows did not return a supported NLA challenge.";

	if ( ( out.failed ) || ( ! ts_send ( ctx, out.data + out.begin, out.end - out.begin, NULL, NULL, 0 ) )
		 || ( ! ts_receive ( ctx, &response ) ) || ( ! response.token.length ) || ( response.binding.length )
		 || ( ! spnego_response ( response.token, &token, &mic ) ) || ( mic.length ) || ( ! token.length ) )
	{
		goto done;
	}

	if ( ! password_len )
	{
		failure = "NLA requires the Windows account password. Use PASSWORD=- to enter it in the Amiga Shell.";

		goto done;
	}

	user_len = credssp_unicode ( ctx->identity, user, user_len );

	domain_len = credssp_unicode ( ctx->identity + user_len, domain, domain_len );

	password_len = credssp_unicode ( ctx->password, password, password_len );

	length	= sizeof ( ctx->buffer );
	failure = "Could not process the Windows NTLM challenge.";

	if ( ( ! ntlm_authenticate ( token.data, token.length, server, ctx->identity, user_len, domain_len, ctx->password,
								 password_len, ctx->bindings, ctx->buffer, &length, &ctx->send, &ctx->receive ) )
		 || ( ! ntlm_mech_mic ( &ctx->send, ntlm_list, sizeof ( ntlm_list ), mech_mic ) )
		 || ( ! RAND_bytes ( ctx->nonce, sizeof ( ctx->nonce ) ) )
		 || ( ! credssp_binding ( ctx, cert, "CredSSP Client-To-Server Binding Hash" ) )
		 || ( ! ntlm_wrap ( &ctx->send, ctx->digest, sizeof ( ctx->digest ), ctx->binding ) ) )
	{
		goto done;
	}

	der_start ( &out, ctx->token, sizeof ( ctx->token ) );

	der_field ( &out, 0xa3, 0x04, mech_mic, sizeof ( mech_mic ) );

	der_field ( &out, 0xa2, 0x04, ctx->buffer, length );

	/* The server still needs to verify and return the mechanism-list MIC. */
	negotiation_state = 1; /* accept-incomplete */

	der_field ( &out, 0xa0, 0x0a, &negotiation_state, 1 );

	der_header ( &out, 0x30, out.end );

	der_header ( &out, 0xa1, out.end );

	failure = "Windows did not complete NTLM authentication. Check the sign-in name and account password.";

	if ( ( out.failed ) || ( ! ts_send ( ctx, out.data + out.begin, out.end - out.begin, ctx->binding, NULL, 0 ) )
		 || ( ! ts_receive ( ctx, &response ) ) || ( response.binding.length != sizeof ( ctx->binding ) ) )
	{
		goto done;
	}

	failure = "Windows returned an invalid CredSSP binding.";

	if ( response.token.length )
	{
		if ( ( ! spnego_response ( response.token, &token, &mic ) ) || ( token.length )
			 || ( ( mic.length )
				  && ( ( ! ntlm_mech_mic ( &ctx->receive, ntlm_list, sizeof ( ntlm_list ), mech_mic ) )
					   || ( CRYPTO_memcmp ( mic.data, mech_mic, sizeof ( mech_mic ) ) != 0 ) ) ) )
		{
			goto done;
		}
	}

	if ( ( ! ntlm_unwrap ( &ctx->receive, response.binding.data, sizeof ( ctx->digest ), ctx->buffer ) )
		 || ( ! credssp_binding ( ctx, cert, "CredSSP Server-To-Client Binding Hash" ) )
		 || ( CRYPTO_memcmp ( ctx->digest, ctx->buffer, sizeof ( ctx->digest ) ) != 0 ) )
	{
		goto done;
	}

	der_start ( &out, ctx->token, sizeof ( ctx->token ) );

	der_field ( &out, 0xa2, 0x04, ctx->password, password_len );

	der_field ( &out, 0xa1, 0x04, ctx->identity, user_len );

	der_field ( &out, 0xa0, 0x04, ctx->identity + user_len, domain_len );

	der_header ( &out, 0x30, out.end );

	der_header ( &out, 0x04, out.end );

	der_header ( &out, 0xa1, out.end );

	cred_type = 1;

	der_field ( &out, 0xa0, 0x02, &cred_type, 1 );

	der_header ( &out, 0x30, out.end );

	length	= out.end - out.begin;
	failure = "Could not send Windows credentials over the authenticated TLS connection.";

	ok = ( ! out.failed ) && ( ntlm_wrap ( &ctx->send, out.data + out.begin, length, ctx->buffer ) )
		 && ( ts_send ( ctx, NULL, 0, NULL, ctx->buffer, length + 16 ) );

done:
	if ( ! ok )
	{
		switch ( response.error )
		{
			case 0:
			{
				error ( "%s\n", failure );
				break;
			}

			case 0xc000006dU:
			case 0xc0000064U:
			case 0xc000006aU:
			{
				error (
					"Windows rejected the login (0x%08lx).\nCheck USER and DOMAIN with whoami, and use your account password.\n",
					(unsigned long)response.error );
				break;
			}

			case 0x80090308U:
			{
				error ( "Windows rejected the NLA authentication token (SEC_E_INVALID_TOKEN, 0x80090308).\n" );
				break;
			}

			default:
			{
				error ( "Windows rejected NLA (NTSTATUS 0x%08lx).\n", (unsigned long)response.error );
				break;
			}
		}
	}

	ssl_rc4_free ( &ctx->send.cipher );

	ssl_rc4_free ( &ctx->receive.cipher );

	X509_free ( cert );

	OPENSSL_cleanse ( ctx, sizeof ( *ctx ) );

	free ( ctx );

	return ( ok );
}
