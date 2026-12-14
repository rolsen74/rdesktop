
/*
** Original rdesktop by Matthew Chapman and contributors.
** Amiga port by Martin Blom, Joerg Strohmayer, and contributors.
** Updated by Rene W. Olsen, 2026.
**
** SPDX-License-Identifier: GPL-3.0-or-later
*/

// --

#ifndef RDESKTOP_AMIGA_CLIPBOARD_H
#define RDESKTOP_AMIGA_CLIPBOARD_H

#include <exec/ports.h>

int	 amiga_clip_init ( void );
int	 amiga_clip_shutdown ( void );
void amiga_clip_deinit ( void );
void amiga_clip_handle_signals ( void );

extern ULONG amiga_clip_signals;

#endif /* RDESKTOP_AMIGA_CLIPBOARD_H */
