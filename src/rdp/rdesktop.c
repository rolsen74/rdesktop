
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
   Entrypoint and utility functions
   Copyright (C) Matthew Chapman 1999-2008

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

#include <stdarg.h> /* va_list va_start va_end */
#include <unistd.h>
#include <fcntl.h>	  /* open */
#include <pwd.h>	  /* getpwuid */
#include <sys/stat.h> /* stat */
#include <ctype.h>	  /* toupper */
#include <errno.h>
#include "rdesktop.h"

#ifdef HAVE_LOCALE_H
#include <locale.h>
#endif
#ifdef HAVE_ICONV
#ifdef HAVE_LANGINFO_H
#include <langinfo.h>
#endif
#endif

#include "ssl.h"

#include <proto/usergroup.h>

char		 g_title[64] = "";
char		 g_username[64];
char		 g_hostname[16];
char		 g_keymapname[PATH_MAX]	 = "";
unsigned int g_keylayout			 = 0x409; /* Defaults to US keyboard layout */
int			 g_keyboard_type		 = 0x4;	  /* Defaults to US keyboard layout */
int			 g_keyboard_subtype		 = 0x0;	  /* Defaults to US keyboard layout */
int			 g_keyboard_functionkeys = 0xc;	  /* Defaults to US keyboard layout */

int g_width = 800; /* width is special: If 0, the
				   geometry will be fetched from
				   _NET_WORKAREA. If negative,
				   absolute value specifies the
				   percent of the whole screen. */
int g_height = 600;
int g_xpos	 = 0;
int g_ypos	 = 0;
int g_pos	 = 0; /* 0 position unspecified,
					  1 specified,
					  2 xpos neg,
					  4 ypos neg  */
extern int g_tcp_port_rdp;
int		   g_server_depth				 = -1;
int		   g_win_button_size			 = 0; /* If zero, disable single app mode */
RD_BOOL	   g_bitmap_compression			 = True;
RD_BOOL	   g_sendmotion					 = True;
RD_BOOL	   g_bitmap_cache				 = True;
RD_BOOL	   g_bitmap_cache_persist_enable = False;
RD_BOOL	   g_bitmap_cache_precache		 = True;
RD_BOOL	   g_encryption					 = True;
RD_BOOL	   g_packet_encryption			 = True;
RD_BOOL	   g_desktop_save				 = True; /* desktop save order */
RD_BOOL	   g_polygon_ellipse_orders		 = True; /* polygon / ellipse orders */
RD_BOOL	   g_fullscreen					 = False;
RD_BOOL	   g_grab_keyboard				 = True;
RD_BOOL	   g_hide_decorations			 = False;
RD_BOOL	   g_use_rdp5					 = True;
RD_BOOL	   g_rdpclip					 = True;
RD_BOOL	   g_console_session			 = False;
RD_BOOL	   g_numlock_sync				 = False;
RD_BOOL	   g_lspci_enabled				 = False;
RD_BOOL	   g_owncolmap					 = False;
RD_BOOL	   g_ownbackstore				 = True; /* We can't rely on external BackingStore */
RD_BOOL	   g_seamless_rdp				 = False;
U32		   g_embed_wnd;
U32		   g_rdp5_performanceflags = RDP5_NO_WALLPAPER | RDP5_NO_FULLWINDOWDRAG | RDP5_NO_MENUANIMATIONS;
/* Session Directory redirection */
RD_BOOL g_redirect = False;
char	g_redirect_server[64];
char	g_redirect_domain[16];
char	g_redirect_password[64];
char	g_redirect_username[64];
char	g_redirect_cookie[128];
U32		g_redirect_flags = 0;

#ifdef WITH_RDPSND
RD_BOOL g_rdpsnd = False;
#endif

#ifdef HAVE_ICONV
char g_codepage[16] = "";
#endif

extern RDPDR_DEVICE g_rdpdr_device[];
extern U32			g_num_devices;
extern char *		g_rdpdr_clientname;

#ifdef RDP2VNC
extern int rfb_port;
extern int defer_time;
void	   rdp2vnc_connect ( char * server, U32 flags, char * domain, char * password, char * shell, char * directory );
#endif

// --

void
generate_random ( U8 * random )
{
	if ( RAND_bytes ( random, SEC_RANDOM_SIZE ) != 1 )
	{
		error ( "Unable to generate the RDP client random.\n" );

		exit ( EXIT_FAILURE );
	}
}

// --

/* malloc; exit if out of memory */
void *
xmalloc ( int size )
{
	void * mem;

	mem = malloc ( size );

	if ( ! mem )
	{
		error ( "xmalloc %d\n", size );

		exit ( 1 );
	}

	return ( mem );
}

