
/*
** Original rdesktop by Matthew Chapman and contributors.
** Amiga port by Martin Blom, Joerg Strohmayer, and contributors.
** Updated by Rene W. Olsen, 2026.
**
** SPDX-License-Identifier: GPL-3.0-or-later
*/

// --

#ifndef RDESKTOP_COUNTRY_CODES_H
#define RDESKTOP_COUNTRY_CODES_H

#include <exec/types.h>

struct ContryCodes
{
	CONST_STRPTR Country;
	CONST_STRPTR Alpha3;
	CONST_STRPTR DistinguishingSign;
	CONST_STRPTR Alpha2;
	CONST_STRPTR Extra;
	CONST_STRPTR Language;
	LONG		 WindowsLocaleCode;
	LONG		 WindowsCodePage;
};

extern struct ContryCodes amiga_country_codes[];

#endif /* RDESKTOP_COUNTRY_CODES_H */
