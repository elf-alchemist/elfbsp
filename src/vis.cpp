//------------------------------------------------------------------------------
//
//  ELFBSP
//
//------------------------------------------------------------------------------
//
//  Copyright 2026 FellOffFuji
//  Copyright 2026 Michael Brown
//  Copyright 2025-2026 Guilherme Miranda
//  Copyright 2000-2018 Andrew Apted, et al
//  Copyright 1994-1998 Colin Reed
//  Copyright 1997-1998 Lee Killough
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

// VIS: generic 2D pairwise visibility engine

// Geometry primitives, surface AABBs, and radially sorted endpoint/portal sample lists

// Uniform CSR blocker grid (128-unit cells, 1.0 padding) and per-thread ray scratch space

// 2D segment intersection, DDA grid traversal, recent-blocker ring cache, and shadow-box culling

// Connected-component island grouping and Tarjan block-cut tree for cut-point pruning

// Packed (view * N + target) and row-aligned (view * ((N + 7) / 8) + (target >> 3)) bit helpers, plus PVS inversion

// Visibility analysis stats (mean, median, mode, min, max)

// Main visibility builder coordinating islands, fast mode, threaded passes, and final layout
