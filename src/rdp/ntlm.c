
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

#include <openssl/hmac.h>

#define NTLM_FLAGS 0x60888235U
#define NTLM_REQUIRED 0x60080231U
#define NTLM_MIC_OFFSET 72
#define NTLM_HEADER_SIZE ( NTLM_MIC_OFFSET + 16 )
#define AV_FLAGS 6
#define AV_TIMESTAMP 7
#define AV_TARGET_NAME 9
#define AV_CHANNEL_BINDINGS 10

/* MS-NLMP requires a zeroed Version field when the flag is absent. */
const U8 ntlm_negotiate[40] =
{
	'N', 'T', 'L', 'M', 'S', 'S', 'P', 0,
	1, 0, 0, 0, 0x35, 0x82, 0x88, 0x60
};

// --

static U32
ntlm_get32( const U8 *p )
{
	return ( (U32)p[0] | (U32)p[1] << 8 | (U32)p[2] << 16 | (U32)p[3] << 24 );
}

// --

static void
ntlm_put32( U8 *p, U32 value )
{
	p[0] = value;
	p[1] = value >> 8;
	p[2] = value >> 16;
	p[3] = value >> 24;
}

// --

static RD_BOOL
ntlm_hmac( const U8 key[16], const U8 *data, size_t length, U8 digest[16] )
{
	return ( HMAC(EVP_md5(), key, 16, data, length, digest, NULL) != NULL );
}

// --

static RD_BOOL
ntlm_seal_init( struct ntlm_seal *seal, const U8 key[16], const char *sign, const char *encrypt )
{
	U8 data[80];
	U8 cipher_key[16];
	RD_BOOL ok;

	memcpy(data, key, 16);

	strcpy((char *)data + 16, sign);

	ok = EVP_Q_digest(NULL, "MD5", NULL, data, 17 + strlen(sign), seal->sign_key, NULL);

	strcpy((char *)data + 16, encrypt);

	if ( ( ok ) && ( EVP_Q_digest(NULL, "MD5", NULL, data, 17 + strlen(encrypt), cipher_key, NULL) ) )
	{
		memcpy(seal->cipher_key, cipher_key, sizeof(cipher_key));

		ssl_rc4_set_key(&seal->cipher, cipher_key, sizeof(cipher_key));
	}
	else
	{
		ok = False;
	}

	seal->sequence = 0;

	OPENSSL_cleanse(data, sizeof(data));

	OPENSSL_cleanse(cipher_key, sizeof(cipher_key));

	return ( ok );
}

// --

static void
ntlm_field( U8 *message, U8 *header, const U8 *data, size_t length, size_t *offset )
{
	ntlm_put32(header, (U32)length | ((U32)length << 16));

	ntlm_put32(header + 4, *offset);

	memcpy(message + *offset, data, length);

	*offset += length;
}

// --

/* Build the NTLMv2 proof blob and pin its target and channel bindings. */
static RD_BOOL
ntlm_client_blob( const U8 *target, size_t length, const char *server, const U8 bindings[16],
	U8 *blob, size_t *blob_len )
{
	const U8 *timestamp;
	U8 *av;
	size_t name_len;
	size_t field_len;
	size_t offset;
	size_t i;
	U16 id;
	U32 flags;
	RD_BOOL ended;

	timestamp = NULL;
	offset = 28;
	flags = 2; /* MIC present */
	ended = False;

	memset(blob, 0, 28);

	blob[0] = blob[1] = 1;

	if ( ! RAND_bytes(blob + 16, 8) )
	{
		return ( False );
	}

	while( length >= 4 )
	{
		id = target[0] | (U16)target[1] << 8;
		field_len = target[2] | (U16)target[3] << 8;

		if ( field_len > length - 4 )
		{
			return ( False );
		}

		if ( ! id )
		{
			ended = ( field_len == 0 ) && ( length == 4 );
			break;
		}

		switch ( id )
		{
			case AV_FLAGS:
				if ( field_len != 4 )
				{
					return ( False );
				}

				flags |= ntlm_get32(target + 4);
				break;
			case AV_CHANNEL_BINDINGS:
			case AV_TARGET_NAME:
				break;
			default:
				if ( id == AV_TIMESTAMP )
				{
					if ( ( timestamp ) || ( field_len != 8 ) )
					{
						return ( False );
					}

					timestamp = target + 4;
				}

				if ( field_len + 4 > *blob_len - offset )
				{
					return ( False );
				}

				memcpy(blob + offset, target, field_len + 4);

				offset += field_len + 4;
				break;
		}

		target += field_len + 4;
		length -= field_len + 4;
	}

	/* A Windows NTLMv2 target supplies its timestamp and uses a zero LM response. */
	name_len = strlen(server);

	if ( ( ! ended ) || ( ! timestamp ) || ( name_len > 255 ) ||
	     ( *blob_len - offset < 40 + 2 * (8 + name_len) ) )
	{
		return ( False );
	}

	memcpy(blob + 8, timestamp, 8);

	av = blob + offset;

	ntlm_put32(av, AV_FLAGS | 4U << 16);

	ntlm_put32(av + 4, flags);

	ntlm_put32(av + 8, AV_CHANNEL_BINDINGS | 16U << 16);

	memcpy(av + 12, bindings, 16);

	ntlm_put32(av + 28, AV_TARGET_NAME | (U32)(2 * (8 + name_len)) << 16);

	av += 32;

	for ( i = 0; i < 8 + name_len; ++i )
	{
		av[2 * i] = i < 8 ? "TERMSRV/"[i] : server[i - 8];
		av[2 * i + 1] = 0;
	}

	offset += 32 + 2 * i;

	memset(blob + offset, 0, 8);

	*blob_len = offset + 8;

	return ( True );
}

