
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
  Amiga front-end etc
  Copyright (C) Martin Blom 2004-2005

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

#include <dos/dos.h>
#include <workbench/startup.h>
#include <workbench/workbench.h>

#include <proto/asl.h>
#include <proto/cybergraphics.h>
#include <proto/dos.h>
#include <proto/exec.h>
#include <proto/graphics.h>
#include <proto/icon.h>
#include <proto/iffparse.h>
#include <proto/intuition.h>
#include <proto/keymap.h>
#include <proto/layers.h>
#include <proto/locale.h>
#include <proto/utility.h>
#include <proto/wb.h>

#include <proto/bsdsocket.h>
#include <proto/usergroup.h>
#include <proto/amissl.h>
#include <proto/amisslmaster.h>
#include <libraries/amisslmaster.h>
#include <signal.h>
#include "ssl.h"

#ifndef CurrentDir
#define CurrentDir( lock ) SetCurrentDir ( lock )
#endif
#ifndef GetProgramName
#define GetProgramName( name, size ) GetCliProgramName ( name, size )
#endif

#include <ctype.h>		/* isalpha */
#include <errno.h>
#include <stdarg.h>		/* va_list va_start va_end */
#include <unistd.h>		/* read close getuid getgid getpid getppid gethostname */
#include <pwd.h>		/* getpwuid */
#include <sys/signal.h> /* SIGINT */

#include "country_codes.h"

extern int				   amiga_left;
extern int				   amiga_top;
extern STRPTR			   amiga_pubscreen_name;
extern ULONG			   amiga_screen_id;
extern struct DiskObject * amiga_icon;

extern char	   g_title[64];
extern char	   g_username[64];
extern char	   g_hostname[16];
extern char	   g_keymapname[PATH_MAX];
extern int	   g_keylayout;
extern int	   g_width;
extern int	   g_height;
extern int	   g_tcp_port_rdp;
extern int	   g_server_depth;
extern int	   g_win_button_size;
extern RD_BOOL g_bitmap_compression;
extern RD_BOOL g_sendmotion;
extern RD_BOOL g_encryption;
extern RD_BOOL g_nla;
extern const char *g_certsha256;
extern RD_BOOL g_packet_encryption;
extern RD_BOOL g_desktop_save;
extern RD_BOOL g_polygon_ellipse_orders;
extern RD_BOOL g_fullscreen;
extern RD_BOOL g_grab_keyboard;
extern RD_BOOL g_hide_decorations;
extern RD_BOOL g_use_rdp5;
extern RD_BOOL g_console_session;
extern RD_BOOL g_numlock_sync;
extern RD_BOOL g_owncolmap;
extern RD_BOOL g_ownbackstore;
extern U32	   g_embed_wnd;
extern U32	   g_rdp5_performanceflags;
/* Session Directory redirection */
extern RD_BOOL g_redirect;
extern char	   g_redirect_server[64];
extern char	   g_redirect_domain[16];
extern char	   g_redirect_password[64];
extern char	   g_redirect_username[64];
extern char	   g_redirect_cookie[128];
extern U32	   g_redirect_flags;
extern RD_BOOL g_bitmap_cache_persist_enable;

#ifdef WITH_RDPSND
extern RD_BOOL g_rdpsnd;
extern int	   amiga_audio_unit;
#endif

extern RDPDR_DEVICE g_rdpdr_device[];
extern U32			g_num_devices;
extern char *		g_rdpdr_clientname;

U32 ext_disc_reason = 0;

static void show_disconnect_reason ( U16 reason );

#ifndef ForeachNode
#define ForeachNode( list, node ) for ( node = ( (struct List *)list )->lh_Head; node->ln_Succ != NULL; node = node->ln_Succ )
#endif

const char version[] = "$VER: " PACKAGE_STRING " [AmigaOS 4] "
					   "(C) 2005-2007 Joerg Strohmayer; "
					   "(C) 2001-2008 Martin Blom; "
					   "(C) 1999-2005 Matthew Chapman et al."
					   "\0$STACK: 524288";

struct CyberGfxIFace *	   ICyberGfx	 = NULL;
struct UserGroupIFace *	   IUserGroup	 = NULL;
struct AmiSSLIFace *	   IAmiSSL		 = NULL;
struct AmiSSLMasterIFace * IAmiSSLMaster = NULL;
struct KeymapIFace *	   IKeymap		 = NULL;
const char *			   __stdiowin	 = "CON:64/48/800/200/RDesktop/AUTO/CLOSE/WAIT/INACTIVE";
struct Library *		   CyberGfxBase	 = NULL;