// --

/* Exit on NULL pointer. Use to verify result from XGetImage etc */
void
exit_if_null ( void * ptr )
{
	if ( ! ptr )
	{
		error ( "unexpected null pointer. Out of memory?\n" );

		exit ( 1 );
	}
}

// --

/* strdup */
char *
xstrdup ( const char * s )
{
	char * mem;

	mem = strdup ( s );

	if ( ! mem )
	{
		rd_perror ( "strdup" );

		exit ( 1 );
	}

	return ( mem );
}

// --

/* realloc; exit if out of memory */
void *
xrealloc ( void * oldmem, size_t size )
{
	void * mem;

	if ( size == 0 )
	{
		size = 1;
	}

	mem = realloc ( oldmem, size );

	if ( ! mem )
	{
		error ( "xrealloc %ld\n", size );

		exit ( 1 );
	}

	return ( mem );
}

// --

/* free */
void
xfree ( void * mem )
{
	free ( mem );
}

// --

/* produce a hex dump */
void
hexdump ( U8 * p, U32 len )
{
	U8 * line;
	U32	 i;
	U32	 thisline;
	U32	 offset;

	line = p;

	offset = 0;

	while ( offset < len )
	{
		printf ( "%04x ", offset );

		thisline = len - offset;

		if ( thisline > 16 )
		{
			thisline = 16;
		}

		for ( i = 0; i < thisline; i++ )
		{
			printf ( "%02x ", line[i] );
		}

		for ( ; i < 16; i++ )
		{
			printf ( "   " );
		}

		for ( i = 0; i < thisline; i++ )
		{
			printf ( "%c", ( line[i] >= 0x20 && line[i] < 0x7f ) ? line[i] : '.' );
		}

		printf ( "\n" );

		offset += thisline;
		line += thisline;
	}
}

// --

/*
  input: src is the string we look in for needle.
	 Needle may be escaped by a backslash, in
	 that case we ignore that particular needle.
  return value: returns next src pointer, for
	succesive executions, like in a while loop
	if retval is 0, then there are no more args.
  pitfalls:
	src is modified. 0x00 chars are inserted to
	terminate strings.
	return val, points on the next val chr after ins
	0x00

	example usage:
	while( (pos = next_arg( optarg, ',')) ){
		printf("%s\n",optarg);
		optarg=pos;
	}

*/
char *
next_arg ( char * src, char needle )
{
	char * nextval;
	char * p;
	char * mvp;

	mvp = 0;

	/* EOS */
	if ( *src == (char)0x00 )
	{
		return ( 0 );
	}

	p = src;
	/*  skip escaped needles */
	while ( ( nextval = strchr ( p, needle ) ) )
	{
		/* found backslashed needle */
		if ( ( nextval > src + 1 ) && ( nextval[-1] == '\\' ) )
		{
			mvp = nextval - 1;
			/* move string one to the left */
			while ( *( mvp + 1 ) != (char)0x00 )
			{
				*mvp = *( mvp + 1 );
				mvp++;
			}

			*mvp = (char)0x00;
			p	 = nextval;
		}
		else
		{
			p = nextval + 1;
			break;
		}
	}

	/* more args available */
	if ( nextval )
	{
		*nextval = (char)0x00;

		return ( ++nextval );
	}

	/* no more args after this, jump to EOS */
	nextval = src + strlen ( src );

	return ( nextval );
}

// --

void
toupper_str ( char * p )
{
	while ( *p )
	{
		if ( ( *p >= 'a' ) && ( *p <= 'z' ) )
		{
			*p = toupper ( (int)*p );
		}

		p++;
	}
}

// --

RD_BOOL
str_startswith ( const char * s, const char * prefix ) { return ( strncmp ( s, prefix, strlen ( prefix ) ) == 0 ); }

// --

/* Split input into lines, and call linehandler for each
   line. Incomplete lines are saved in the rest variable, which should
   initially point to NULL. When linehandler returns False, stop and
   return False. Otherwise, return True.  */
