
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
  User interface services - Amiga
  Copyright (C) Martin Blom 2001-2005
  Copyright (C) Matthew Chapman 1999-2000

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

#define ETI_Iconify 1000

#include "rdesktop.h"

#undef BOOL

#include <sys/time.h>
#include <ctype.h>
#include <errno.h>
#include <stdlib.h>

#include <unistd.h>
#include <time.h>
#include <proto/bsdsocket.h>

#include <cybergraphx/cybergraphics.h>
#include <exec/execbase.h>
#include <exec/memory.h>

/* Legacy toolchains can supply these macros in CPPFLAGS. */
#ifdef __has_include
#if ! defined( HAVE_DEVICES_NEWMOUSE_H ) && __has_include( <devices/newmouse.h>)
#define HAVE_DEVICES_NEWMOUSE_H 1
#endif
#if ! defined( HAVE_DEVICES_RAWKEYCODES_H ) && __has_include( <devices/rawkeycodes.h>)
#define HAVE_DEVICES_RAWKEYCODES_H 1
#endif
#if ! defined( HAVE_NEWMOUSE_H ) && __has_include( <newmouse.h>)
#define HAVE_NEWMOUSE_H 1
#endif
#endif

#ifdef HAVE_DEVICES_NEWMOUSE_H
#include <devices/newmouse.h>
#endif
#ifdef HAVE_DEVICES_RAWKEYCODES_H
#include <devices/rawkeycodes.h>
#endif
#include <devices/timer.h>
#include <graphics/displayinfo.h>
#include <graphics/gfxbase.h>
#include <graphics/gfxmacros.h>
#include <graphics/modeid.h>
#include <graphics/rastport.h>
#include <graphics/rpattr.h>
#include <intuition/intuition.h>
#include <intuition/gadgetclass.h>
#include <intuition/imageclass.h>
#include <intuition/pointerclass.h>
#include <libraries/asl.h>
#ifdef HAVE_NEWMOUSE_H
#include <newmouse.h>
#endif
#include <workbench/workbench.h>
#include <proto/asl.h>
#include <proto/dos.h>
#include <proto/cybergraphics.h>
#include <proto/exec.h>
#undef GetOutlinePen // I get an annoying warning if this is defined
#include <proto/graphics.h>
#include <proto/intuition.h>
#include <proto/keymap.h>
#include <proto/layers.h>
#include <proto/wb.h>

#include "amiga_cbar.h"
#include "amiga_clipboard.h"
#include "amiga_support.h"

#define TRACEFUNC printf ( "%s()\n", __func__ );

extern int	   g_width;
extern int	   g_height;
extern RD_BOOL g_sendmotion;
extern RD_BOOL g_fullscreen;
extern char	   g_title[];
extern int	   g_server_depth;
extern RD_BOOL g_bitmap_cache_persist_enable;
extern int	   a_slowmouse;

#ifdef WITH_RDPSND
extern int amiga_audio_signal;
#endif

extern struct Window * amiga_window2;

int					amiga_left			 = 0;
int					amiga_top			 = 0;
STRPTR				amiga_pubscreen_name = NULL;
ULONG				amiga_screen_id		 = DEFAULT_MONITOR_ID;
struct DiskObject * amiga_icon			 = NULL;

struct MsgPort * amiga_wb_port	= NULL;
struct AppIcon * amiga_app_icon = NULL;

BOOL amiga_quit = FALSE;

UWORD amiga_last_qualifier = 0;
BOOL  amiga_numlock		   = TRUE;	// default state is on
BOOL  amiga_scrolllock	   = FALSE; // default state is off
BOOL  amiga_capslock	   = 0xbad; // -> sync on first key

RD_HCURSOR amiga_last_cursor = NULL;
RD_HCURSOR amiga_null_cursor = NULL;

BOOL amiga_broken_cursor  = FALSE;
BOOL amiga_broken_blitter = FALSE;

struct Screen * amiga_pubscreen = NULL;
ULONG			amiga_bpp		= 8;
struct Screen * amiga_screen	= NULL;
UBYTE *			amiga_backup	= NULL;
struct Window * amiga_window	= NULL;
ULONG			amiga_cursor_colors[3 * 3];
LONG			amiga_pens[256];
APTR			amiga_tmp_buffer		= NULL;
ULONG			amiga_tmp_buffer_length = 0;
struct BitMap * amiga_tmp_bitmap		= NULL;
BOOL			amiga_clipping			= FALSE;

struct DrawInfo * amiga_draw_info = NULL;

struct Image *	amiga_iconify_image	 = NULL;
struct Gadget * amiga_iconify_gadget = NULL;

struct Glyph
{
	int BytesPerRow;
	U8	Data[0];
};

struct Cursor
{
	U8 *		  Planes;
	struct BitMap BitMap;
	Object *	  Pointer;
};

// --

RD_BOOL
ui_init ( void )
{
	struct ScreenModeRequester * req;

	req = NULL;

	U8 null_pointer_mask[2] = { 0xff, 0xff };
	U8 null_pointer_data[16 * 1 * 3];

	bzero ( null_pointer_data, sizeof ( null_pointer_data ) );

	memset ( amiga_pens, -1, sizeof ( amiga_pens ) );

	amiga_pubscreen = LockPubScreen ( amiga_pubscreen_name );

	if ( ! amiga_pubscreen )
	{
		error ( "ui_init: Unable to lock public screen.\n" );

		return ( False );
	}

	if ( ( CyberGfxBase != NULL ) && ( GetCyberMapAttr ( amiga_pubscreen->RastPort.BitMap, CYBRMATTR_ISCYBERGFX ) ) )
	{
		amiga_bpp = GetCyberMapAttr ( amiga_pubscreen->RastPort.BitMap, CYBRMATTR_DEPTH );
	}
	else
	{
		amiga_bpp = amiga_pubscreen->RastPort.BitMap->Depth;
	}

	if ( g_server_depth != 0 )
	{
		amiga_bpp = g_server_depth;
	}

	if ( g_fullscreen )
	{
		if ( amiga_screen_id == DEFAULT_MONITOR_ID )
		{
			struct DimensionInfo di;

			int depth;
			int width;
			int height;

			depth  = amiga_bpp;
			width  = 640;
			height = 480;

			amiga_screen_id = GetVPModeID ( &amiga_pubscreen->ViewPort );

			if ( ( CyberGfxBase != NULL ) && ( IsCyberModeID ( amiga_screen_id ) ) )
			{
				depth = GetCyberIDAttr ( CYBRIDATTR_DEPTH, amiga_screen_id );

				width = GetCyberIDAttr ( CYBRIDATTR_WIDTH, amiga_screen_id );

				height = GetCyberIDAttr ( CYBRIDATTR_HEIGHT, amiga_screen_id );
			}

			req = AllocAslRequestTags ( ASL_ScreenModeRequest, ASLSM_TitleText, (ULONG)g_title, ASLSM_MinWidth, 640,
										ASLSM_MinHeight, 480, ASLSM_MaxDepth, 24, ASLSM_InitialDisplayID, amiga_screen_id,
										ASLSM_InitialDisplayWidth, width, ASLSM_InitialDisplayHeight, height,
										ASLSM_InitialDisplayDepth, depth, ASLSM_DoWidth, TRUE, ASLSM_DoHeight, TRUE,
										ASLSM_DoDepth, TRUE, TAG_DONE );

			if ( ! req )
			{
				error ( "ui_init: Unable to create screen mode requester.\n" );

				goto fail;
			}

			if ( ! AslRequestTags ( req, TAG_DONE ) )
			{
				goto fail;
			}

			if ( GetDisplayInfoData ( NULL, (APTR)&di, sizeof ( di ), DTAG_DIMS, req->sm_DisplayID ) == 0 )
			{
				error ( "ui_init: Unable to get dimensions of screen.\n" );

				goto fail;
			}

			amiga_screen_id = req->sm_DisplayID;
			g_width			= req->sm_DisplayWidth;
			g_height		= req->sm_DisplayHeight;
			amiga_bpp		= req->sm_DisplayDepth;

			FreeAslRequest ( req );

			req = NULL;
		}
		else
		{
			if ( ( CyberGfxBase != NULL ) && ( IsCyberModeID ( amiga_screen_id ) ) )
			{
				amiga_bpp = GetCyberIDAttr ( CYBRIDATTR_DEPTH, amiga_screen_id );

				if ( g_width <= 0 )
				{
					g_width = GetCyberIDAttr ( CYBRIDATTR_WIDTH, amiga_screen_id );
				}

				if ( g_height <= 0 )
				{
					g_height = GetCyberIDAttr ( CYBRIDATTR_HEIGHT, amiga_screen_id );
				}
			}
			else
			{
				if ( g_server_depth != 0 )
				{
					amiga_bpp = g_server_depth;
				}
				else
				{
					amiga_bpp = 8;
				}
			}
		}

		g_server_depth = 0;
	}

	if ( g_width == 0 )
	{
		// Default
		g_width = amiga_pubscreen->Width * 80 / 100;
	}
	else if ( g_width < 0 )
	{
		g_width = amiga_pubscreen->Width * ( -g_width ) / 100;
	}

	if ( g_height == 0 )
	{
		// Default
		g_height = amiga_pubscreen->Height * 80 / 100;
	}
	else if ( g_height < 0 )
	{
		g_height = amiga_pubscreen->Height * ( -g_height ) / 100;
	}

	if ( g_fullscreen )
	{
		// We don't need it anymore
		UnlockPubScreen ( NULL, amiga_pubscreen );

		amiga_pubscreen = NULL;
	}

	// The bpp stuff is a bit confusing, but here is a summary:
	//
	// * If a mode requester is used, amiga_bpp is set by that requester
	// * If a screen mode ID is specified, the depth is taken from the
	//   ID if it's a Cybergraphics id. Else, the depth is taken from
	//   the command line (default is 8 bpp but it may be less in the
	//   amiga version of rdesktop).
	// * If window mode, amiga_bpp is taken from the public screen.
	//
	// Now, set g_server_depth to something appropriate.

	switch ( amiga_bpp )
	{
		case 1:
		case 2:
		case 3:
		case 4:
		case 5:
		case 6:
		case 7:
		case 8:
			g_server_depth = 8;
			break;

		case 15:
			g_server_depth = 15;
			break;

		case 16:
			g_server_depth = 16;
			break;

		case 24:
		case 32:
			g_server_depth = 24;
			break;

		default:
			error ( "ui_init: Illegal screen depth.\n" );

			goto fail;
	}

	g_width = g_width & ~3;

	/* create invisible 1x1 cursor to be used as null cursor */
	amiga_null_cursor = ui_create_cursor ( 0, 0, 16, 1, null_pointer_mask, null_pointer_data );

	// Try to enable clipboard handling (just ignore failures)
	if ( amiga_clip_init () )
	{
		cliprdr_init ();
	}

	amiga_wb_port = AllocSysObjectTags ( ASOT_PORT, TAG_END );

	if ( ! amiga_wb_port )
	{
		error ( "ui_init: Unable to create AppIcon message port\n" );
	}

	// OK, we're game
	return ( True );

fail:
	if ( req != NULL )
	{
		FreeAslRequest ( req );
	}

	if ( amiga_pubscreen != NULL )
	{
		UnlockPubScreen ( NULL, amiga_pubscreen );

		amiga_pubscreen = NULL;
	}

	return ( False );
}