static const char template[] = "SERVER/A,USER/K,DOMAIN/K,PASSWORD/K,CLIENT/K,CONSOLE/S,FRENCH/S,"
							   "NOENC=NOENCRYPTION/S,SHELL/K,DIR=DIRECTORY/K,LEFT/K/N,TOP/K/N,"
							   "W=WIDTH/K/N,H=HEIGHT/K/N,D=DEPTH/K/N,PUBSCREEN/K,TITLE/K,"
							   "FS=FULLSCREEN/S,SCREENMODE/K/N,AUDIO/K/N,REMOTEAUDIO/S,"
							   "NOMOUSE/S,EXP=EXPERIENCE/K,RDP4/S,KEYMAP/K/N,RDPC=RDPCOMPRESSION/S,"
							   "PC=PERSISTENTCACHE/S,SM=SLOWMOUSE/S,NLA/S,CERTSHA256/K";

static const char wbtemplate[] = "SERVER/A/K,USER/K,DOMAIN/K,PASSWORD/K,CLIENT/K,CONSOLE/S,FRENCH/S,"
								 "NOENC=NOENCRYPTION/S,SHELL/K,DIR=DIRECTORY/K,LEFT/K/N,TOP/K/N,"
								 "W=WIDTH/K/N,H=HEIGHT/K/N,D=DEPTH/K/N,PUBSCREEN/K,TITLE/K,"
								 "FS=FULLSCREEN/S,SCREENMODE/K/N,AUDIO/K/N,REMOTEAUDIO/S,"
								 "NOMOUSE/S,EXP=EXPERIENCE/K,RDP4/S,KEYMAP/K/N,RDPC=RDPCOMPRESSION/S,"
								 "PC=PERSISTENTCACHE/S,SM=SLOWMOUSE/S,NLA/S,CERTSHA256/K,IGNORE/F";

static LONG def_size  = 0;
static LONG def_depth = 0;

static struct
{
	STRPTR	a_server;
	STRPTR	a_user;
	STRPTR	a_domain;
	STRPTR	a_password;
	STRPTR	a_client;
	ULONG	a_console;
	ULONG	a_french;
	ULONG	a_noenc;
	STRPTR	a_shell;
	STRPTR	a_dir;
	ULONG * a_left;
	ULONG * a_top;
	LONG *	a_width;
	LONG *	a_height;
	LONG *	a_depth;
	STRPTR	a_pubscreen;
	STRPTR	a_title;
	ULONG	a_fullscreen;
	ULONG * a_screenmode;
	ULONG * a_audio;
	ULONG	a_remoteaudio;
	ULONG	a_nomouse;
	STRPTR	a_experience;
	ULONG	a_rdp4;
	ULONG * a_keymap;
	ULONG	a_rdp_compression;
	ULONG	a_persist_cache;
	ULONG	a_slowmouse;
	ULONG a_nla;
	STRPTR a_certsha256;
	STRPTR a_ignore;
} a_args = {
	.a_width = &def_size,
	.a_height = &def_size,
	.a_depth = &def_depth,
	.a_experience = "56K"
};

static struct WBStartup * wb_msg = NULL;
int						  a_slowmouse;

// --

static void
rdesktop_reset_state ( void )
{
	rdp_reset_state ();
}

// --

static RD_BOOL
read_password ( char * password, int size )
{
	RD_BOOL ret;
	char *	p;

	ret = False;

	fprintf ( stderr, "Password: \e[8m" );

	if ( fgets ( password, size, stdin ) != NULL )
	{
		ret = True;

		/* strip final newline */
		p = strchr ( password, '\n' );

		if ( p != NULL )
		{
			*p = 0;
		}
	}

	fprintf ( stderr, "\e[28m\n" );

	return ( ret );
}

// --

static void
parse_server_and_port ( char * server )
{
	char * p;

	p = strchr ( server, ':' );

	if ( p != NULL )
	{
		g_tcp_port_rdp = strtol ( p + 1, NULL, 10 );

		*p = 0;
	}
}

enum
{
	UI_INIT			 = 1,
	RDPSND_INIT		 = 2,
	RDPDR_INIT		 = 4,
	RDP_CONNECT		 = 8,
	UI_CREATE_WINDOW = 16
};

static int startup = 0;

// --