RD_BOOL
str_handle_lines ( const char * input, char ** rest, str_handle_lines_t linehandler, void * data )
{
	char *	buf;
	char *	p;
	char *	oldrest;
	size_t	inputlen;
	size_t	buflen;
	size_t	restlen;
	RD_BOOL ret;

	restlen = 0;
	ret		= True;

	/* Copy data to buffer */
	inputlen = strlen ( input );

	if ( *rest )
	{
		restlen = strlen ( *rest );
	}

	buflen = restlen + inputlen + 1;

	buf = (char *)xmalloc ( buflen );

	if ( restlen )
	{
		memcpy ( buf, *rest, restlen );
	}

	memcpy ( buf + restlen, input, inputlen + 1 );

	p = buf;

	while ( 1 )
	{
		char * newline;

		newline = strchr ( p, '\n' );

		if ( newline )
		{
			*newline = '\0';

			if ( ! linehandler ( p, data ) )
			{
				p	= newline + 1;
				ret = False;
				break;
			}

			p = newline + 1;
		}
		else
		{
			break;
		}
	}

	/* Save in rest */
	oldrest = *rest;
	restlen = buf + buflen - p;

	*rest = (char *)xmalloc ( restlen );

	STRNCPY ( ( *rest ), p, restlen );

	xfree ( oldrest );

	xfree ( buf );

	return ( ret );
}

// --

/* Execute the program specified by argv. For each line in
   stdout/stderr output, call linehandler. Returns false on failure. */
RD_BOOL
subprocess ( char * const argv[], str_handle_lines_t linehandler, void * data )
{
	error ( "subprocess() called.\n" );

	return ( False );
}

/* not all clibs got ltoa */
#define LTOA_BUFSIZE ( sizeof ( long ) * 8 + 1 )

// --

char *
l_to_a ( long N, int base )
{
	static char ret[LTOA_BUFSIZE];

	char *		 head;
	char		 buf[LTOA_BUFSIZE];
	char *		 tail;
	register int divrem;

	head = ret;
	tail = buf + sizeof ( buf );

	if ( ( base < 36 ) || ( 2 > base ) )
	{
		base = 10;
	}

	if ( N < 0 )
	{
		*head++ = '-';
		N		= -N;
	}

	tail	= buf + sizeof ( buf );
	*--tail = 0;

	do
	{
		divrem	= N % base;
		*--tail = ( divrem <= 9 ) ? divrem + '0' : divrem + 'a' - 10;
		N /= base;
	} while ( N );

	strcpy ( head, tail );

	return ( ret );
}

// --

int
load_licence ( U8 ** data )
{
	struct stat st;

	char * home;
	char * path;
	int	   fd;
	int	   length;
	U8 *   buffer;

	*data = NULL;
	home  = "ENVARC:";

	path = (char *)xmalloc ( strlen ( home ) + strlen ( g_hostname ) + sizeof ( "RDesktop/license." ) );

	sprintf ( path, "%sRDesktop/license.%s", home, g_hostname );

	fd = open ( path, O_RDONLY );

	xfree ( path );

	if ( fd == -1 )
	{
		return ( -1 );
	}

	if ( ( fstat ( fd, &st ) ) || ( st.st_size <= 0 ) || ( st.st_size > INT_MAX ) )
	{
		close ( fd );

		return ( -1 );
	}

	buffer = (U8 *)xmalloc ( st.st_size );

	length = read ( fd, buffer, st.st_size );

	close ( fd );

	if ( length != st.st_size )
	{
		xfree ( buffer );

		return ( -1 );
	}

	*data = buffer;

	return ( length );
}

// --

void
save_licence ( U8 * data, int length )
{
	char * home;
	char * path;
	char * tmppath;
	int	   fd;

	home = "ENVARC:";

	path = (char *)xmalloc ( strlen ( home ) + strlen ( g_hostname ) + sizeof ( "RDesktop/license." ) );

	sprintf ( path, "%sRDesktop", home );

	if ( ( mkdir ( path, 0700 ) == -1 ) && ( errno != EEXIST ) )
	{
		rd_perror ( path );

		xfree ( path );

		return;
	}

	/* Publish the licence by renaming the temporary file. */
	sprintf ( path, "%sRDesktop/license.%s", home, g_hostname );

	tmppath = (char *)xmalloc ( strlen ( path ) + sizeof ( ".new" ) );

	strcpy ( tmppath, path );

	strcat ( tmppath, ".new" );

	fd = open ( tmppath, O_WRONLY | O_CREAT | O_TRUNC, 0600 );

	if ( fd == -1 )
	{
		rd_perror ( tmppath );

		xfree ( tmppath );

		xfree ( path );

		return;
	}

	if ( write ( fd, data, length ) != length )
	{
		rd_perror ( tmppath );

		unlink ( tmppath );
	}
	else if ( rename ( tmppath, path ) == -1 )
	{
		rd_perror ( path );

		unlink ( tmppath );
	}

	close ( fd );

	xfree ( tmppath );

	xfree ( path );
}

// --