// --

void
ui_deinit ( void )
{
	struct Message * msg;

	amiga_clip_deinit ();

	if ( amiga_wb_port != NULL )
	{
		while ( ( msg = GetMsg ( amiga_wb_port ) ) != NULL )
		{
			ReplyMsg ( msg );
		}

		FreeSysObject ( ASOT_PORT, amiga_wb_port );

		amiga_wb_port = NULL;
	}

	if ( amiga_pubscreen != NULL )
	{
		UnlockPubScreen ( NULL, amiga_pubscreen );

		amiga_pubscreen = NULL;
	}

	ui_destroy_cursor ( amiga_null_cursor );

	amiga_null_cursor = 0;

	FreeVec ( amiga_tmp_buffer );
}

// --

RD_BOOL
ui_create_window ( void )
{
	ULONG common_window_tags[] = { WA_ReportMouse,
								   g_sendmotion ? TRUE : FALSE,
								   WA_Activate,
								   TRUE,
								   WA_RMBTrap,
								   TRUE,
								   WA_ScreenTitle,
								   (ULONG)g_title,
								   WA_WindowName,
								   (ULONG)g_title,
								   WA_IDCMP,
								   ( IDCMP_CLOSEWINDOW | IDCMP_GADGETUP | IDCMP_ACTIVEWINDOW | IDCMP_INACTIVEWINDOW
									 | IDCMP_NEWSIZE | IDCMP_SIZEVERIFY | IDCMP_RAWKEY | IDCMP_MOUSEBUTTONS | IDCMP_EXTENDEDMOUSE
									 | ( g_sendmotion ? IDCMP_MOUSEMOVE : ( a_slowmouse ? IDCMP_INTUITICKS : 0 ) ) ),
								   TAG_DONE };

	if ( g_fullscreen )
	{
		struct TagItem const screen_tags[] = {
			{ SA_Width, g_width },
			{ SA_Height, g_height },
			{ SA_Depth, amiga_bpp },
			{ SA_Title, (ULONG)g_title },
			{ SA_ShowTitle, FALSE },
			{ SA_Quiet, TRUE },
			{ SA_Type, CUSTOMSCREEN },
			{ SA_DisplayID, amiga_screen_id },
			{ SA_Interleaved, TRUE },
			{ SA_AutoScroll, TRUE },
			{ SA_MinimizeISG, TRUE },
			{ SA_SharePens, TRUE },
			{ SA_LikeWorkbench, amiga_bpp > 8 },
			{ SA_OffScreenDragging, amiga_bpp > 8 },
			{ TAG_DONE, 0 },
		};

		amiga_screen = OpenScreenTagList ( NULL, screen_tags );

		if ( ! amiga_screen )
		{
			error ( "ui_create_window: Unable to open screen.\n" );

			return ( False );
		}
		else
		{
			struct TagItem const window_tags[] = {
				{ WA_Left, 0 },
				{ WA_Top, 0 },
				{ WA_Width, amiga_screen->Width },
				{ WA_Height, amiga_screen->Height },
				{ WA_CustomScreen, (ULONG)amiga_screen },
				{ WA_Borderless, TRUE },
				{ WA_SmartRefresh, TRUE },
				{ WA_WindowName, (ULONG)g_title },
				{ WA_Backdrop, TRUE },
				{ TAG_MORE, (ULONG)common_window_tags },
			};

			amiga_window = OpenWindowTagList ( NULL, window_tags );

			if ( ! amiga_window )
			{
				error ( "ui_create_window: Unable to open window on screen.\n" );

				CloseScreen ( amiga_screen );

				amiga_screen = NULL;

				return ( False );
			}

			amiga_draw_info = GetScreenDrawInfo ( amiga_window->WScreen );
		}

		if ( ! amiga_cbar_open ( (struct TagItem const *)common_window_tags ) )
		{
			amiga_cbar_close ();
		}
	}
	else
	{
		struct IntuiText it = { 0, 0, 0, 0, 0, amiga_pubscreen->Font, g_title, NULL };

		// NOTE!! amiga_pubscreen is still valid!

		WORD zoom[] = { ~0, ~0, 0, amiga_pubscreen->WBorTop + amiga_pubscreen->Font->ta_YSize + 1 };

		zoom[2] = IntuiTextLength ( &it ) + 128;

		if ( zoom[2] > amiga_pubscreen->Width )
		{
			zoom[2] = amiga_pubscreen->Width;
		}

		amiga_window = OpenWindowTags ( NULL, WA_Title, (ULONG)g_title, WA_DragBar, TRUE, WA_DepthGadget, TRUE, WA_CloseGadget,
										TRUE, WA_Left, amiga_left, WA_Top, amiga_top, WA_InnerWidth, g_width, WA_InnerHeight,
										g_height, WA_AutoAdjust, FALSE, WA_PubScreen, (ULONG)amiga_pubscreen, WA_Zoom,
										(ULONG)zoom, WA_SmartRefresh, TRUE, TAG_MORE, (ULONG)common_window_tags );

		// We don't need it anymore
		UnlockPubScreen ( NULL, amiga_pubscreen );

		amiga_pubscreen = 0;

		if ( ! amiga_window )
		{
			error ( "ui_create_window: Unable to open window.\n" );

			return ( False );
		}

		amiga_draw_info = GetScreenDrawInfo ( amiga_window->WScreen );

		if ( ( amiga_draw_info ) && ( amiga_icon ) && ( amiga_wb_port ) )
		{
			U32 size;
			U32 height;

			size   = ( amiga_window->WScreen->Flags & SCREENHIRES ? SYSISIZE_MEDRES : SYSISIZE_LOWRES );
			height = amiga_window->WScreen->Font->ta_YSize + amiga_window->WScreen->WBorTop + 1;

			amiga_iconify_image
				= (struct Image *)NewObject ( NULL, "sysiclass", SYSIA_Size, size, SYSIA_DrawInfo, amiga_draw_info, SYSIA_Which,
											  ICONIFYIMAGE, IA_Height, height, TAG_DONE );
			if ( amiga_iconify_image )
			{
				amiga_iconify_gadget
					= (struct Gadget *)NewObject ( NULL, "buttongclass", GA_Image, amiga_iconify_image, GA_Titlebar, TRUE,
												   GA_RelRight, 0, GA_ID, ETI_Iconify, GA_RelVerify, TRUE, TAG_DONE );
			}

			if ( amiga_iconify_gadget )
			{
				AddGList ( amiga_window, amiga_iconify_gadget, 0, 1, NULL );

				RefreshGList ( amiga_iconify_gadget, amiga_window, NULL, 1 );
			}
		}
	}

	GetRGB32 ( amiga_window->WScreen->ViewPort.ColorMap, 16 + 1, 3, amiga_cursor_colors );

	return ( True );
}

