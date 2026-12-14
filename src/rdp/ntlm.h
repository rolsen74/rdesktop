
/*
** Original rdesktop by Matthew Chapman and contributors.
** Amiga port by Martin Blom, Joerg Strohmayer, and contributors.
** Updated by Rene W. Olsen, 2026.
**
** SPDX-License-Identifier: GPL-3.0-or-later
*/

// --

#ifndef RDESKTOP_NTLM_H
#define RDESKTOP_NTLM_H

struct ntlm_seal
{
	SSL_RC4 cipher;
	U8 sign_key[16];
	U8 cipher_key[16];
	U32 sequence;
};

extern const U8 ntlm_negotiate[40];

RD_BOOL ntlm_authenticate( const U8 *challenge, size_t challenge_len, const char *server,
	const U8 *identity, size_t user_len, size_t domain_len, const U8 *password,
	size_t password_len, const U8 bindings[16], U8 *message, size_t *message_len,
	struct ntlm_seal *send, struct ntlm_seal *receive );
RD_BOOL ntlm_wrap( struct ntlm_seal *seal, const U8 *plain, size_t length, U8 *wire );
RD_BOOL ntlm_unwrap( struct ntlm_seal *seal, const U8 *wire, size_t length, U8 *plain );

RD_BOOL ntlm_mech_mic( struct ntlm_seal *seal, const U8 *list, size_t length, U8 signature[16] );

#endif
