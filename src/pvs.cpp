//------------------------------------------------------------------------------
//
//  ELFBSP
//
//------------------------------------------------------------------------------
//
//  Copyright 2026 FellOffFuji
//  Copyright 2025-2026 Guilherme Miranda
//
//  This program is free software; you can redistribute it and/or
//  modify it under the terms of the GNU General Public License
//  as published by the Free Software Foundation; either version 2
//  of the License, or (at your option) any later version.
//
//  This program is distributed in the hope that it will be useful,
//  but WITHOUT ANY WARRANTY; without even the implied warranty of
//  MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
//  GNU General Public License for more details.
//
//------------------------------------------------------------------------------

// PVS: subsector-to-subsector visibility table for GL_PVS (((N + 7) / 8) * N bytes, 1 = visible)

// GL subsector/seg extraction: 1-sided segs as block-lines, 2-sided segs and minisegs as vis-portals

// GL_PVS builder entry point run before BSP normalization strips minisegs or rounds vertices