// --

void
ui_destroy_window ()
{
	ui_reset_clip ();

	if ( amiga_app_icon != NULL )
	{
		RemoveAppIcon ( amiga_app_icon );

		amiga_app_icon = NULL;
	}

	amiga_cbar_close ();

	if ( amiga_backup != NULL )
	{
		WaitBlit ();

		xfree ( amiga_backup );

		amiga_backup = NULL;
	}

	if ( amiga_window != NULL )
	{
		unsigned int i;

		for ( i = 0; i < sizeof ( amiga_pens ) / sizeof ( amiga_pens[0] ); ++i )
		{
			if ( amiga_pens[i] != -1 )
			{
				ReleasePen ( amiga_window->WScreen->ViewPort.ColorMap, amiga_pens[i] );

				amiga_pens[i] = -1;
			}
		}

		// Restore cursor colors

		SetRGB32 ( &amiga_window->WScreen->ViewPort, 16 + 1, amiga_cursor_colors[0], amiga_cursor_colors[1],
				   amiga_cursor_colors[2] );

		SetRGB32 ( &amiga_window->WScreen->ViewPort, 16 + 3, amiga_cursor_colors[6], amiga_cursor_colors[7],
				   amiga_cursor_colors[8] );

		if ( amiga_iconify_gadget )
		{
			RemoveGadget ( amiga_window, amiga_iconify_gadget );

			DisposeObject ( (Object *)amiga_iconify_gadget );

			amiga_iconify_gadget = NULL;
		}

		if ( amiga_iconify_image )
		{
			DisposeObject ( (Object *)amiga_iconify_image );

			amiga_iconify_image = NULL;
		}

		if ( amiga_draw_info != NULL )
		{
			FreeScreenDrawInfo ( amiga_window->WScreen, amiga_draw_info );

			amiga_draw_info = NULL;
		}

		CloseWindow ( amiga_window );

		amiga_window = NULL;
	}

	if ( amiga_screen != NULL )
	{
		CloseScreen ( amiga_screen );

		amiga_screen = NULL;
	}

	if ( amiga_tmp_bitmap )
	{
		WaitBlit ();

		FreeBitMap ( amiga_tmp_bitmap );

		amiga_tmp_bitmap = NULL;
	}
}

// --

