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

#include "bsp.hpp"
#include "core.hpp"
#include "local.hpp"
#include "vis.hpp"

#include <vector>

// PVS: subsector-to-subsector visibility table for GL_PVS (((N + 7) / 8) * N bytes, 1 = visible)

// GL subsector/seg extraction: 1-sided segs as block-lines, 2-sided segs and minisegs as vis-portals

static VisInput BuildPvsInput(const Level &level)
{
  VisInput input;
  input.surface_count = level.subsecs.size();
  input.options.layout = VisMatrixLayout::RowAlignedVisible;
  input.options.fast = config.fast;
  input.options.verbose = config.verbose;
  input.options.debug = HAS_BIT(config.debug, DEBUG_PVS);
  input.options.label = "PvsAnalysis";

  // [fuji] map each contiguous GL seg index to its owning subsector so partner segs resolve in O(1)
  size_t totalSegs = 0;
  for (const auto &sub : level.subsecs)
  {
    totalSegs += sub->seg_count;
  }

  std::vector<size_t> segToSubsec(totalSegs, NO_INDEX);
  for (const auto &sub : level.subsecs)
  {
    for (const Segment *seg = sub->seg_list; seg != nullptr; seg = seg->next)
    {
      if (seg->index < segToSubsec.size())
      {
        segToSubsec[seg->index] = sub->index;
      }
    }
  }

  for (const auto &sub : level.subsecs)
  {
    for (const Segment *seg = sub->seg_list; seg != nullptr; seg = seg->next)
    {
      if (!seg->start || !seg->end) continue;

      bool isSolid = false;
      if (seg->linedef != nullptr)
      {
        const Sector *sRight = seg->linedef->right ? seg->linedef->right->sector : nullptr;
        const Sector *sLeft = seg->linedef->left ? seg->linedef->left->sector : nullptr;
        isSolid = !sRight || !sLeft;
      }

      if (isSolid)
      {
        // [fuji] use split GL seg endpoints so split subsector corners match blocker endpoints
        input.block_lines.push_back(
            {.x1 = seg->start->x, .y1 = seg->start->y, .x2 = seg->end->x, .y2 = seg->end->y, .front = sub->index});
        continue;
      }

      size_t partnerSub = NO_INDEX;
      if (seg->partner != nullptr && seg->partner->index < segToSubsec.size())
      {
        partnerSub = segToSubsec[seg->partner->index];
      }

      // [fuji] emit each partnered portal once using the lower seg index
      if (seg->partner != nullptr && partnerSub != NO_INDEX)
      {
        if (seg->index >= seg->partner->index) continue;

        input.vis_portals.push_back({.x1 = seg->start->x,
                                     .y1 = seg->start->y,
                                     .x2 = seg->end->x,
                                     .y2 = seg->end->y,
                                     .front = sub->index,
                                     .back = partnerSub,
                                     .blocks_group = false});
      }
      else
      {
        input.vis_portals.push_back({.x1 = seg->start->x,
                                     .y1 = seg->start->y,
                                     .x2 = seg->end->x,
                                     .y2 = seg->end->y,
                                     .front = sub->index,
                                     .back = NO_INDEX,
                                     .blocks_group = false});
      }
    }
  }

  return input;
}

// GL_PVS builder entry point run before BSP normalization strips minisegs or rounds vertices

void GetPvs_GLBSP(const Level &level, ExtractedGlBspLumps &data)
{
  const auto mark = Benchmarker(__func__);
  data.pvs.clear();

  if (level.subsecs.empty())
  {
    return;
  }

  data.pvs = BuildVisibility(BuildPvsInput(level));

  if (config.verbose)
  {
    PrintLine(Log::NORMAL, "[{}] PVS size: {}", __func__, data.pvs.size());
  }
}

void PutPvs_GLBSP(WadIO &io, const ExtractedGlBspLumps &data)
{
  io.CreateEmptyLump(GL_PVS);

  if (!data.pvs.empty())
  {
    io.AddToLump(data.pvs.data(), data.pvs.size());
  }
}
