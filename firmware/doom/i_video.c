/*  Doom Port on xMG21/Ikea Tradfri
 *  by Nicola Wrachien (next-hack in the comments)
 *
 *  This port is based on the excellent doomhack's GBA Doom Port.
 *  Several data structures and functions have been optimized to fit the
 *  96kB + 12kB memory of xMG21 devices. Z-Depth Light has been restored with almost
 *  no RAM consumption!
 *
 *  PrBoom: a Doom port merged with LxDoom and LSDLDoom
 *  based on BOOM, a modified and improved DOOM engine
 *  Copyright (C) 1999 by
 *  id Software, Chi Hoang, Lee Killough, Jim Flynn, Rand Phares, Ty Halderman
 *  Copyright (C) 1999-2000 by
 *  Jess Haas, Nicolas Kalkhof, Colin Phipps, Florian Schulze
 *  Copyright 2005, 2006 by
 *  Florian Schulze, Colin Phipps, Neil Stevens, Andrey Budko
 *  Copyright (C) 2021 Nicola Wrachien (next-hack in the comments)
 *  on xMG21/Ikea Tradfri port.
 *
 *  This program is free software; you can redistribute it and/or
 *  modify it under the terms of the GNU General Public License
 *  as published by the Free Software Foundation; either version 2
 *  of the License, or (at your option) any later version.
 *
 *  This program is distributed in the hope that it will be useful,
 *  but WITHOUT ANY WARRANTY; without even the implied warranty of
 *  MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
 *  GNU General Public License for more details.
 *
 *  You should have received a copy of the GNU General Public License
 *  along with this program; if not, write to the Free Software
 *  Foundation, Inc., 59 Temple Place - Suite 330, Boston, MA
 *  02111-1307, USA.
 *
 * DESCRIPTION:
 *  DOOM graphics stuff.
 *  next-hack: and also key handling, don't ask me why they were put in
 *  i_video.c. Key handling and graphics I/O modified according HW...
 *
 *-----------------------------------------------------------------------------
 */

#ifdef HAVE_CONFIG_H
#include "config.h"
#endif

#include "main.h"


#ifdef HAVE_UNISTD_H

#endif


#include "main.h"

#include "doomstat.h"
#include "doomdef.h"
#include "doomtype.h"
#include "v_video.h"
#include "r_draw.h"
#include "d_main.h"
#include "d_event.h"
#include "i_video.h"
#include "i_sound.h"
#include "z_zone.h"
#include "s_sound.h"
#include "sounds.h"
#include "w_wad.h"
#include "st_stuff.h"
#include "lprintf.h"
#include "doomdef.h"

#include "global_data.h"
#include "spi.h"
#include "display.h"
#include "em_cmu.h"

#define NO_PALETTE_CHANGE 255



#include "doom_api.h"
extern uint8_t *doom_view;
extern int doom_full;
extern short draw_starty, draw_stopy;
//
// I_StartTic
//

boolean I_StartDisplay(void)
{
    _g->screens[0].data = displayBuffer;
    // Same with base row offset.
    drawvars.byte_topleft = displayBuffer;
    return true;
}

/////////////////////////////////////////////////////////////////////////////

///////////////////////////////////////////////////////////
// Palette stuff.
//

static void I_UploadNewPalette(int pal)
{
    // We need the palette only when we are actually drawing.
    // but when we are drawing we do not need the openings data anymore.
    // so we reuse that zone as buffer (that zone is larger than 512 bytes).
    _g->current_palette = (unsigned short*) &openings[0];
    //
    if (_g->gamma)
    {
        for (int i = 0; i < 256; i++)
        {
            uint16_t r = gammatable[_g->gamma][p_wad_immutable_flash_data->palette_lump[pal * 256 * 3 + 3 * i]] >> 3;
            uint16_t g = gammatable[_g->gamma][p_wad_immutable_flash_data->palette_lump[pal * 256 * 3 + 3 * i + 1]] >> 2;
            uint16_t b = gammatable[_g->gamma][p_wad_immutable_flash_data->palette_lump[pal * 256 * 3 + 3 * i + 2]] >> 3;
            uint16_t rgb = (r << (6 + 5)) | (g << 5) | (b << (0));
            /* the pin swaps the bytes itself */
            _g->current_palette[i] = rgb;
        }
    }
    else
    {   // save some cycles for those playing with 0 gamma.
        for (int i = 0; i < 256; i++)
        {
            uint16_t r = p_wad_immutable_flash_data->palette_lump[pal * 256 * 3 + 3 * i] >> 3;
            uint16_t g = p_wad_immutable_flash_data->palette_lump[pal * 256 * 3 + 3 * i + 1] >> 2;
            uint16_t b = p_wad_immutable_flash_data->palette_lump[pal * 256 * 3 + 3 * i + 2] >> 3;
            uint16_t rgb = (r << (6 + 5)) | (g << 5) | (b << (0));
            /* the pin swaps the bytes itself */
            _g->current_palette[i] = rgb;
        }

    }

}

//////////////////////////////////////////////////////////////////////////////
// Graphics API
//

void I_FinishUpdateBlock(void)
{
    I_UploadNewPalette(_g->newpal);
    if (!doom_full) { doom_show(displayBuffer, _g->current_palette, draw_starty, draw_stopy, _g->gamestate == GS_LEVEL && !_g->menuactive); }
    else if (draw_starty) { doom_show_view(doom_view, displayBuffer, _g->current_palette); }

}

//
// I_SetPalette
//
void I_SetPalette(int pal)
{
    _g->newpal = pal;
}