static void
cleanup ( void )
{
	extern int g_pstcache_fd[8];
	int		   i;

	if ( ext_disc_reason >= 2 )
	{
		show_disconnect_reason ( ext_disc_reason );
	}

	if ( startup & RDPSND_INIT )
	{
#ifdef WITH_RDPSND
		rdpsnd_deinit ();
#endif
	}

	if ( startup & UI_CREATE_WINDOW )
	{
		cache_save_state ();

		cache_destroy ();

		ui_destroy_window ();
	}

	for ( i = 0; i < 8; ++i )
	{
		if ( g_pstcache_fd[i] )
		{
			rd_close_file ( g_pstcache_fd[i] );

			g_pstcache_fd[i] = 0;
		}
	}

	if ( startup & RDP_CONNECT )
	{
		DEBUG ( ( "Disconnecting...\n" ) );

		rdp_disconnect ();
	}

	if ( startup & UI_INIT )
	{
		ui_deinit ();
	}

	if ( amiga_icon != NULL )
	{
		FreeDiskObject ( amiga_icon );
	}

	if ( IAmiSSL )
	{
		sec_free_keys ();

		ssl_deinit ();

		/* Finish OpenSSL cleanup while AmiSSL still has the task state. */
		OPENSSL_cleanup ();

		CloseAmiSSL ();

		IAmiSSL = NULL;
	}

	if ( IAmiSSLMaster )
	{
		struct Library * LibBase;

		LibBase = ( (struct Interface *)IAmiSSLMaster )->Data.LibBase;

		DropInterface ( (struct Interface *)IAmiSSLMaster );

		IAmiSSLMaster = NULL;

		CloseLibrary ( LibBase );
	}

	if ( IUserGroup )
	{
		struct Library * LibBase;

		LibBase = ( (struct Interface *)IUserGroup )->Data.LibBase;

		DropInterface ( (struct Interface *)IUserGroup );

		IUserGroup = NULL;

		CloseLibrary ( LibBase );
	}

	if ( IKeymap )
	{
		struct Library * LibBase;

		LibBase = ( (struct Interface *)IKeymap )->Data.LibBase;

		DropInterface ( (struct Interface *)IKeymap );

		IKeymap = NULL;

		CloseLibrary ( LibBase );
	}

	if ( ICyberGfx )
	{
		DropInterface ( (struct Interface *)ICyberGfx );

		ICyberGfx = NULL;
	}

	CloseLibrary ( CyberGfxBase );

	CyberGfxBase = NULL;
}

// --

/* A tool type is a single value even when it contains ReadArgs separators. */
static size_t
wb_tooltype_argument ( const char *entry, char *out )
{
	const char *value;
	const char *key_end;
	const char *quoted;
	size_t key_len;
	size_t length;
	unsigned char ch;
	RD_BOOL credential;

	length = strlen(entry);

	value = strchr(entry, '=');

	if ( value )
	{
		key_end = value++;

		while( ( key_end > entry ) && ( isspace((unsigned char)key_end[-1]) ) )
		{
			--key_end;
		}

		key_len = key_end - entry;
		credential = ( ( key_len == 4 ) && ( ! Strnicmp(entry, "USER", key_len) ) ) ||
			( ( key_len == 6 ) && ( ! Strnicmp(entry, "DOMAIN", key_len) ) ) ||
			( ( key_len == 8 ) && ( ! Strnicmp(entry, "PASSWORD", key_len) ) );

		quoted = value;

		while( isspace((unsigned char)*quoted) )
		{
			++quoted;
		}

		/* Preserve existing icon settings that already use AmigaDOS quoting. */
		if ( ( credential ) && ( *quoted != '"' ) )
		{
			length = value - entry;

			if ( out )
			{
				memcpy(out, entry, length);

				out[length] = '"';
			}

			++length;

			while( ( ch = (unsigned char)*value++ ) != 0 )
			{
				if ( ( ch == '*' ) || ( ch == '"' ) || ( ch == '\n' ) )
				{
					if ( out )
					{
						out[length] = '*';
					}

					++length;
				}

				if ( out )
				{
					out[length] = ch == '\n' ? 'N' : ch;
				}

				++length;
			}

			if ( out )
			{
				out[length] = '"';
				out[length + 1] = 0;
			}

			return ( length + 1 );
		}
	}

	if ( out )
	{
		memcpy(out, entry, length + 1);
	}

	return ( length );
}

// --