RD_BOOL
ui_select ( int rdp_socket )
{
	struct timeval tv;

	int		n;
	fd_set	rfds;
	fd_set	wfds;
	RD_BOOL s_timeout;

	n		  = rdp_socket;
	s_timeout = False;

	while ( TRUE )
	{
		int	  res;
		ULONG mask;

		if ( amiga_quit )
		{
			if ( amiga_clip_shutdown () )
			{
				rd_trace ( "Local session close requested." );

				break;
			}
		}

		FD_ZERO ( &rfds );

		FD_ZERO ( &wfds );

		FD_SET ( rdp_socket, &rfds );

		/* default timeout */
		tv.tv_sec  = 10;
		tv.tv_usec = 0;

		/* add redirection handles */
		rdpdr_add_fds ( &n, &rfds, &wfds, &tv, &s_timeout );

		mask = amiga_clip_signals;

		if ( amiga_wb_port != NULL )
		{
			mask |= 1UL << amiga_wb_port->mp_SigBit;
		}

		mask |= SIGBREAKF_CTRL_C;

		if ( amiga_window != NULL )
		{
			mask |= ( 1UL << amiga_window->UserPort->mp_SigBit );
		}

		mask |= amiga_cbar_get_signal_mask ();

#ifdef WITH_RDPSND
		if ( amiga_audio_signal != -1 )
		{
			mask |= ( 1UL << amiga_audio_signal );
		}
#endif

		res = WaitSelect ( n + 1, &rfds, &wfds, NULL, &tv, &mask );

		if ( ( res == -1 ) && ( mask == 0 ) )
		{
			error ( "select: %s\n", strerror ( errno ) );

			return ( False );
		}

		if ( mask & SIGBREAKF_CTRL_C )
		{
			SetSignal ( 0, SIGBREAKF_CTRL_C );

			amiga_quit = TRUE;
		}

		if ( mask & ( amiga_clip_signals ) )
		{
			amiga_clip_handle_signals ();
		}

		if ( ( amiga_wb_port != NULL ) && ( mask & ( 1UL << amiga_wb_port->mp_SigBit ) ) )
		{
			struct AppMessage * msg;

			while ( ( msg = (struct AppMessage *)GetMsg ( amiga_wb_port ) ) != NULL )
			{
				if ( msg->am_NumArgs == 0 )
				{
					if ( amiga_app_icon != NULL )
					{
						RemoveAppIcon ( amiga_app_icon );

						amiga_app_icon = NULL;

						ShowWindow ( amiga_window, WINDOW_FRONTMOST );

						if ( amiga_window2 )
						{
							ShowWindow ( amiga_window2, WINDOW_FRONTMOST );

							MoveScreen ( amiga_screen, 0, -amiga_screen->Height );
						}

						ActivateWindow ( amiga_window );

						if ( amiga_screen )
						{
							ScreenToFront ( amiga_screen );
						}
					}
				}

				ReplyMsg ( (struct Message *)msg );
			}
		}

#ifdef WITH_RDPSND
		if ( ( amiga_audio_signal != -1 ) && ( mask & ( 1UL << amiga_audio_signal ) ) )
		{
			rdpsnd_check_fds ( &rfds, &wfds );
		}
#endif

		if ( ( amiga_window != NULL ) && ( mask & ( 1UL << amiga_window->UserPort->mp_SigBit ) ) )
		{
			struct IntuiMessage * msg;
			struct InputEvent	  ie;
			char				  q_buffer[8];

			ie.ie_Class	   = IECLASS_RAWKEY;
			ie.ie_SubClass = 0;

			while ( ( msg = (struct IntuiMessage *)GetMsg ( amiga_window->UserPort ) ) != NULL )
			{
				U32 ev_time;

				ev_time = time ( NULL );

				amiga_last_qualifier = msg->Qualifier;

				switch ( msg->Class )
				{
					case IDCMP_CLOSEWINDOW:
						amiga_quit = TRUE;
						break;

					case IDCMP_ACTIVEWINDOW:
						if ( AWCODE_INTERIM == msg->Code )
						{
							break;
						}
						// Make sure the cursor colors are correct

						//              GetRGB32( amiga_window->WScreen->ViewPort.ColorMap,
						//                        16 + 1, 3, amiga_cursor_colors );

						SetRGB32 ( &amiga_window->WScreen->ViewPort, 16 + 1, 0x00000000, 0x00000000, 0x00000000 );

						SetRGB32 ( &amiga_window->WScreen->ViewPort, 16 + 3, 0xffffffff, 0xffffffff, 0xffffffff );

						if ( amiga_last_cursor != NULL )
						{
							ui_set_cursor ( amiga_last_cursor );
						}

						break;

					case IDCMP_INACTIVEWINDOW:
						if ( AWCODE_INTERIM == msg->Code )
						{
							break;
						}
						// Restore cursor colors

						SetRGB32 ( &amiga_window->WScreen->ViewPort, 16 + 1, amiga_cursor_colors[0], amiga_cursor_colors[1],
								   amiga_cursor_colors[2] );

						SetRGB32 ( &amiga_window->WScreen->ViewPort, 16 + 3, amiga_cursor_colors[6], amiga_cursor_colors[7],
								   amiga_cursor_colors[8] );

						ui_set_null_cursor ();

						break;

					case IDCMP_NEWSIZE:
						if ( ( amiga_window->Flags & WFLG_ZOOMED ) == 0 )
						{
							amiga_restore_window ();
						}

						break;

					case IDCMP_SIZEVERIFY:
						if ( ( amiga_window->Flags & WFLG_ZOOMED ) == 0 )
						{
							amiga_backup_window ();
						}

						break;

					case IDCMP_GADGETUP:
					{
						struct Gadget * g;

						g = (struct Gadget *)msg->IAddress;

						if ( ( g->GadgetID == ETI_Iconify ) && ( ! amiga_app_icon ) )
						{
							amiga_icon->do_Type = 0;

							amiga_app_icon = AddAppIconA ( 0, 0, g_title, amiga_wb_port, 0, amiga_icon, NULL );

							if ( amiga_app_icon != NULL )
							{
								HideWindow ( amiga_window );
							}
						}

						break;
					}

					case IDCMP_EXTENDEDMOUSE:
					{
						struct IntuiWheelData * wd;

						wd = (struct IntuiWheelData *)msg->IAddress;

						if ( ( wd ) && ( wd->WheelY ) )
						{
							rdp_send_input ( ev_time, RDP_INPUT_MOUSE,
											 wd->WheelY < 0 ? MOUSE_FLAG_BUTTON4 | MOUSE_FLAG_DOWN
															: MOUSE_FLAG_BUTTON5 | MOUSE_FLAG_DOWN,
											 msg->MouseX - amiga_window->BorderLeft, msg->MouseY - amiga_window->BorderTop );
						}

						break;
					}

					case IDCMP_RAWKEY:
					{
						int	 scancode;
						int	 flag;
						BOOL numlock;
						BOOL capslock;

						numlock = amiga_numlock;

#if defined( HAVE_NEWMOUSE_H ) || defined( HAVE_DEVICES_NEWMOUSE_H )
						int button;

						button = 0;

						switch ( msg->Code & ~0x80 )
						{
#if defined( HAVE_DEVICES_RAWKEYCODES_H )
							case RAWKEY_NM_WHEEL_UP:
#elif defined( HAVE_NEWMOUSE_H )
							case NM_WHEEL_UP:
#endif
								button = MOUSE_FLAG_BUTTON4 | MOUSE_FLAG_DOWN;
								break;

#if defined( HAVE_DEVICES_RAWKEYCODES_H )
							case RAWKEY_NM_WHEEL_DOWN:
#elif defined( HAVE_NEWMOUSE_H )
							case NM_WHEEL_DOWN:
#endif
								button = MOUSE_FLAG_BUTTON5 | MOUSE_FLAG_DOWN;
								break;
						}

						if ( button != 0 )
						{
							rdp_send_input ( ev_time, RDP_INPUT_MOUSE, button, msg->MouseX - amiga_window->BorderLeft,
											 msg->MouseY - amiga_window->BorderTop );
							break;
						}
#endif

						// RAmiga-Q quits.
						ie.ie_Code		= msg->Code;
						ie.ie_Qualifier = msg->Qualifier;
						/* recover dead key codes & qualifiers */
						ie.ie_EventAddress = (APTR *)*( (ULONG *)msg->IAddress );

						q_buffer[0] = 0;

						if ( ( MapRawKey ( &ie, q_buffer, sizeof ( q_buffer ), NULL ) == 1 )
							 && ( tolower ( q_buffer[0] ) == 'q' )
							 && ( ( msg->Qualifier
									& ( IEQUALIFIER_LSHIFT | IEQUALIFIER_RSHIFT | IEQUALIFIER_CAPSLOCK | IEQUALIFIER_CONTROL
										| IEQUALIFIER_LALT | IEQUALIFIER_RALT | IEQUALIFIER_LCOMMAND | IEQUALIFIER_RCOMMAND
										| IEQUALIFIER_NUMERICPAD ) )
								  == IEQUALIFIER_RCOMMAND ) )
						{
							amiga_quit = TRUE;
							break;
						}

						if ( msg->Code & 0x80 )
						{
							flag = KBD_FLAG_UP;
						}
						else
						{
							flag = KBD_FLAG_DOWN;
						}

						scancode = amiga_translate_key ( msg->Code & ~0x80, msg->Qualifier, &numlock );

						if ( scancode == 0 )
						{
							break;
						}

						// Handle NUM LOCK
						if ( scancode == 0x45 )
						{
							numlock = ( flag == KBD_FLAG_DOWN );
						}

						// Handle CAPS LOCK
						capslock = ( msg->Qualifier & IEQUALIFIER_CAPSLOCK ) != 0;

						// Handle SCROLL LOCK
						if ( ( scancode == 0x46 ) && ( flag & KBD_FLAG_UP ) )
						{
							amiga_scrolllock = ! amiga_scrolllock;
						}

						// Sync NumLock/CapsLock
						if ( ( numlock != amiga_numlock ) || ( capslock != amiga_capslock ) )
						{
							amiga_numlock  = numlock;
							amiga_capslock = capslock;

							rdp_send_input ( 0, RDP_INPUT_SYNCHRONIZE, 0, ui_get_numlock_state ( read_keyboard_state () ), 0 );
						}

						// These are syncronized; don't send codes
						if ( ( scancode == 0x3a ) || ( scancode == 0x45 ) )
						{
							break;
						}

						if ( scancode & 0x80 )
						{
							flag |= KBD_FLAG_EXT;
							scancode &= ~0x80;
						}

						rdp_send_input ( ev_time, RDP_INPUT_SCANCODE, flag, scancode, 0 );

						break;
					}

					case IDCMP_MOUSEBUTTONS:
					{
						int button;

						button = 0;

						switch ( msg->Code )
						{
							case SELECTDOWN:
								button = MOUSE_FLAG_BUTTON1 | MOUSE_FLAG_DOWN;
								break;

							case MENUDOWN:
								button = MOUSE_FLAG_BUTTON2 | MOUSE_FLAG_DOWN;
								break;

							case MIDDLEDOWN:
								button = MOUSE_FLAG_BUTTON3 | MOUSE_FLAG_DOWN;
								break;

							case SELECTUP:
								button = MOUSE_FLAG_BUTTON1;
								break;

							case MENUUP:
								button = MOUSE_FLAG_BUTTON2;
								break;

							case MIDDLEUP:
								button = MOUSE_FLAG_BUTTON3;
								break;

							default:
								error ( "ui_select: Unknown button code: %d\n", msg->Code );

								break;
						}

						if ( button != 0 )
						{
							rdp_send_input ( ev_time, RDP_INPUT_MOUSE, button, msg->MouseX - amiga_window->BorderLeft,
											 msg->MouseY - amiga_window->BorderTop );
						}

						break;
					}

					case IDCMP_MOUSEMOVE:
					{
						rdp_send_input ( ev_time, RDP_INPUT_MOUSE, MOUSE_FLAG_MOVE, msg->MouseX - amiga_window->BorderLeft,
										 msg->MouseY - amiga_window->BorderTop );
						amiga_cbar_set_mouse ( msg->MouseX, msg->MouseY );

						break;
					}

					case IDCMP_INTUITICKS:
					{
						static int ticks = 0;
						static int oldX	 = 10000000;
						static int oldY	 = 10000000;

						if ( ++ticks >= 10 )
						{
							ticks = 0;

							if ( ( oldX != msg->MouseX - amiga_window->BorderLeft )
								 || ( oldY != msg->MouseY - amiga_window->BorderTop ) )
							{
								oldX = msg->MouseX - amiga_window->BorderLeft;
								oldY = msg->MouseY - amiga_window->BorderTop;

								rdp_send_input ( ev_time, RDP_INPUT_MOUSE, MOUSE_FLAG_MOVE, oldX, oldY );
							}
						}

						amiga_cbar_set_mouse ( msg->MouseX, msg->MouseY );
					}

					break;

					default:
						error ( "Unexpected IDCMP: %d\n", (int)msg->Class );

						break;
				}

				ReplyMsg ( (struct Message *)msg );
			}
		}

		amiga_cbar_handle_events ( mask );

		if ( res == 0 )
		{
#ifdef WITH_RDPSND
			rdpsnd_check_fds ( &rfds, &wfds );
#endif

			/* Abort serial read calls */
			if ( s_timeout )
			{
				rdpdr_check_fds ( &rfds, &wfds, (RD_BOOL)True );
			}

			continue;
		}
		else if ( res > 0 )
		{
			rdpdr_check_fds ( &rfds, &wfds, (RD_BOOL)False );

			if ( FD_ISSET ( rdp_socket, &rfds ) )
			{
				return ( True );
			}
		}
	}

	return ( False );
}