// --

RD_BOOL
ntlm_authenticate( const U8 *challenge, size_t challenge_len, const char *server,
	const U8 *identity, size_t user_len, size_t domain_len, const U8 *password,
	size_t password_len, const U8 bindings[16], U8 *message, size_t *message_len,
	struct ntlm_seal *send, struct ntlm_seal *receive )
{
	U8 proof[4096];
	U8 transcript[8192];
	U8 upper_identity[256];
	U8 nt_hash[16];
	U8 response_key[16];
	U8 base_key[16];
	U8 exported_key[16];
	U8 encrypted_key[16];
	U8 lm_response[24];
	SSL_RC4 rc4;
	size_t target_len;
	size_t target_offset;
	size_t blob_len;
	size_t offset;
	size_t i;
	U32 flags;
	RD_BOOL ok;

	ok = False;
	rc4 = NULL;

	if ( ( challenge_len < 48 ) || ( challenge_len > 4096 ) ||
	     ( memcmp(challenge, ntlm_negotiate, 8) != 0 ) ||
	     ( ntlm_get32(challenge + 8) != 2 ) || ( user_len + domain_len > sizeof(upper_identity) ) )
	{
		return ( False );
	}

	flags = ntlm_get32(challenge + 20) & NTLM_FLAGS;
	target_len = challenge[40] | (U16)challenge[41] << 8;
	target_offset = ntlm_get32(challenge + 44);

	if ( ( (flags & NTLM_REQUIRED) != NTLM_REQUIRED ) || ( target_offset < 48 ) ||
	     ( target_offset > challenge_len ) || ( target_len > challenge_len - target_offset ) )
	{
		return ( False );
	}

	blob_len = sizeof(proof) - 16;

	if ( ! ntlm_client_blob(challenge + target_offset, target_len, server, bindings, proof + 16, &blob_len) )
	{
		return ( False );
	}

	if ( ( NTLM_HEADER_SIZE + 24 + 16 + blob_len + user_len + domain_len + 16 > *message_len ) ||
	     ( sizeof(ntlm_negotiate) + challenge_len + NTLM_HEADER_SIZE + 56 + blob_len +
	       user_len + domain_len > sizeof(transcript) ) )
	{
		return ( False );
	}

	memcpy(upper_identity, identity, user_len + domain_len);

	for ( i = 0; i < user_len; i += 2 )
	{
		if ( ( upper_identity[i] >= 'a' ) && ( upper_identity[i] <= 'z' ) )
		{
			upper_identity[i] -= 'a' - 'A';
		}
	}

	memcpy(proof + 8, challenge + 24, 8);

	if ( ( ! EVP_Q_digest(NULL, "MD4", NULL, password, password_len, nt_hash, NULL) ) ||
	     ( ! ntlm_hmac(nt_hash, upper_identity, user_len + domain_len, response_key) ) ||
	     ( ! ntlm_hmac(response_key, proof + 8, 8 + blob_len, proof) ) ||
	     ( ! ntlm_hmac(response_key, proof, 16, base_key) ) ||
	     ( ! RAND_bytes(exported_key, sizeof(exported_key)) ) )
	{
		goto done;
	}