/* Client program */
int
main ( int argc, char * argv[] )
{
	char			server[64] = "";
	char			fullhostname[64];
	char			domain[16];
	char			password[64];
	char			shell[256];
	char			directory[256];
	char certificate_fingerprint[65];
	struct passwd * pw;
	struct Locale * locale;

	RD_BOOL prompt_password;
	RD_BOOL deactivated;
	U32		flags;
	char *	p;

	deactivated = False;

	char			pubscreen[64];
	struct RDArgs * rdargs;
	struct RDArgs * wb_rdargs;

	char * wbargs;
	int	   rc;
	int	   run_count;
	BOOL   continue_connect;

	rdargs			 = NULL;
	wb_rdargs		 = NULL;
	wbargs			 = NULL;
	rc				 = RETURN_OK;
	run_count		 = 0;	 /* Session Directory support */
	continue_connect = True; /* Session Directory support */

	if ( argc == 0 )
	{
		wb_msg = (struct WBStartup *)argv;
	}

	rd_trace ( "Started from %s.", wb_msg ? "Workbench" : "Shell" );

	atexit ( cleanup );

	// We handle it ourselves
	signal ( SIGINT, SIG_IGN );
	{
		struct Library * LibBase;

		LibBase = OpenLibrary ( "keymap.library", 36 );

		if ( NULL != LibBase )
		{
			IKeymap = (struct KeymapIFace *)GetInterface ( LibBase, "main", 1, NULL );

			if ( ! IKeymap )
			{
				CloseLibrary ( LibBase );
			}
		}

		if ( NULL == IKeymap )
		{
			error ( "Unable to open '%s'.\n", "keymap.library" );

			return ( RETURN_FAIL );
		}

		LibBase = OpenLibrary ( "usergroup.library", 0L );

		if ( LibBase )
		{
			IUserGroup = (struct UserGroupIFace *)GetInterface ( LibBase, "main", 1, NULL );

			if ( ! IUserGroup )
			{
				CloseLibrary ( LibBase );
			}
		}

		if ( ( ! LibBase ) || ( ! IUserGroup ) )
		{
			error ( "Unable to open '%s'.\n", "usergroup.library" );

			return ( RETURN_FAIL );
		}

		LibBase = OpenLibrary ( "amisslmaster.library", AMISSLMASTER_MIN_VERSION );

		if ( LibBase )
		{
			IAmiSSLMaster = (struct AmiSSLMasterIFace *)GetInterface ( LibBase, "main", 1, NULL );

			if ( ! IAmiSSLMaster )
			{
				CloseLibrary ( LibBase );
			}
		}

		if ( ( ! LibBase ) || ( ! IAmiSSLMaster ) )
		{
			error ( "Unable to open '%s'.\n", "amisslmaster.library" );

			return ( RETURN_FAIL );
		}

		if ( OpenAmiSSLTags ( AMISSL_CURRENT_VERSION, AmiSSL_UsesOpenSSLStructs, TRUE, AmiSSL_GetIAmiSSL, &IAmiSSL,
							  AmiSSL_ISocket, ISocket, AmiSSL_ErrNoPtr, &errno, TAG_DONE )
			 != 0 )
		{
			error ( "Unable to initialize AmiSSL.\n" );

			return ( RETURN_FAIL );
		}

		if ( ! ssl_init () )
		{
			error ( "AmiSSL could not load RC4 from the OpenSSL legacy provider.\n" );

			return ( RETURN_FAIL );
		}

		SetErrnoPtr ( &errno, 4 );
	}

	CyberGfxBase = OpenLibrary ( "cybergraphics.library", 40 );

	if ( CyberGfxBase )
	{
		ICyberGfx = (struct CyberGfxIFace *)GetInterface ( CyberGfxBase, "main", 1, NULL );

		if ( ! ICyberGfx )
		{
			CloseLibrary ( CyberGfxBase );

			CyberGfxBase = NULL;
		}
	}

	// Don't care if we're unable to open it

	flags			= RDP_LOGON_NORMAL;
	prompt_password = False;
	domain[0] = password[0] = shell[0] = directory[0] = 0;

	strcpy ( g_keymapname, "en-us" );

	g_embed_wnd = 0;

	g_num_devices = 0;

	pw = getpwuid ( getuid () );

	if ( ( pw != NULL ) && ( pw->pw_name != NULL ) )
	{
		a_args.a_user = pw->pw_name;
	}

	if ( gethostname ( fullhostname, sizeof ( fullhostname ) ) != -1 )
	{
		p = strchr ( fullhostname, '.' );

		if ( p != NULL )
		{
			*p = 0;
		}

		a_args.a_client = fullhostname;
	}

	locale = OpenLocale ( NULL );

	if ( locale != NULL )
	{
		struct ContryCodes * cc;

		cc = amiga_country_codes;

		char code[5];

		code[0] = ( locale->loc_CountryCode >> 24 ) & 255;
		code[1] = ( locale->loc_CountryCode >> 16 ) & 255;
		code[2] = ( locale->loc_CountryCode >> 8 ) & 255;
		code[3] = ( locale->loc_CountryCode >> 0 ) & 255;
		code[4] = '\0';

		for ( cc = amiga_country_codes; cc->Country != NULL; ++cc )
		{
			if ( strcmp ( code, cc->Alpha3 ) == 0 )
			{
				g_keylayout = cc->WindowsLocaleCode;
				goto got_it;
			}
		}

		for ( cc = amiga_country_codes; cc->Country != NULL; ++cc )
		{
			if ( strcmp ( code, cc->DistinguishingSign ) == 0 )
			{
				g_keylayout = cc->WindowsLocaleCode;
				goto got_it;
			}
		}

		for ( cc = amiga_country_codes; cc->Country != NULL; ++cc )
		{
			if ( strcmp ( code, cc->Alpha2 ) == 0 )
			{
				g_keylayout = cc->WindowsLocaleCode;
				goto got_it;
			}
		}

		for ( cc = amiga_country_codes; cc->Country != NULL; ++cc )
		{
			if ( strcmp ( code, cc->Extra ) == 0 )
			{
				g_keylayout = cc->WindowsLocaleCode;
				goto got_it;
			}
		}

	got_it:
		CloseLocale ( locale );
	}

	if ( argc == 0 )
	{
		struct DiskObject * icon;

		BPTR cd;
		int	 length;
		int	 i;
		int	 t;

		length = 1; // space for one nul character

		cd = CurrentDir ( 0 );

		for ( i = wb_msg->sm_NumArgs - 1; i >= 0; --i )
		{
			CurrentDir ( wb_msg->sm_ArgList[i].wa_Lock );

			icon = GetDiskObject ( wb_msg->sm_ArgList[i].wa_Name );

			if ( ! amiga_icon )
			{
				amiga_icon = icon;
			}

			if ( ( icon != NULL ) && ( icon->do_ToolTypes != NULL ) )
			{
				for ( t = 0; icon->do_ToolTypes[t] != NULL; ++t )
				{
					char * tt;

					tt = icon->do_ToolTypes[t];

					if ( ( isalpha ( (unsigned char)tt[0] ) ) && ( Strnicmp ( tt, "WINDOW", 6 ) != 0 ) )
					{
						// Add length + space
						length += wb_tooltype_argument(tt, NULL) + 1;
					}
				}
			}

			if ( ( icon != NULL ) && ( icon != amiga_icon ) )
			{
				FreeDiskObject ( icon );
			}
		}

		wbargs = malloc ( length );

		if ( wbargs != NULL )
		{
			wbargs[0] = 0;

			for ( i = wb_msg->sm_NumArgs - 1; i >= 0; --i )
			{
				CurrentDir ( wb_msg->sm_ArgList[i].wa_Lock );

				icon = GetDiskObject ( wb_msg->sm_ArgList[i].wa_Name );

				if ( ( icon != NULL ) && ( icon->do_ToolTypes != NULL ) )
				{
					for ( t = 0; icon->do_ToolTypes[t] != NULL; ++t )
					{
						char * tt;

						tt = icon->do_ToolTypes[t];

						if ( ( isalpha ( (unsigned char)tt[0] ) ) && ( Strnicmp ( tt, "WINDOW", 6 ) != 0 ) )
						{
							int	   tt_len;
							char * args;

							args = wbargs;

							for ( tt_len = 0; isalnum ( (unsigned char)tt[tt_len] ); ++tt_len )
							{
								;
							}

							while ( 1 )
							{
								if ( ( Strnicmp ( args, tt, tt_len ) == 0 ) && ( ! isalnum ( (unsigned char)args[tt_len] ) ) )
								{
									break;
								}
								else
								{
									while ( *args != 0 )
									{
										++args;

										if ( *args == '\n' )
										{
											++args;
											break;
										}
									}

									if ( *args == 0 )
									{
										wb_tooltype_argument(tt, args);

										strcat ( args, "\n" ); // Marker!

										break;
									}
								}
							}
						}
					}
				}

				if ( icon != NULL )
				{
					FreeDiskObject ( icon );
				}
			}

			// Fix for ReadArgs: replace all but the last LF with a space
			length = strlen ( wbargs );

			for ( i = 0; i < length - 1; ++i )
			{
				if ( wbargs[i] == '\n' )
				{
					wbargs[i] = ' ';
				}
			}

			wb_rdargs = AllocDosObjectTags ( DOS_RDARGS, TAG_DONE );

			if ( wb_rdargs != NULL )
			{
				wb_rdargs->RDA_Source.CS_Buffer = wbargs;
				wb_rdargs->RDA_Source.CS_Length = length;
				wb_rdargs->RDA_Source.CS_CurChr = 0;
			}
		}

		CurrentDir ( cd );

		if ( ! wb_rdargs )
		{
			free ( wbargs );

			error ( "Unable to allocate Workbench arguments.\n" );

			return ( RETURN_FAIL );
		}
	}

	if ( ! amiga_icon )
	{
		BPTR cd;

		cd = CurrentDir ( GetProgramDir () );

		char name[256];

		if ( GetProgramName ( name, sizeof ( name ) ) )
		{
			amiga_icon = GetDiskObjectNew ( name[0] ? name : "RDesktop" );
		}

		CurrentDir ( cd );
	}

	if ( 0 == argc )
	{
		rdargs = ReadArgs ( wbtemplate, (LONG *)&a_args, wb_rdargs );
	}
	else
	{
		rdargs = ReadArgs ( template, (LONG *)&a_args, rdargs );
	}

	if ( ! rdargs )
	{
		char txt[128];

		Fault ( IoErr (), NULL, txt, sizeof ( txt ) );

		if ( wb_rdargs )
		{
			FreeDosObject ( DOS_RDARGS, wb_rdargs );
		}

		free ( wbargs );

		error ( "%s\n", txt );

		return ( RETURN_ERROR );
	}

	if ( ! a_args.a_user )
	{
		error ( "Could not determine username.\nYou have to specify it manually.\n" );

		rc = RETURN_ERROR;
	}

	if ( ! a_args.a_client )
	{
		error ( "Could not determine client name.\nYou have to specify it manually.\n" );

		rc = RETURN_ERROR;
	}

	if ( a_args.a_server != NULL )
	{
		STRNCPY ( server, a_args.a_server, sizeof ( server ) );
	}

	if ( a_args.a_user != NULL )
	{
		STRNCPY ( g_username, a_args.a_user, sizeof ( g_username ) );
	}

	if ( a_args.a_domain != NULL )
	{
		STRNCPY ( domain, a_args.a_domain, sizeof ( domain ) );
	}

	if ( a_args.a_shell != NULL )
	{
		STRNCPY ( shell, a_args.a_shell, sizeof ( shell ) );
	}

	if ( a_args.a_dir != NULL )
	{
		STRNCPY ( directory, a_args.a_dir, sizeof ( directory ) );
	}

	if ( a_args.a_certsha256 )
	{
		if ( ( strspn ( a_args.a_certsha256, "0123456789abcdefABCDEF" ) != sizeof ( certificate_fingerprint ) - 1 )
			|| ( a_args.a_certsha256[sizeof ( certificate_fingerprint ) - 1] ) )
		{
			error ( "Invalid CERTSHA256. Enter exactly 64 hexadecimal digits without spaces or colons.\n" );

			rc = RETURN_ERROR;
		}
		else
		{
			memcpy ( certificate_fingerprint, a_args.a_certsha256, sizeof ( certificate_fingerprint ) );

			g_certsha256 = certificate_fingerprint;
		}
	}

	g_nla = ( a_args.a_nla ) || ( g_certsha256 );

	if ( ( g_nla ) && ( a_args.a_rdp4 ) )
	{
		error("NLA requires RDP5 mode.\n");

		rc = RETURN_ERROR;
	}

	if ( a_args.a_password != NULL )
	{
		STRNCPY ( password, a_args.a_password, sizeof ( password ) );

		flags |= RDP_LOGON_AUTO;
	}

	if ( a_args.a_client != NULL )
	{
		STRNCPY ( g_hostname, a_args.a_client, sizeof ( g_hostname ) );
	}

	if ( a_args.a_pubscreen != NULL )
	{
		STRNCPY ( pubscreen, a_args.a_pubscreen, sizeof ( pubscreen ) );

		amiga_pubscreen_name = pubscreen;
	}

	if ( a_args.a_screenmode != NULL )
	{
		amiga_screen_id		= *a_args.a_screenmode;
		a_args.a_fullscreen = TRUE;
	}

	g_fullscreen = a_args.a_fullscreen;

	if ( a_args.a_left != NULL )
	{
		amiga_left = *a_args.a_left;
	}

	if ( a_args.a_top != NULL )
	{
		amiga_top = *a_args.a_top;
	}

	if ( ( a_args.a_fullscreen ) && ( ( a_args.a_left != NULL ) || ( a_args.a_top != NULL ) || ( a_args.a_pubscreen != NULL ) ) )
	{
		warning ( "The LEFT, TOP and PUBSCREEN arguments are ignored in fullscreen mode.\n" );
	}

	g_width	 = *a_args.a_width;
	g_height = *a_args.a_height;

	g_encryption		= ! a_args.a_french;
	g_packet_encryption = ! a_args.a_noenc;
	g_sendmotion		= ! a_args.a_nomouse;
#ifdef WITH_RDPSND
	if ( a_args.a_audio != NULL )
	{
		amiga_audio_unit = *a_args.a_audio;
	}
#endif
	if ( a_args.a_remoteaudio )
	{
		flags |= RDP_LOGON_LEAVE_AUDIO;

		if ( a_args.a_audio != NULL )
		{
			warning ( "The AUDIO argument is ignored when REMOTEAUDIO is used.\n" );
		}
	}
#ifdef WITH_RDPSND
	else
	{
		g_rdpsnd = True;
	}
#endif

	if ( a_args.a_title != NULL )
	{
		STRNCPY ( g_title, a_args.a_title, sizeof ( g_title ) );
	}

	g_server_depth = *a_args.a_depth;

	if ( ( g_server_depth < 0 )
		 || ( ( g_server_depth > 8 ) && ( g_server_depth != 16 ) && ( g_server_depth != 15 ) && ( g_server_depth != 24 ) ) )
	{
		error ( "invalid server colour depth.\n" );

		rc = RETURN_ERROR;
	}

	if ( a_args.a_experience != NULL )
	{
		toupper_str ( a_args.a_experience );

		if ( strcmp ( "28K8", a_args.a_experience ) == 0 )
		{
			g_rdp5_performanceflags = RDP5_NO_WALLPAPER | RDP5_NO_FULLWINDOWDRAG | RDP5_NO_MENUANIMATIONS | RDP5_NO_THEMING;
		}
		else if ( strcmp ( "56K", a_args.a_experience ) == 0 )
		{
			g_rdp5_performanceflags = RDP5_NO_WALLPAPER | RDP5_NO_FULLWINDOWDRAG | RDP5_NO_MENUANIMATIONS;
		}
		else if ( strcmp ( "DSL", a_args.a_experience ) == 0 )
		{
			g_rdp5_performanceflags = RDP5_NO_WALLPAPER;
		}
		else if ( strcmp ( "LAN", a_args.a_experience ) == 0 )
		{
			g_rdp5_performanceflags = RDP5_DISABLE_NOTHING;
		}
		else
		{
			error ( "Illegal EXPERIENCE value: %s\n", a_args.a_experience );

			rc = RETURN_ERROR;
		}
	}

	g_console_session = a_args.a_console;
	g_use_rdp5		  = ! a_args.a_rdp4;

	if ( a_args.a_keymap != NULL )
	{
		g_keylayout = *a_args.a_keymap;
	}

	if ( a_args.a_rdp_compression )
	{
		flags |= ( RDP_LOGON_COMPRESSION | RDP_LOGON_COMPRESSION2 );
	}

	g_bitmap_cache_persist_enable = a_args.a_persist_cache;

	if ( ( g_sendmotion ) && ( a_args.a_slowmouse ) )
	{
		a_slowmouse	 = True;
		g_sendmotion = False;
	}

	if ( server[0] == 0 )
	{
		error ( "No server specified\n" );

		rc = RETURN_ERROR;
	}

	parse_server_and_port ( server );

	if ( strcmp ( password, "-" ) == 0 )
	{
		read_password ( password, sizeof ( password ) );
	}

	if ( g_title[0] == 0 )
	{
		snprintf ( g_title, sizeof ( g_title ), "RDesktop - %.*s", (int)( sizeof ( g_title ) - sizeof ( "RDesktop - " ) ),
				   server );
	}

	FreeArgs ( rdargs );

	if ( wb_rdargs )
	{
		FreeDosObject ( DOS_RDARGS, wb_rdargs );
	}

	free ( wbargs );

	// We don't support this at the moment
	g_polygon_ellipse_orders = False;

#define PRINTS( s ) //					printf( "%s: %s\n", #s, s );
#define PRINTI( i ) // printf( "%s: %d\n", #i, i );

	PRINTI ( amiga_left );

	PRINTI ( amiga_top );

	PRINTI ( amiga_screen_id );

	PRINTS ( amiga_pubscreen_name );

	PRINTS ( g_title );

	PRINTS ( g_username );

	PRINTS ( g_hostname );

	PRINTS ( g_keymapname );

	PRINTI ( g_keylayout );

	PRINTI ( g_width );

	PRINTI ( g_height );

	PRINTI ( tcp_port_rdp );

	PRINTI ( g_server_depth );

	PRINTI ( g_win_button_size );

	PRINTI ( g_bitmap_compression );

	PRINTI ( g_sendmotion );

	PRINTI ( g_encryption );

	PRINTI ( g_packet_encryption );

	PRINTI ( g_desktop_save );

	PRINTI ( g_fullscreen );

	PRINTI ( g_grab_keyboard );

	PRINTI ( g_hide_decorations );

	PRINTI ( g_use_rdp5 );

	PRINTI ( g_console_session );

	PRINTI ( g_numlock_sync );

	PRINTI ( g_owncolmap );

	PRINTI ( g_ownbackstore );

	PRINTI ( g_embed_wnd );

	PRINTI ( g_rdp5_performanceflags );

	if ( rc != RETURN_OK )
	{
		return ( rc );
	}

	if ( ! ui_init () )
	{
		rd_trace ( "Could not initialize the Amiga display." );

		return ( RETURN_FAIL );
	}

	startup |= UI_INIT;

#ifdef WITH_RDPSND
	if ( ( g_rdpsnd ) && ( rdpsnd_init ( NULL ) ) )
	{
		startup |= RDPSND_INIT;
	}
#endif
	rdpdr_init ();

	startup |= RDPDR_INIT;

	while ( ( run_count < 2 ) && ( continue_connect ) ) /* add support for Session Directory; only reconnect once */
	{
		if ( run_count == 0 )
		{
			if ( ! rdp_connect ( server, flags, domain, password, shell, directory ) )
			{
				rd_trace ( "Connection setup failed." );

				return ( RETURN_FAIL );
			}
		}
		else if ( ! rdp_reconnect ( server, flags, domain, password, shell, directory, g_redirect_cookie ) )
		{
			return ( RETURN_FAIL );
		}

		startup |= RDP_CONNECT;

		/* By setting encryption to False here, we have an encrypted login
	   packet but unencrypted transfer of other packets */
		if ( ! g_packet_encryption )
		{
			g_encryption = False;
		}

		memset ( password, 0, sizeof ( password ) );

		if ( run_count == 0 )
		{
			cache_create ();

			if ( ! ui_create_window () )
			{
				rd_trace ( "Could not open the session window." );

				return ( RETURN_FAIL );
			}

			startup |= UI_CREATE_WINDOW;

			rd_trace ( "Session window opened." );
		}

		if ( continue_connect )
		{
			rdp_main_loop ( &deactivated, &ext_disc_reason );
		}

		rd_trace ( "Session ended (disconnect reason 0x%08lx).", (unsigned long)ext_disc_reason );

		rdp_disconnect ();

		startup &= ~RDP_CONNECT;

		if ( ( g_redirect == True ) && ( run_count == 0 ) ) /* Support for Session Directory */
		{
			/* reset state of major globals */
			rdesktop_reset_state ();

			STRNCPY ( domain, g_redirect_domain, sizeof ( domain ) );

			STRNCPY ( g_username, g_redirect_username, sizeof ( g_username ) );

			STRNCPY ( password, g_redirect_password, sizeof ( password ) );

			STRNCPY ( server, g_redirect_server, sizeof ( server ) );

			flags |= RDP_LOGON_AUTO;

			g_redirect = False;
		}
		else
		{
			continue_connect = False;
			break;
		}

		run_count++;
	}

	if ( deactivated )
	{
		return ( RETURN_OK );
	}
	else if ( ( ext_disc_reason == exDiscReasonAPIInitiatedDisconnect )
			  || ( ext_disc_reason == exDiscReasonAPIInitiatedLogoff ) )
	{
		return ( RETURN_OK );
	}
	else
	{
		return ( RETURN_WARN );
	}
}

