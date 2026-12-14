/*
 * xosera_v027.h - console on a Xosera video card with v0.27 gateware
 *
 * This file is distributed under the GPL, version 2 or at your
 * option any later version.  See doc/license.txt for details.
 */

#ifndef XOSERA_V027_H
#define XOSERA_V027_H

#if CONF_WITH_XOSERA_V027

extern BOOL has_xosera;                 /* card found: it's the console */
extern UWORD xosera_cols, xosera_rows;  /* text size, for 8x16 characters */

void detect_xosera(void);

#endif

#endif