	ssl_rc4_set_key(&rc4, base_key, sizeof(base_key));

	ssl_rc4_crypt(&rc4, exported_key, encrypted_key, sizeof(encrypted_key));

	memset(message, 0, NTLM_HEADER_SIZE);

	memset(lm_response, 0, sizeof(lm_response));

	memcpy(message, ntlm_negotiate, 8);

	ntlm_put32(message + 8, 3);

	ntlm_put32(message + 60, flags);

	/* The zeroed Version field occupies bytes 64 through 71. */
	offset = NTLM_HEADER_SIZE;

	ntlm_field(message, message + 12, lm_response, sizeof(lm_response), &offset);
	ntlm_field(message, message + 20, proof, 16 + blob_len, &offset);
	ntlm_field(message, message + 28, identity + user_len, domain_len, &offset);
	ntlm_field(message, message + 36, identity, user_len, &offset);
	ntlm_field(message, message + 44, identity, 0, &offset);
	ntlm_field(message, message + 52, encrypted_key, sizeof(encrypted_key), &offset);

	memcpy(transcript, ntlm_negotiate, sizeof(ntlm_negotiate));

	memcpy(transcript + sizeof(ntlm_negotiate), challenge, challenge_len);

	memcpy(transcript + sizeof(ntlm_negotiate) + challenge_len, message, offset);

	ok = ntlm_hmac(exported_key, transcript, sizeof(ntlm_negotiate) + challenge_len + offset, message + NTLM_MIC_OFFSET) &&
		ntlm_seal_init(send, exported_key,
			"session key to client-to-server signing key magic constant",
			"session key to client-to-server sealing key magic constant") &&
		ntlm_seal_init(receive, exported_key,
			"session key to server-to-client signing key magic constant",
			"session key to server-to-client sealing key magic constant");

	*message_len = offset;

done:
	ssl_rc4_free(&rc4);

	OPENSSL_cleanse(nt_hash, sizeof(nt_hash));
	OPENSSL_cleanse(response_key, sizeof(response_key));
	OPENSSL_cleanse(base_key, sizeof(base_key));
	OPENSSL_cleanse(exported_key, sizeof(exported_key));
	OPENSSL_cleanse(proof, sizeof(proof));
	OPENSSL_cleanse(transcript, sizeof(transcript));

	return ( ok );
}

// --

static RD_BOOL
ntlm_signature( struct ntlm_seal *seal, const U8 *plain, size_t length, U8 signature[16] )
{
	U8 data[1024];
	U8 digest[16];

	if ( length > sizeof(data) - 4 )
	{
		return ( False );
	}

	ntlm_put32(data, seal->sequence);

	memcpy(data + 4, plain, length);

	if ( ! ntlm_hmac(seal->sign_key, data, length + 4, digest) )
	{
		OPENSSL_cleanse(data, sizeof(data));

		return ( False );
	}

	ntlm_put32(signature, 1);

	ssl_rc4_crypt(&seal->cipher, digest, signature + 4, 8);

	ntlm_put32(signature + 12, seal->sequence++);

	OPENSSL_cleanse(data, sizeof(data));

	OPENSSL_cleanse(digest, sizeof(digest));

	return ( True );
}

// --

RD_BOOL
ntlm_wrap( struct ntlm_seal *seal, const U8 *plain, size_t length, U8 *wire )
{
	ssl_rc4_crypt(&seal->cipher, (U8 *)plain, wire + 16, length);

	return ( ntlm_signature(seal, plain, length, wire) );
}

// --

RD_BOOL
ntlm_unwrap( struct ntlm_seal *seal, const U8 *wire, size_t length, U8 *plain )
{
	U8 signature[16];

	ssl_rc4_crypt(&seal->cipher, (U8 *)wire + 16, plain, length);

	return ( ( ntlm_signature(seal, plain, length, signature) ) &&
		 ( CRYPTO_memcmp(signature, wire, sizeof(signature)) == 0 ) );
}

// --

RD_BOOL
ntlm_mech_mic( struct ntlm_seal *seal, const U8 *list, size_t length, U8 signature[16] )
{
	RD_BOOL ok;

	ok = ntlm_signature(seal, list, length, signature);

	/* SPNEGO resets the RC4 cipher after signing its mechanism list. */
	ssl_rc4_set_key(&seal->cipher, seal->cipher_key, sizeof(seal->cipher_key));

	return ( ok );
}