void amiga_req ( char * prefix, char * txt );

// --

void
rd_trace ( const char * format, ... )
{
	va_list ap;
	char txt[256];

	va_start ( ap, format );

	vsnprintf ( txt, sizeof ( txt ), format, ap );

	va_end ( ap );

	DebugPrintF ( "RDesktop: %s\n", txt );
}

// --

static void
showmsg ( char * prefix, char * format, va_list ap )
{
	char txt[256];
	size_t length;

	vsnprintf ( txt, sizeof ( txt ), format, ap );

	length = strlen ( txt );

	DebugPrintF ( "RDesktop %s: %s%s", prefix, txt, ( ( length ) && ( txt[length - 1] == '\n' ) ) ? "" : "\n" );

	if ( ( ! wb_msg ) || ( ! IntuitionBase ) )
	{
		fprintf ( stderr, "%s: %s", prefix, txt );
	}
	else
	{
		if ( ( length ) && ( txt[length - 1] == '\n' ) )
		{
			txt[length - 1] = '\0';
		}

		amiga_req ( prefix, txt );
	}
}

// --

/* report an error */
void
error ( char * format, ... )
{
	va_list ap;

	va_start ( ap, format );

	showmsg ( "ERROR", format, ap );

	va_end ( ap );
}

// --

/* report a warning */
void
warning ( char * format, ... )
{
	va_list ap;

	va_start ( ap, format );

	showmsg ( "WARNING", format, ap );

	va_end ( ap );
}