// --

void
ui_move_pointer ( int x, int y )
{
	// TODO: Move pointer
}

// --

U32
read_keyboard_state ( void )
{
	return ( amiga_last_qualifier );
}

// --

U16
ui_get_numlock_state ( U32 amiga_qualifiers )
{
	U16 state;

	state = 0;

	if ( amiga_numlock )
	{
		state |= KBD_FLAG_NUMLOCK;
	}

	if ( amiga_qualifiers & IEQUALIFIER_CAPSLOCK )
	{
		state |= KBD_FLAG_CAPITAL;
	}

	if ( amiga_scrolllock )
	{
		state |= KBD_FLAG_SCROLL;
	}

	return ( state );
}

// --

RD_HBITMAP
ui_create_bitmap ( int width, int height, U8 * data )
{
	struct RastPort * rp;
	struct BitMap *	  bmp;

	rp = xmalloc ( sizeof ( *rp ) );

	if ( rp != NULL )
	{
		InitRastPort ( rp );

		bmp = AllocBitMap ( width, height, amiga_bpp, BMF_MINPLANES, amiga_window->RPort->BitMap );

		if ( bmp != NULL )
		{
			rp->BitMap = bmp;

			amiga_write_pixels ( rp, 0, 0, width, height, data, width );
		}
		else
		{
			xfree ( rp );

			rp = NULL;
		}
	}

	return ( (RD_HBITMAP)rp );
}

// --

void
ui_paint_bitmap ( int x, int y, int cx, int cy, int width, int height, U8 * data )
{
	x += amiga_window->BorderLeft;
	y += amiga_window->BorderTop;

	amiga_write_pixels ( amiga_window->RPort, x, y, cx, cy, data, width );
}

// --

void
ui_destroy_bitmap ( RD_HBITMAP bmp )
{
	struct RastPort * rp;

	rp = (struct RastPort *)bmp;

	if ( rp != NULL )
	{
		WaitBlit ();

		FreeBitMap ( rp->BitMap );

		xfree ( rp );
	}
}

// --

RD_HGLYPH
ui_create_glyph ( int width, int height, U8 * data )
{
	struct Glyph * glyph;

	int	 bytesperrow;
	int	 wordsperrow;
	int	 x;
	int	 y;
	U8 * p;

	bytesperrow = ( width + 7 ) / 8;
	wordsperrow = ( width + 15 ) / 16;

	glyph = (struct Glyph *)xmalloc ( sizeof ( struct Glyph ) + wordsperrow * 2 * height );

	glyph->BytesPerRow = wordsperrow * 2;

	p = glyph->Data;

	for ( y = 0; y < height; ++y )
	{
		for ( x = 0; x < bytesperrow; ++x )
		{
			*p = *data;
			++p;
			++data;
		}

		if ( bytesperrow & 1 )
		{
			*p = 0;
			++p;
		}
	}

	return ( (RD_HGLYPH)glyph );
}

// --

void
ui_destroy_glyph ( RD_HGLYPH glyph )
{
	WaitBlit ();

	xfree ( glyph );
}

// --

RD_HCURSOR
ui_create_cursor ( U32 x, U32 y, int width, int height, U8 * andmask, U8 * data )
{
	struct Cursor * c;

	size_t and_stride;
	size_t xor_stride;
	size_t plane_size;
	int	   pixel;
	int	   row;
	int	   wordsperrow;

	if ( ( width <= 0 ) || ( width > UINT16_MAX ) || ( height <= 0 ) || ( height > UINT16_MAX ) || ( ! andmask ) || ( ! data ) )
	{
		return ( NULL );
	}

	/* The wire masks have separate 16-bit-aligned, bottom-up rows. */
	wordsperrow = ( width + 15 ) / 16;
	and_stride	= wordsperrow * 2;
	xor_stride	= ( (size_t)width * 3 + 1 ) & ~(size_t)1;

	if ( (size_t)height > UINT16_MAX / xor_stride )
	{
		return ( NULL );
	}

	plane_size = and_stride * height;

	c = malloc ( sizeof ( *c ) );

	if ( ! c )
	{
		return ( NULL );
	}

	c->Planes = calloc ( 2, plane_size );

	if ( ! c->Planes )
	{
		free ( c );

		return ( NULL );
	}

	for ( row = 0; row < height; ++row )
	{
		size_t	   wire_row;
		const U8 * mask;
		const U8 * colour;
		U8 *	   p1;
		U8 *	   p2;

		wire_row = height - row - 1;
		mask	 = andmask + wire_row * and_stride;
		colour	 = data + wire_row * xor_stride;
		p1		 = c->Planes + row * and_stride;
		p2		 = p1 + plane_size;

		for ( pixel = 0; pixel < width; ++pixel )
		{
			int byte;
			U8	bit;

			byte = pixel / 8;
			bit	 = 0x80 >> ( pixel % 8 );

			if ( ! ( mask[byte] & bit ) )
			{
				p1[byte] |= bit;
			}

			if ( ( colour[0] >= 0x80 ) || ( colour[1] >= 0x80 ) || ( colour[2] >= 0x80 ) )
			{
				if ( p1[byte] & bit )
				{
					p2[byte] |= bit;
				}
				else
				{
					p1[byte] |= bit;
				}
			}

			colour += 3;
		}
	}

	InitBitMap ( &c->BitMap, 2, width, height );

	c->BitMap.Planes[0] = c->Planes;
	c->BitMap.Planes[1] = c->Planes + plane_size;

	c->Pointer = NewObject ( NULL, POINTERCLASS, POINTERA_BitMap, (ULONG)&c->BitMap, POINTERA_XOffset, -x, POINTERA_YOffset, -y,
							 POINTERA_WordWidth, wordsperrow, POINTERA_XResolution, POINTERXRESN_SCREENRES, POINTERA_YResolution,
							 POINTERYRESN_SCREENRESASPECT, TAG_DONE );

	if ( ! c->Pointer )
	{
		ui_destroy_cursor ( c );

		return ( NULL );
	}

	return ( (RD_HCURSOR)c );
}

// --

void
ui_set_cursor ( RD_HCURSOR cursor )
{
	struct Cursor * c;

	c = (struct Cursor *)cursor;

	if ( ( c != NULL ) && ( c->Pointer != NULL ) )
	{
		if ( ! amiga_broken_cursor )
		{
			SetWindowPointer ( amiga_window, WA_Pointer, (ULONG)c->Pointer, TAG_DONE );
		}

		amiga_last_cursor = cursor;
	}
}

// --

void
ui_destroy_cursor ( RD_HCURSOR cursor )
{
	struct Cursor * c;

	c = (struct Cursor *)cursor;

	if ( cursor == amiga_last_cursor )
	{
		amiga_last_cursor = NULL;
	}

	if ( c != NULL )
	{
		if ( c->Pointer != NULL )
		{
			DisposeObject ( c->Pointer );
		}

		WaitBlit ();

		xfree ( c->Planes );

		xfree ( c );
	}
}

// --

void
ui_set_null_cursor ( void )
{
	RD_HCURSOR tmp;

	tmp = amiga_last_cursor;

	ui_set_cursor ( amiga_null_cursor );

	amiga_last_cursor = tmp;
}

// --

RD_HCOLOURMAP
ui_create_colourmap ( COLOURMAP * colours )
{
	ULONG * map;

	/* Allocate space for WORD, WORD, ncolours RGB ULONG, ULONG */

	map = xmalloc ( 2 + 2 + colours->ncolours * 3 * 4 + 4 );

	if ( map != NULL )
	{
		int c;
		int i;

		i = 0;

		map[i] = ( colours->ncolours << 16 ) | 0;
		++i;

		for ( c = 0; c < colours->ncolours; ++c )
		{
			U8 r;
			U8 g;
			U8 b;

			r = colours->colours[c].red;
			g = colours->colours[c].green;
			b = colours->colours[c].blue;

			map[i] = (ULONG)r * 0x01010101UL;
			++i;
			map[i] = (ULONG)g * 0x01010101UL;
			++i;
			map[i] = (ULONG)b * 0x01010101UL;
			++i;
		}

		map[i] = 0;
	}

	return ( (RD_HCOLOURMAP)map );
}

