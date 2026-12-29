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

#include "bsp.hpp"
#include "core.hpp"
#include "local.hpp"
#include "vis.hpp"

// REJECT: sector-to-sector visibility table ((N * N + 7) / 8 bytes, 1 = blind)

static VisInput BuildRejectInput(const Level &level)
{
  VisInput input;
  input.surface_count = level.sectors.size();
  input.options.layout = VisMatrixLayout::PackedBlind;
  input.options.fast = config.fast;
  input.options.verbose = config.verbose;
  input.options.debug = HAS_BIT(config.debug, DEBUG_REJECT);
  input.options.label = "RejectAnalysis";

  for (const auto &line : level.linedefs)
  {
    if (!line || !line->start || !line->end) continue;

    const Sector *sRight = line->right ? line->right->sector : nullptr;
    const Sector *sLeft = line->left ? line->left->sector : nullptr;
    const bool isSolid = !sRight || !sLeft;

    if (isSolid)
    {
      input.block_lines.push_back({.x1 = line->start->x,
                                   .y1 = line->start->y,
                                   .x2 = line->end->x,
                                   .y2 = line->end->y,
                                   .front = sRight ? sRight->index : NO_INDEX,
                                   .back = sLeft ? sLeft->index : NO_INDEX});
    }
    else
    {
      // [fuji] preserve sector and linedef reject-blocking flags during island grouping
      const bool blocksGroup = HAS_BIT(sRight->effects, FX_Sector_NoReject) || HAS_BIT(sLeft->effects, FX_Sector_NoReject)
                               || HAS_BIT(line->effects, FX_NoReject);
      input.vis_portals.push_back({.x1 = line->start->x,
                                   .y1 = line->start->y,
                                   .x2 = line->end->x,
                                   .y2 = line->end->y,
                                   .front = sRight->index,
                                   .back = sLeft->index,
                                   .blocks_group = blocksGroup});
    }
  }

  return input;
}

void PutReject(WadIO &io, Level &level)
{
  if (level.skip_rej)
  {
    io.CopyLump(level.lumps.reject);
    return;
  }

  const auto mark = Benchmarker(__func__);
  io.CreateEmptyLump("REJECT");

  if (level.sectors.empty())
  {
    return;
  }

  level.reject_matrix = BuildVisibility(BuildRejectInput(level));
  io.AddToLump(level.reject_matrix.data(), level.reject_matrix.size());

  if (config.verbose)
  {
    PrintLine(Log::NORMAL, "[{}] Reject size: {}", __func__, level.reject_matrix.size());
  }

  level.reject_matrix.clear();
}