// --

/* report an unimplemented protocol feature */
void
unimpl ( char * format, ... )
{
	va_list ap;

	va_start ( ap, format );

	showmsg ( "NOT IMPLEMENTED", format, ap );

	va_end ( ap );
}

// --

void
rd_perror ( const char *operation )
{
	int saved_errno;

	saved_errno = errno;

	DebugPrintF ( "RDesktop ERROR: %s: %s\n", operation, strerror ( saved_errno ) );

	errno = saved_errno;

	perror ( operation );

	errno = saved_errno;
}

// --

static void
show_disconnect_reason ( U16 reason )
{
	char * text;

	switch ( reason )
	{
		case exDiscReasonNoInfo:
			text = "No information available";
			break;

		case exDiscReasonAPIInitiatedDisconnect:
			text = "Server initiated disconnect";
			break;

		case exDiscReasonAPIInitiatedLogoff:
			text = "Server initiated logoff";
			break;

		case exDiscReasonServerIdleTimeout:
			text = "Server idle timeout reached";
			break;

		case exDiscReasonServerLogonTimeout:
			text = "Server logon timeout reached";
			break;

		case exDiscReasonReplacedByOtherConnection:
			text = "The session was replaced";
			break;

		case exDiscReasonOutOfMemory:
			text = "The server is out of memory";
			break;

		case exDiscReasonServerDeniedConnection:
			text = "The server denied the connection";
			break;

		case exDiscReasonServerDeniedConnectionFips:
			text = "The server denied the connection for security reason";
			break;

		case exDiscReasonLicenseInternal:
			text = "Internal licensing error";
			break;

		case exDiscReasonLicenseNoLicenseServer:
			text = "No license server available";
			break;

		case exDiscReasonLicenseNoLicense:
			text = "No valid license available";
			break;

		case exDiscReasonLicenseErrClientMsg:
			text = "Invalid licensing message";
			break;

		case exDiscReasonLicenseHwidDoesntMatchLicense:
			text = "Hardware id doesn't match software license";
			break;

		case exDiscReasonLicenseErrClientLicense:
			text = "Client license error";
			break;

		case exDiscReasonLicenseCantFinishProtocol:
			text = "Network error during licensing protocol";
			break;

		case exDiscReasonLicenseClientEndedProtocol:
			text = "Licensing protocol was not completed";
			break;

		case exDiscReasonLicenseErrClientEncryption:
			text = "Incorrect client license enryption";
			break;

		case exDiscReasonLicenseCantUpgradeLicense:
			text = "Can't upgrade license";
			break;

		case exDiscReasonLicenseNoRemoteConnections:
			text = "The server is not licensed to accept remote connections";
			break;

		default:
			if ( ( reason > 0x1000 ) && ( reason < 0x7fff ) )
			{
				text = "Internal protocol error";
			}
			else
			{
				text = "Unknown reason";
			}
	}

	error ( "disconnect: %s.\n", text );
}

// --