// --

void
ui_destroy_colourmap ( RD_HCOLOURMAP map )
{
	xfree ( map );
}

// --

void
ui_set_colourmap ( RD_HCOLOURMAP map )
{
	ULONG * ptr;
	int		n;
	int		i;

	ptr = (ULONG *)map;
	n	= *ptr >> 16;

	UBYTE remap[256];

	++ptr;

	if ( n > 256 )
	{
		error ( "ui_set_colourmap: Unexpected size: %d\n", n );

		return;
	}

	for ( i = 0; i < 256; ++i )
	{
		remap[i] = i;
	}

	for ( i = 0; i < n; ++i )
	{
		if ( amiga_pens[i] != -1 )
		{
			ReleasePen ( amiga_window->WScreen->ViewPort.ColorMap, amiga_pens[i] );
		}
	}

	for ( i = 0; i < n; ++i )
	{
		int old_pen;

		old_pen = amiga_pens[i];

		amiga_pens[i] = ObtainBestPen ( amiga_window->WScreen->ViewPort.ColorMap, ptr[0], ptr[1], ptr[2], OBP_Precision,
										PRECISION_EXACT, TAG_DONE );

		if ( ( old_pen >= 0 ) && ( old_pen < 256 ) && ( amiga_pens[i] >= 0 ) && ( amiga_pens[i] < 256 ) )
		{
			remap[old_pen] = amiga_pens[i];
		}

		ptr += 3;
	}

	if ( ( ! CyberGfxBase ) || ( GetCyberMapAttr ( amiga_window->RPort->BitMap, CYBRMATTR_ISCYBERGFX ) == FALSE )
		 || ( GetCyberMapAttr ( amiga_window->RPort->BitMap, CYBRMATTR_PIXFMT ) == PIXFMT_LUT8 ) )
	{
		struct RastPort temprp;

		UBYTE * buffer;

		// Pen for LUT may have changed: Fix screen!

		/* ReadPixelLine8 and WritePixelLine8 require a 16-pixel aligned row. */
		buffer = amiga_get_tmp_buffer ( ( g_width + 15 ) & ~15 );

		if ( buffer != NULL )
		{
			InitRastPort ( &temprp );

			temprp.BitMap = AllocBitMap ( g_width, 1, amiga_bpp, BMF_MINPLANES, amiga_window->RPort->BitMap );

			if ( temprp.BitMap != NULL )
			{
				int x;
				int y;

				for ( y = amiga_window->BorderTop; y < g_height + amiga_window->BorderTop; ++y )
				{
					if ( ReadPixelLine8 ( amiga_window->RPort, amiga_window->BorderLeft, y, g_width, buffer, &temprp )
						 != g_width )
					{
						continue;
					}

					for ( x = 0; x < g_width; ++x )
					{
						buffer[x] = remap[buffer[x]];
					}

					WritePixelLine8 ( amiga_window->RPort, amiga_window->BorderLeft, y, g_width, buffer, &temprp );
				}

				WaitBlit ();

				FreeBitMap ( temprp.BitMap );
			}
		}
	}
}

// --

void
ui_set_clip ( int x, int y, int cx, int cy )
{
	struct Region * r;

	x += amiga_window->BorderLeft;
	y += amiga_window->BorderTop;

	r = NewRegion ();

	if ( r != NULL )
	{
		struct Rectangle rect;

		rect.MinX = x;
		rect.MaxX = x + cx - 1;
		rect.MinY = y;
		rect.MaxY = y + cy - 1;

		OrRectRegion ( r, &rect );

		r = InstallClipRegion ( amiga_window->WLayer, r );

		if ( r != NULL )
		{
			DisposeRegion ( r );
		}
	}

	amiga_clipping = TRUE;
}

// --

void
ui_reset_clip ()
{
	struct Region * r;

	r = InstallClipRegion ( amiga_window->WLayer, NULL );

	if ( r != NULL )
	{
		DisposeRegion ( r );
	}

	amiga_clipping = FALSE;
}

// --

void
ui_bell ()
{
	DisplayBeep ( amiga_window->WScreen );
}

// --

void
ui_destblt ( U8				opcode,
			 /* dest */ int x, int y, int cx, int cy )
{
	x += amiga_window->BorderLeft;
	y += amiga_window->BorderTop;

	amiga_blt_rastport ( amiga_window->RPort, x, y, amiga_window->RPort, x, y, cx, cy, opcode << 4 );
}

static U8 hatch_patterns[] = {
#if 0
	0x00, 0x00, 0x00, 0xff, 0x00, 0x00, 0x00, 0x00,	/* 0 - bsHorizontal */
	0x08, 0x08, 0x08, 0x08, 0x08, 0x08, 0x08, 0x08,	/* 1 - bsVertical */
	0x80, 0x40, 0x20, 0x10, 0x08, 0x04, 0x02, 0x01,	/* 2 - bsFDiagonal */
	0x01, 0x02, 0x04, 0x08, 0x10, 0x20, 0x40, 0x80,	/* 3 - bsBDiagonal */
	0x08, 0x08, 0x08, 0xff, 0x08, 0x08, 0x08, 0x08,	/* 4 - bsCross */
	0x81, 0x42, 0x24, 0x18, 0x18, 0x24, 0x42, 0x81	/* 5 - bsDiagCross */
#else
	0xff, 0xff, 0xff, 0x00, 0xff, 0xff, 0xff, 0xff, /* 0 - bsHorizontal */
	0xf7, 0xf7, 0xf7, 0xf7, 0xf7, 0xf7, 0xf7, 0xf7, /* 1 - bsVertical */
	0x7f, 0xbf, 0xdf, 0xef, 0xf7, 0xfb, 0xfd, 0xfe, /* 2 - bsFDiagonal */
	0xfe, 0xfd, 0xfb, 0xf7, 0xef, 0xdf, 0xbf, 0x7f, /* 3 - bsBDiagonal */
	0xf7, 0xf7, 0xf7, 0x00, 0xf7, 0xf7, 0xf7, 0xf7, /* 4 - bsCross */
	0x7e, 0xbd, 0xdb, 0xe7, 0xe7, 0xdb, 0xbd, 0x7e, /* 5 - bsDiagCross */
#endif
};

// --

void
ui_patblt ( U8			   opcode,
			/* dest */ int x, int y, int cx, int cy,
			/* brush */ BRUSH * brush, int bgcolour, int fgcolour )
{
	U8 * pattern;

	pattern = brush->pattern;

	// TODO: This function is totally fucked up and shout be rewritten

	x += amiga_window->BorderLeft;
	y += amiga_window->BorderTop;

	switch ( brush->style )
	{
		case 0:												/* Solid */
			amiga_blt_rastport ( amiga_window->RPort, x, y, // Not really used
								 amiga_window->RPort, x, y, cx, cy, ( opcode ^ 3 ) << 4 /* B is always 1 */ );
			break;

		case 2: /* Hatch */
			pattern = hatch_patterns + brush->pattern[0] * 8;
			/* fall through */
		case 3: /* Pattern */
		{
			struct RastPort rp;

			InitRastPort ( &rp );

			rp.BitMap = amiga_get_tmp_bitmap ( cx, cy );

			if ( rp.BitMap != NULL )
			{
				int	 h;
				int	 v;
				LONG bgpen;
				LONG fgpen;

				bgpen = amiga_obtain_pen ( bgcolour );

				fgpen = amiga_obtain_pen ( fgcolour );

				for ( v = 0; v < cy; ++v )
				{
					UBYTE mask;

					mask = pattern[( v + brush->yorigin ) & 7];

					for ( h = 0; h < cx; ++h )
					{
						if ( ( mask & ( 1 << ( ( h + brush->xorigin ) & 7 ) ) ) == 0 )
						{
							amiga_set_abpen_drmd ( &rp, fgpen, 0, JAM1 );
						}
						else
						{
							amiga_set_abpen_drmd ( &rp, bgpen, 0, JAM1 );
						}

						WritePixel ( &rp, h, v );
					}
				}

				amiga_release_pen ( bgpen );

				amiga_release_pen ( fgpen );

				WorkingBltBitMapRastPort ( rp.BitMap, 0, 0, amiga_window->RPort, x, y, cx, cy, opcode << 4 );
			}

			break;
		}

		default:
			unimpl ( "brush %d\n", brush->style );
	}
}

