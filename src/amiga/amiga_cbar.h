
/*
** Original rdesktop by Matthew Chapman and contributors.
** Amiga port by Martin Blom, Joerg Strohmayer, and contributors.
** Updated by Rene W. Olsen, 2026.
**
** SPDX-License-Identifier: GPL-3.0-or-later
*/

// --

#ifndef RDESKTOP_AMIGA_CBAR_H
#define RDESKTOP_AMIGA_CBAR_H

#include <utility/tagitem.h>

ULONG amiga_cbar_get_signal_mask ( void );
BOOL  amiga_cbar_open ( struct TagItem const * common_window_tags );
void  amiga_cbar_close ( void );
void  amiga_cbar_hide ( void );
void  amiga_cbar_set_mouse ( int x, int y );
void  amiga_cbar_handle_events ( ULONG mask );

#endif /* RDESKTOP_AMIGA_CBAR_H */
