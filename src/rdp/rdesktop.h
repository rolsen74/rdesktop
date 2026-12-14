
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
   Master include file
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

#if ! defined( __amigaos4__ ) || ! defined( __NEWLIB__ )
#error RDesktop requires AmigaOS 4 and newlib.
#endif

#include <stdlib.h>
#include <stdio.h>
#include <string.h>
#include <dirent.h>
#include <sys/time.h>
#ifdef HAVE_SYS_SELECT_H
#include <sys/select.h>
#else
#include <sys/types.h>
#include <unistd.h>
#endif
#include <limits.h> /* PATH_MAX */

#define VERSION "1.6.0"

#ifdef WITH_DEBUG
#define DEBUG( args ) printf args;
#else
#define DEBUG( args )
#endif

#ifdef WITH_DEBUG_KBD
#define DEBUG_KBD( args ) printf args;
#else
#define DEBUG_KBD( args )
#endif

#ifdef WITH_DEBUG_RDP5
#define DEBUG_RDP5( args ) printf args;
#else
#define DEBUG_RDP5( args )
#endif

#ifdef WITH_DEBUG_CLIPBOARD
#define DEBUG_CLIPBOARD( args ) printf args;
#else
#define DEBUG_CLIPBOARD( args )
#endif

#ifdef WITH_DEBUG_SOUND
#define DEBUG_SOUND( args ) printf args;
#else
#define DEBUG_SOUND( args )
#endif

#ifdef WITH_DEBUG_CHANNEL
#define DEBUG_CHANNEL( args ) printf args;
#else
#define DEBUG_CHANNEL( args )
#endif

#ifdef WITH_DEBUG_SCARD
#define DEBUG_SCARD( args ) printf args;
#else
#define DEBUG_SCARD( args )
#endif

#define STRNCPY( dst, src, n )                                                                                                  \
	{                                                                                                                           \
		strncpy ( dst, src, n - 1 );                                                                                            \
		dst[n - 1] = 0;                                                                                                         \
	}

#ifndef MIN
#define MIN( x, y ) ( ( ( x ) < ( y ) ) ? ( x ) : ( y ) )
#endif

#ifndef MAX
#define MAX( x, y ) ( ( ( x ) > ( y ) ) ? ( x ) : ( y ) )
#endif

/* timeval macros */
#ifndef timerisset
#define timerisset( tvp ) ( ( tvp )->tv_sec || ( tvp )->tv_usec )
#endif
#ifndef timercmp
#define timercmp( tvp, uvp, cmp )                                                                                               \
	( ( tvp )->tv_sec cmp ( uvp )->tv_sec || ( tvp )->tv_sec == ( uvp )->tv_sec && ( tvp )->tv_usec cmp ( uvp )->tv_usec )
#endif
#ifndef timerclear
#define timerclear( tvp ) ( ( tvp )->tv_sec = ( tvp )->tv_usec = 0 )
#endif

/* Use the compiler's byte order when the build does not specify it. */
#if ! defined( L_ENDIAN ) && ! defined( B_ENDIAN )
#if defined( __BYTE_ORDER__ ) && ( __BYTE_ORDER__ == __ORDER_LITTLE_ENDIAN__ )
#define L_ENDIAN
#elif defined( __BYTE_ORDER__ ) && ( __BYTE_ORDER__ == __ORDER_BIG_ENDIAN__ )
#define B_ENDIAN
#else
#error Define L_ENDIAN or B_ENDIAN for this target.
#endif
#endif

/* No need for alignment on x86 and amd64 */
#if ! defined( NEED_ALIGN )
#if ! ( defined( __x86__ ) || defined( __x86_64__ ) || defined( __AMD64__ ) || defined( _M_IX86 ) || defined( __i386__ ) )
#define NEED_ALIGN
#endif
#endif

#include "parse.h"
#include "constants.h"
#include "types.h"

#ifndef MAKE_PROTO
#include "proto.h"
#endif