// --

void
ui_screenblt ( U8			  opcode,
			   /* dest */ int x, int y, int cx, int cy,
			   /* src */ int srcx, int srcy )
{
	srcx += amiga_window->BorderLeft;
	srcy += amiga_window->BorderTop;

	x += amiga_window->BorderLeft;
	y += amiga_window->BorderTop;

	amiga_blt_rastport ( amiga_window->RPort, srcx, srcy, amiga_window->RPort, x, y, cx, cy, opcode << 4 );
}

// --

void
ui_memblt ( U8			   opcode,
			/* dest */ int x, int y, int cx, int cy,
			/* src */ RD_HBITMAP src, int srcx, int srcy )
{
	x += amiga_window->BorderLeft;
	y += amiga_window->BorderTop;

	amiga_blt_rastport ( (struct RastPort *)src, srcx, srcy, amiga_window->RPort, x, y, cx, cy, opcode << 4 );
}

// --

void
ui_triblt ( U8			   opcode,
			/* dest */ int x, int y, int cx, int cy,
			/* src */ RD_HBITMAP src, int srcx, int srcy,
			/* brush */ BRUSH * brush, int bgcolour, int fgcolour )
{
	/* This is potentially difficult to do in general. Until someone
	 comes up with a more efficient way of doing it I am using cases. */

	switch ( opcode )
	{
		case 0x69: /* PDSxxn */
			ui_memblt ( ROP2_XOR, x, y, cx, cy, src, srcx, srcy );

			ui_patblt ( ROP2_NXOR, x, y, cx, cy, brush, bgcolour, fgcolour );

			break;

		case 0xb8: /* PSDPxax */
			ui_patblt ( ROP2_XOR, x, y, cx, cy, brush, bgcolour, fgcolour );

			ui_memblt ( ROP2_AND, x, y, cx, cy, src, srcx, srcy );

			ui_patblt ( ROP2_XOR, x, y, cx, cy, brush, bgcolour, fgcolour );

			break;

		case 0xc0: /* PSa */
			ui_memblt ( ROP2_COPY, x, y, cx, cy, src, srcx, srcy );

			ui_patblt ( ROP2_AND, x, y, cx, cy, brush, bgcolour, fgcolour );

			break;

		default:
			unimpl ( "triblt 0x%x\n", opcode );

			ui_memblt ( ROP2_COPY, x, y, cx, cy, src, srcx, srcy );
	}
}

// --

void
ui_line ( U8			 opcode,
		  /* dest */ int startx, int starty, int endx, int endy,
		  /* pen */ PEN * pen )
{
	LONG amiga_pen;

	amiga_pen = amiga_obtain_pen ( pen->colour );

	startx += amiga_window->BorderLeft;
	starty += amiga_window->BorderTop;

	endx += amiga_window->BorderLeft;
	endy += amiga_window->BorderTop;

	// TODO: Use opcode, style and width

	amiga_set_abpen_drmd ( amiga_window->RPort, amiga_pen, 0, JAM1 );

	Move ( amiga_window->RPort, startx, starty );

	Draw ( amiga_window->RPort, endx, endy );

	amiga_release_pen ( amiga_pen );
}

// --

void
ui_rect ( /* dest */ int x, int y, int cx, int cy,
		  /* brush */ int colour )
{
	LONG pen;

	pen = amiga_obtain_pen ( colour );

	x += amiga_window->BorderLeft;
	y += amiga_window->BorderTop;

	amiga_set_abpen_drmd ( amiga_window->RPort, pen, 0, JAM1 );

	RectFill ( amiga_window->RPort, x, y, x + cx - 1, y + cy - 1 );

	amiga_release_pen ( pen );
}

// --

void
ui_draw_glyph ( int			   mixmode,
				/* dest */ int x, int y, int cx, int cy,
				/* src */ RD_HGLYPH glyph, int srcx, int srcy, int bgcolour, int fgcolour )
{
	struct Glyph * g;

	LONG bgpen;
	LONG fgpen;

	g = (struct Glyph *)glyph;

	bgpen = amiga_obtain_pen ( bgcolour );

	fgpen = amiga_obtain_pen ( fgcolour );

	amiga_set_abpen_drmd ( amiga_window->RPort, fgpen, bgpen, mixmode == MIX_TRANSPARENT ? JAM1 : JAM2 );
	BltTemplate ( g->Data + g->BytesPerRow * srcy, srcx, g->BytesPerRow, amiga_window->RPort, x, y, cx, cy );

	amiga_release_pen ( bgpen );

	amiga_release_pen ( fgpen );
}

#define DO_GLYPH( ttext, idx, tlength )                                                                                         \
	{                                                                                                                           \
		glyph = cache_get_font ( font, ttext[idx] );                                                                            \
		if ( ! ( flags & TEXT2_IMPLICIT_X ) )                                                                                   \
		{                                                                                                                       \
			if ( idx + 1 >= tlength )                                                                                           \
				return;                                                                                                         \
			xyoffset = ttext[++idx];                                                                                            \
			if ( ( xyoffset & 0x80 ) )                                                                                          \
			{                                                                                                                   \
				if ( idx + 2 >= tlength )                                                                                       \
					return;                                                                                                     \
				if ( flags & TEXT2_VERTICAL )                                                                                   \
					y += ttext[idx + 1] | ( ttext[idx + 2] << 8 );                                                              \
				else                                                                                                            \
					x += ttext[idx + 1] | ( ttext[idx + 2] << 8 );                                                              \
				idx += 2;                                                                                                       \
			}                                                                                                                   \
			else                                                                                                                \
			{                                                                                                                   \
				if ( flags & TEXT2_VERTICAL )                                                                                   \
					y += xyoffset;                                                                                              \
				else                                                                                                            \
					x += xyoffset;                                                                                              \
			}                                                                                                                   \
		}                                                                                                                       \
		if ( glyph != NULL )                                                                                                    \
		{                                                                                                                       \
			ui_draw_glyph ( mixmode, x + (short)glyph->offset, y + (short)glyph->baseline, glyph->width, glyph->height,         \
							glyph->pixmap, 0, 0, bgcolour, fgcolour );                                                          \
			if ( flags & TEXT2_IMPLICIT_X )                                                                                     \
				x += glyph->width;                                                                                              \
		}                                                                                                                       \
	}

// --

void
ui_draw_text ( U8 font, U8 flags, U8 opcode, int mixmode, int x, int y, int clipx, int clipy, int clipcx, int clipcy, int boxx,
			   int boxy, int boxcx, int boxcy, BRUSH * brush, int bgcolour, int fgcolour, U8 * text, U8 length )
{
	FONTGLYPH * glyph;
	int			i;
	int			j;
	int			xyoffset;
	DATABLOB *	entry;
	LONG		bgpen;

	bgpen = 0;

	bgpen = amiga_obtain_pen ( bgcolour );

	x += amiga_window->BorderLeft;
	y += amiga_window->BorderTop;

	/* Sometimes, the boxcx value is something really large, like
	 32691. This makes XCopyArea fail with Xvnc. The code below
	 is a quick fix. */
	if ( boxx + boxcx > g_width )
	{
		boxcx = g_width - boxx;
	}

	boxx += amiga_window->BorderLeft;
	boxy += amiga_window->BorderTop;

	clipx += amiga_window->BorderLeft;
	clipy += amiga_window->BorderTop;

	amiga_set_abpen_drmd ( amiga_window->RPort, bgpen, 0, JAM1 );

	if ( boxcx > 1 )
	{
		RectFill ( amiga_window->RPort, boxx, boxy, boxx + boxcx - 1, boxy + boxcy - 1 );
	}
	else if ( mixmode == MIX_OPAQUE )
	{
		RectFill ( amiga_window->RPort, clipx, clipy, clipx + clipcx - 1, clipy + clipcy - 1 );
	}

	amiga_release_pen ( bgpen );

	/* Paint text, character by character */
	for ( i = 0; i < length; )
	{
		switch ( text[i] )
		{
			case 0xff:
				if ( ( i + 2 >= length ) || ( text[i + 2] == 0 ) || ( text[i + 2] > i ) )
				{
					return;
				}

				cache_put_text ( text[i + 1], text, text[i + 2] );
				/* this will move pointer from start to first character after FF command */
				length -= i + 3;
				text = &( text[i + 3] );
				i	 = 0;
				break;

			case 0xfe:
				if ( i + 1 >= length )
				{
					return;
				}

				entry = cache_get_text ( text[i + 1] );

				if ( ( entry != NULL ) && ( entry->data != NULL ) && ( entry->size > 0 ) )
				{
					if ( ( entry->size > 1 ) && ( ( (U8 *)entry->data )[1] == 0 ) && ( ! ( flags & TEXT2_IMPLICIT_X ) )
						 && ( i + 2 < length ) )
					{
						if ( flags & TEXT2_VERTICAL )
						{
							y += text[i + 2];
						}
						else
						{
							x += text[i + 2];
						}
					}

					for ( j = 0; j < entry->size; j++ )
					{
						DO_GLYPH ( ( (U8 *)( entry->data ) ), j, entry->size );
					}
				}

				if ( i + 2 < length )
				{
					i += 3;
				}
				else
				{
					i += 2;
				}

				length -= i;
				/* this will move pointer from start to first character after FE command */
				text = &( text[i] );
				i	 = 0;
				break;

			default:
				DO_GLYPH ( text, i, length );

				i++;
				break;
		}
	}
}

// --

void
ui_desktop_save ( U32 offset, int x, int y, int cx, int cy )
{
	UBYTE * buffer;
	int		bytesperpixel;
	int		bytesperrow;

	buffer		  = NULL;
	bytesperpixel = 1;
	bytesperrow	  = 0;

	x += amiga_window->BorderLeft;
	y += amiga_window->BorderTop;

	if ( ( CyberGfxBase != NULL ) && ( GetCyberMapAttr ( amiga_window->RPort->BitMap, CYBRMATTR_ISCYBERGFX ) )
		 && ( GetCyberMapAttr ( amiga_window->RPort->BitMap, CYBRMATTR_PIXFMT ) != PIXFMT_LUT8 ) )
	{
		bytesperpixel = 4;
	}

	bytesperrow = ( ( cx + 15 ) & ~15 ) * bytesperpixel;

	buffer = amiga_get_tmp_buffer ( bytesperrow * cy );

	if ( buffer != NULL )
	{
		amiga_read_video_memory ( buffer, bytesperrow, x, y, cx, cy, bytesperpixel != 1 );

		offset *= bytesperpixel;

		cache_put_desktop ( offset, cx, cy, bytesperrow, bytesperpixel, buffer );
	}
}

// --

void
ui_desktop_restore ( U32 offset, int x, int y, int cx, int cy )
{
	UBYTE * buffer;
	int		bytesperpixel;

	bytesperpixel = 1;

	x += amiga_window->BorderLeft;
	y += amiga_window->BorderTop;

	if ( ( CyberGfxBase != NULL ) && ( GetCyberMapAttr ( amiga_window->RPort->BitMap, CYBRMATTR_ISCYBERGFX ) )
		 && ( GetCyberMapAttr ( amiga_window->RPort->BitMap, CYBRMATTR_PIXFMT ) != PIXFMT_LUT8 ) )
	{
		bytesperpixel = 4;
	}

	offset *= bytesperpixel;

	buffer = cache_get_desktop ( offset, cx, cy, bytesperpixel );

	if ( buffer != NULL )
	{
		amiga_write_video_memory ( buffer, cx * bytesperpixel, x, y, cx, cy, bytesperpixel != 1 );
	}
}

// --

void
ui_resize_window ( void )
{
}

// --

void
ui_begin_update ( void )
{
}

// --

void
ui_end_update ( void )
{
}

// --

void
ui_polygon ( U8 opcode, U8 fillmode, RD_POINT * point, int npoints, BRUSH * brush, int bgcolour, int fgcolour )
{
}

// --

void
ui_polyline ( U8 opcode, RD_POINT * points, int npoints, PEN * pen )
{
}

// --

void
ui_ellipse ( U8 opcode, U8 fillmode, int x, int y, int cx, int cy, BRUSH * brush, int bgcolour, int fgcolour )
{
}

#include <fcntl.h>
#include <sys/stat.h> // get S_IRWXU etc

#ifndef DeleteFile
#define DeleteFile( name ) Delete ( name )
#endif

// --

/* Create the bitmap cache directory */
RD_BOOL
rd_pstcache_mkdir ( void )
{
	if ( ( mkdir ( "PROGDIR:cache", S_IRWXU ) == -1 ) && ( errno != EEXIST ) )
	{
		rd_perror ( "PROGDIR:cache" );

		return ( False );
	}

	return ( True );
}

#define MAX_CELL_SIZE 0x1000 /* pixels */
extern int g_pstcache_Bpp;

// --

/* open a file in the .rdesktop directory */
int
rd_open_file ( char * filename )
{
	if ( ! strncmp ( filename, "cache/", 6 ) )
	{
		char fn[256];
		BPTR fd;

		sprintf ( fn, "PROGDIR:%s", filename );

		fd = Open ( fn, MODE_OLDFILE );

		if ( ! fd )
		{
			fd = Open ( fn, MODE_NEWFILE );

			if ( fd )
			{
				int	   idx;
				void * tmp;

				tmp = calloc ( 1, g_pstcache_Bpp * MAX_CELL_SIZE + sizeof ( CELLHEADER ) );

				if ( ! tmp )
				{
					Close ( fd );

					DeleteFile ( fn );

					rd_perror ( fn );

					return ( -1 );
				}

				for ( idx = 0; idx < BMPCACHE2_NUM_PSTCELLS; idx++ )
				{
					int len;

					len = Write ( fd, tmp, g_pstcache_Bpp * MAX_CELL_SIZE + sizeof ( CELLHEADER ) );

					if ( len != (int)( g_pstcache_Bpp * MAX_CELL_SIZE + sizeof ( CELLHEADER ) ) )
					{
						free ( tmp );

						Close ( fd );

						DeleteFile ( fn );

						return ( -1 );
					}
				}

				free ( tmp );

				if ( ! ChangeFilePosition ( fd, 0, OFFSET_BEGINNING ) )
				{
					Close ( fd );

					DeleteFile ( fn );

					rd_perror ( fn );

					return ( -1 );
				}
			}
		}

		if ( fd == 0 )
		{
			rd_perror ( fn );

			return ( -1 );
		}

		return ( fd );
	}
	else
	{
		char * home;
		char   fn[256];
		int	   fd;

		home = "ENVARC:";

		sprintf ( fn, "%sRDesktop/%s", home, filename );

		fd = open ( fn, O_RDWR | O_CREAT, S_IRUSR | S_IWUSR );

		if ( fd == -1 )
		{
			rd_perror ( fn );
		}

		return ( fd );
	}
}

// --

/* close file */
void
rd_close_file ( int fd )
{
	if ( fd > 0x400 )
	{
		Close ( fd );
	}
	else
	{
		close ( fd );
	}
}

// --

/* read from file*/
int
rd_read_file ( int fd, void * ptr, int len )
{
	if ( fd > 0x400 )
	{
		return ( Read ( fd, ptr, len ) );
	}
	else
	{
		return ( read ( fd, ptr, len ) );
	}
}

// --

/* write to file */
int
rd_write_file ( int fd, void * ptr, int len )
{
	if ( fd > 0x400 )
	{
		return ( Write ( fd, ptr, len ) );
	}
	else
	{
		return ( write ( fd, ptr, len ) );
	}
}

// --

/* Move the file pointer. */
int
rd_lseek_file ( int fd, int offset )
{
	if ( fd > 0x400 )
	{
		S64 previous;

		/* Preserve Seek's old-position return value for Amiga file handles. */
		previous = GetFilePosition ( fd );

		if ( ( previous < 0 ) || ( previous > INT_MAX ) || ( ! ChangeFilePosition ( fd, offset, OFFSET_BEGINNING ) ) )
		{
			return ( -1 );
		}

		return ( (int)previous );
	}
	else
	{
		return ( lseek ( fd, offset, SEEK_SET ) );
	}
}

// --

/* do a write lock on a file */
RD_BOOL
rd_lock_file ( int fd, int start, int len )
{
	if ( fd > 0x400 )
	{
		int success;

		success = ChangeMode ( CHANGE_FH, fd, EXCLUSIVE_LOCK );

		if ( 0 == success )
		{
			return ( False );
		}

		return ( True );
	}
	else
	{
		return ( False );
	}
}

// --
