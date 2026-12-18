//------------------------------------------------------------------------------
//
//  ELFBSP
//
//------------------------------------------------------------------------------
//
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

#include <algorithm>
#include <cassert>
#include <cstdint>
#include <string_view>
#include <vector>

#include "zlib-ng.h"

// Upper-most bit is used for distinguishing sub-sectors, i.e tree leaves
constexpr uint16_t NF_SUBSECTOR_VANILLA = BIT(15);
constexpr uint32_t NF_SUBSECTOR = BIT(31);

//
// Utility
//

void SortSegs(Level &level)
{
  // sort segs into ascending index
  const auto PredicateCompare_SegmentIndex = [](const auto &Segment1, const auto &Segment2) -> auto
  { return Segment1->index < Segment2->index; };

  std::ranges::sort(level.segs, PredicateCompare_SegmentIndex);

  // remove unwanted segs
  while (!level.segs.empty() && level.segs.back()->index == SEG_IS_GARBAGE)
  {
    level.segs.pop_back();
  }
}

static inline int16_t VanillaSegDist(const Segment &seg)
{
  const double lx = seg.side ? seg.linedef->end->x : seg.linedef->start->x;
  const double ly = seg.side ? seg.linedef->end->y : seg.linedef->start->y;

  // use the "true" starting coord (as stored in the wad)
  const double sx = round(seg.start->x);
  const double sy = round(seg.start->y);

  return FloatToShort(floor(hypot(sx - lx, sy - ly) + 0.5));
}

static inline short_angle_t VanillaSegAngle(const Segment &seg)
{
  // compute the "true" delta
  const double dx = round(seg.end->x) - round(seg.start->x);
  const double dy = round(seg.end->y) - round(seg.start->y);

  short_angle_t result = 0;

  switch (seg.linedef->angle)
  {
  case FX_RotateRelativeDegrees:
    result = ComputeAngle_BAM(dx, dy);
    result += DegreesToShortBAM(seg.linedef->id);
    break;
  case FX_RotateAbsoluteDegrees:
    result = DegreesToShortBAM(seg.linedef->id);
    break;
  case FX_RotateRelativeBAM:
    result = ComputeAngle_BAM(dx, dy);
    result += static_cast<short_angle_t>(seg.linedef->id);
    break;
  case FX_RotateAbsoluteBAM:
    result = static_cast<short_angle_t>(seg.linedef->id);
    break;
  case FX_DoNotRotate:
    result = ComputeAngle_BAM(dx, dy);
    break;
  }

  return result;
}

//
// Write out the full set of vertices
//

void PutVertices(WadIO &io, Level &level, bool fractional, bool include_new_verts)
{
  const size_t vert_count = include_new_verts ? level.vertices.size() : level.num_old_vert;
  io.StartWritingLump("VERTEXES");

  for (size_t i = 0; i < vert_count; i++)
  {
    const Vertex &vert = *level.vertices[i];
    if (fractional)
    {
      MapVertexFractional raw;
      raw.x = GetLittleEndian(FloatToFixed(vert.x));
      raw.y = GetLittleEndian(FloatToFixed(vert.y));
      io.AddToLump(&raw, sizeof(raw));
    }
    else
    {
      MapVertexIntegral raw;
      raw.x = GetLittleEndian(FloatToShort(floor(vert.x)));
      raw.y = GetLittleEndian(FloatToShort(floor(vert.y)));
      io.AddToLump(&raw, sizeof(raw));
    }
  }
}

//
// Vanilla format
//

void PutSegs_DoomBSP(WadIO &io, const Level &level)
{
  io.StartWritingLump("SEGS");

  for (auto &seg : level.segs)
  {
    MapSegmentDoomBSP raw;

    raw.start = GetLittleEndian(IndexToShort(seg->start->index));
    raw.end = GetLittleEndian(IndexToShort(seg->end->index));
    raw.angle = GetLittleEndian(VanillaSegAngle(*seg));
    raw.linedef = GetLittleEndian(IndexToShort(seg->linedef->index));
    raw.flip = GetLittleEndian(seg->side);
    raw.dist = GetLittleEndian(VanillaSegDist(*seg));

    io.AddToLump(&raw, sizeof(raw));

    if (HAS_BIT(config.debug, DEBUG_BSP))
    {
      PrintLine(Log::DEBUG,
                "[{}] {}  Vert {:04X}->{:04X}  Line {:04X} {}  Angle {:04X}  ({:1.1f},{:1.1f}) -> ({:1.1f},{:1.1f})", __func__,
                seg->index, GetLittleEndian(raw.start), GetLittleEndian(raw.end), GetLittleEndian(raw.linedef),
                seg->side ? "L" : "R", GetLittleEndian(raw.angle), seg->start->x, seg->start->y, seg->end->x, seg->end->y);
    }
  }
}

void PutSubsecs_DoomBSP(WadIO &io, const Level &level)
{
  io.StartWritingLump("SSECTORS");

  for (auto &sub : level.subsecs)
  {
    MapSubsectorDoomBSP raw;

    raw.first = GetLittleEndian(IndexToShort(sub->seg_list->index));
    raw.num = GetLittleEndian(IndexToShort(sub->seg_count));

    io.AddToLump(&raw, sizeof(raw));

    if (HAS_BIT(config.debug, DEBUG_BSP))
    {
      PrintLine(Log::DEBUG, "[{}] {}  First {:04X}  Num {:04X} Mid ({:1.1f},{:1.1f})", __func__, sub->index,
                GetLittleEndian(raw.first), GetLittleEndian(raw.num), sub->mid_x, sub->mid_y);
    }
  }
}

static void PutOneNode_Vanilla(WadIO &io, Node *node, size_t &node_cur_index)
{
  if (node == nullptr) return;

  PutOneNode_Vanilla(io, node->r.node, node_cur_index);
  PutOneNode_Vanilla(io, node->l.node, node_cur_index);

  node->index = node_cur_index++;

  MapNodeDoomBSP raw;

  raw.x = GetLittleEndian(FloatToShort(node->x));
  raw.y = GetLittleEndian(FloatToShort(node->y));
  raw.dx = GetLittleEndian(FloatToShort(node->dx));
  raw.dy = GetLittleEndian(FloatToShort(node->dy));

  raw.b1.minx = GetLittleEndian(node->r.bounds.minx);
  raw.b1.miny = GetLittleEndian(node->r.bounds.miny);
  raw.b1.maxx = GetLittleEndian(node->r.bounds.maxx);
  raw.b1.maxy = GetLittleEndian(node->r.bounds.maxy);

  raw.b2.minx = GetLittleEndian(node->l.bounds.minx);
  raw.b2.miny = GetLittleEndian(node->l.bounds.miny);
  raw.b2.maxx = GetLittleEndian(node->l.bounds.maxx);
  raw.b2.maxy = GetLittleEndian(node->l.bounds.maxy);

  if (node->r.node)
  {
    raw.right = GetLittleEndian(IndexToShort(node->r.node->index));
  }
  else if (node->r.subsec)
  {
    raw.right = GetLittleEndian(IndexToShort(node->r.subsec->index | NF_SUBSECTOR_VANILLA));
  }
  else
  {
    throw RuntimeException("Bad right child in node {}", node->index);
  }

  if (node->l.node)
  {
    raw.left = GetLittleEndian(IndexToShort(node->l.node->index));
  }
  else if (node->l.subsec)
  {
    raw.left = GetLittleEndian(IndexToShort(node->l.subsec->index | NF_SUBSECTOR_VANILLA));
  }
  else
  {
    throw RuntimeException("Bad left child in node {}", node->index);
  }

  io.AddToLump(&raw, sizeof(raw));

  if (HAS_BIT(config.debug, DEBUG_BSP))
  {
    PrintLine(Log::DEBUG, "[{}] {}  Left {:04X}  Right {:04X}  ({:1.1f},{:1.1f}) -> ({:1.1f},{:1.1f})", __func__, node->index,
              GetLittleEndian(raw.left), GetLittleEndian(raw.right), node->x, node->y, node->x + node->dx, node->y + node->dy);
  }
}

void PutNodes_DoomBSP(WadIO &io, const Level &level)
{
  size_t node_cur_index = 0;
  io.StartWritingLump("NODES");

  PutOneNode_Vanilla(io, level.root_node, node_cur_index);

  if (node_cur_index != level.nodes.size())
  {
    throw RuntimeException("[{}] miscounted ({} != {})", __func__, node_cur_index, level.nodes.size());
  }
}

void PutLeafs_DoomBSP(WadIO &io, const Level &level)
{
  io.StartWritingLump("LEAFS");
  uint16_t actual_seg_index = 0;

  for (auto &subsec : level.subsecs)
  {
    const Segment *seg = subsec->seg_list;
    const uint16_t seg_count = IndexToShort(subsec->seg_count);
    const auto le_seg_count = GetLittleEndian(seg_count);
    io.AddToLump(&le_seg_count, sizeof(le_seg_count));

    if (HAS_BIT(config.debug, DEBUG_BSP))
    {
      PrintLine(Log::DEBUG, "[{}] Subsector[{}] leaf references: {}", __func__, subsec->index, seg_count);
    }

    for (size_t j = 0; j < seg_count; j++)
    {
      // Do not remove minisegs from tree before
      // we are able to write all this
      MapLeafRefDoomBSP raw;
      const Vertex *vert = seg->start;

      raw.vertex = GetLittleEndian(IndexToShort(vert->index));
      if (seg->linedef)
      {
        raw.seg = GetLittleEndian(actual_seg_index);
        actual_seg_index++;
      }
      else
      {
        raw.seg = NO_INDEX_INT16;
      }

      io.AddToLump(&raw, sizeof(raw));

      seg = seg->next;

      if (HAS_BIT(config.debug, DEBUG_BSP))
      {
        PrintLine(Log::DEBUG, "[{}] Segment = {} Vertex = {}", __func__, +raw.seg, +raw.vertex);
      }
    }
  }
}

//
// DeePBSPV4 format
//

void PutSegs_DeePBSPV4(WadIO &io, const Level &level)
{
  io.StartWritingLump("SEGS");

  for (auto &seg : level.segs)
  {
    MapSegmentDeePBSPV4 raw;

    raw.start = GetLittleEndian(IndexToUInt(seg->start->index));
    raw.end = GetLittleEndian(IndexToUInt(seg->end->index));
    raw.angle = GetLittleEndian(VanillaSegAngle(*seg));
    raw.linedef = GetLittleEndian(IndexToShort(seg->linedef->index));
    raw.flip = GetLittleEndian(seg->side);
    raw.dist = GetLittleEndian(VanillaSegDist(*seg));

    io.AddToLump(&raw, sizeof(raw));

    if (HAS_BIT(config.debug, DEBUG_BSP))
    {
      PrintLine(Log::DEBUG,
                "[{}] {}  Vert {:08X}->{:08X}  Line {:04X} {}  Angle {:04X}  ({:1.1f},{:1.1f}) -> ({:1.1f},{:1.1f})", __func__,
                seg->index, GetLittleEndian(raw.start), GetLittleEndian(raw.end), GetLittleEndian(raw.linedef),
                seg->side ? "L" : "R", GetLittleEndian(raw.angle), seg->start->x, seg->start->y, seg->end->x, seg->end->y);
    }
  }
}

void PutSubsecs_DeePBSPV4(WadIO &io, const Level &level)
{
  io.StartWritingLump("SSECTORS");

  for (auto &sub : level.subsecs)
  {
    MapSubsectorDeePBSPV4 raw;

    raw.first = GetLittleEndian(IndexToUInt(sub->seg_list->index));
    raw.num = GetLittleEndian(IndexToShort(sub->seg_count));

    io.AddToLump(&raw, sizeof(raw));

    if (HAS_BIT(config.debug, DEBUG_BSP))
    {
      PrintLine(Log::DEBUG, "[{}] {}  First {:08X}  Num {:04X} Mid ({:1.1f},{:1.1f})", __func__, sub->index,
                GetLittleEndian(raw.first), GetLittleEndian(raw.num), sub->mid_x, sub->mid_y);
    }
  }
}

static void PutOneNode_DeePBSPV4(WadIO &io, Node *node, size_t &node_cur_index)
{
  if (node == nullptr) return;

  PutOneNode_DeePBSPV4(io, node->r.node, node_cur_index);
  PutOneNode_DeePBSPV4(io, node->l.node, node_cur_index);

  node->index = node_cur_index++;

  MapNodeDeePBSPV4 raw;

  raw.x = GetLittleEndian(FloatToShort(node->x));
  raw.y = GetLittleEndian(FloatToShort(node->y));
  raw.dx = GetLittleEndian(FloatToShort(node->dx));
  raw.dy = GetLittleEndian(FloatToShort(node->dy));

  raw.b1.minx = GetLittleEndian(node->r.bounds.minx);
  raw.b1.miny = GetLittleEndian(node->r.bounds.miny);
  raw.b1.maxx = GetLittleEndian(node->r.bounds.maxx);
  raw.b1.maxy = GetLittleEndian(node->r.bounds.maxy);

  raw.b2.minx = GetLittleEndian(node->l.bounds.minx);
  raw.b2.miny = GetLittleEndian(node->l.bounds.miny);
  raw.b2.maxx = GetLittleEndian(node->l.bounds.maxx);
  raw.b2.maxy = GetLittleEndian(node->l.bounds.maxy);

  if (node->r.node)
  {
    raw.right = GetLittleEndian(IndexToUInt(node->r.node->index));
  }
  else if (node->r.subsec)
  {
    raw.right = GetLittleEndian(IndexToUInt(node->r.subsec->index | NF_SUBSECTOR));
  }
  else
  {
    throw RuntimeException("[{}] Bad right child in node {}", __func__, node->index);
  }

  if (node->l.node)
  {
    raw.left = GetLittleEndian(IndexToUInt(node->l.node->index));
  }
  else if (node->l.subsec)
  {
    raw.left = GetLittleEndian(IndexToUInt(node->l.subsec->index | NF_SUBSECTOR));
  }
  else
  {
    throw RuntimeException("[{}] Bad left child in node {}", __func__, node->index);
  }

  io.AddToLumpZ(&raw, sizeof(raw));

  if (HAS_BIT(config.debug, DEBUG_BSP))
  {
    PrintLine(Log::DEBUG, "[{}] {}  Left {:08X}  Right {:08X}  ({:1.1f},{:1.1f}) -> ({:1.1f},{:1.1f})", __func__, node->index,
              GetLittleEndian(raw.left), GetLittleEndian(raw.right), node->x, node->y, node->x + node->dx, node->y + node->dy);
  }
}

void PutNodes_DeePBSPV4(WadIO &io, const Level &level)
{
  size_t node_cur_index = 0;
  io.StartWritingLump("NODES");
  io.AddToLump("xNd4\0\0\0\0", 8);

  PutOneNode_DeePBSPV4(io, level.root_node, node_cur_index);

  if (node_cur_index != level.nodes.size())
  {
    throw RuntimeException("[{}] miscounted ({} != {})", __func__, node_cur_index, level.nodes.size());
  }
}

void PutLeafs_DeePBSPV4(WadIO &io, const Level &level)
{
  io.StartWritingLump("LEAFS");
  uint32_t actual_seg_index = 0;

  for (auto &subsec : level.subsecs)
  {
    const Segment *seg = subsec->seg_list;
    const uint32_t seg_count = IndexToUInt(subsec->seg_count);
    const auto le_seg_count = GetLittleEndian(seg_count);
    io.AddToLump(&le_seg_count, sizeof(le_seg_count));

    if (HAS_BIT(config.debug, DEBUG_BSP))
    {
      PrintLine(Log::DEBUG, "[{}] Subsector[{}] leaf references: {}", __func__, subsec->index, seg_count);
    }

    for (size_t j = 0; j < seg_count; j++)
    {
      // Do not remove minisegs from tree before
      // we are able to write all this
      MapLeafRefDeePBSPV4 raw;
      const Vertex *vert = seg->start;

      raw.vertex = GetLittleEndian(IndexToUInt(vert->index));
      if (seg->linedef)
      {
        raw.seg = GetLittleEndian(actual_seg_index);
        actual_seg_index++;
      }
      else
      {
        raw.seg = NO_INDEX_INT32;
      }

      io.AddToLump(&raw, sizeof(raw));

      seg = seg->next;

      if (HAS_BIT(config.debug, DEBUG_BSP))
      {
        PrintLine(Log::DEBUG, "[{}] Segment = {} Vertex = {}", __func__, +raw.seg, +raw.vertex);
      }
    }
  }
}

//
// ZDBSP formats -- XNOD, ZNOD, XGLN, ZGLN, XGL2, ZGL2, XGL3, ZGL3
//

static void PutVertices_XNOD(WadIO &io, Level &level)
{
  uint32_t orgverts = GetLittleEndian(IndexToUInt(level.num_old_vert));
  uint32_t newverts = GetLittleEndian(IndexToUInt(level.num_new_vert));

  io.AddToLumpZ(&orgverts, sizeof(orgverts));
  io.AddToLumpZ(&newverts, sizeof(newverts));

  size_t count = 0;
  for (auto &vert : level.vertices)
  {
    MapVertexXNOD raw;

    if (!vert->is_new)
    {
      continue;
    }

    raw.x = GetLittleEndian(FloatToFixed(vert->x));
    raw.y = GetLittleEndian(FloatToFixed(vert->y));

    io.AddToLumpZ(&raw, sizeof(raw));

    count++;
  }

  if (count != level.num_new_vert)
  {
    throw RuntimeException("[{}] miscounted ({} != {})", __func__, count, level.num_new_vert);
  }
}

static void PutSubsecs_XNOD(WadIO &io, const Level &level)
{
  uint32_t raw_num = GetLittleEndian(IndexToUInt(level.subsecs.size()));
  io.AddToLumpZ(&raw_num, sizeof(raw_num));

  size_t cur_seg_index = 0;
  for (auto &sub : level.subsecs)
  {
    MapSubsectorXNOD raw;
    raw.segnum = GetLittleEndian(IndexToUInt(sub->seg_count));
    io.AddToLumpZ(&raw, sizeof(raw));

    // sanity check the seg index values
    size_t count = 0;
    for (const Segment *seg = sub->seg_list; seg; seg = seg->next, cur_seg_index++)
    {
      if (cur_seg_index != seg->index)
      {
        throw RuntimeException("[{}] seg index mismatch in sub {} ({} != {})", __func__, sub->index, cur_seg_index, seg->index);
      }

      count++;
    }

    if (count != sub->seg_count)
    {
      throw RuntimeException("[{}] miscounted segs in sub {} ({} != {})", __func__, sub->index, count, sub->seg_count);
    }
  }

  if (cur_seg_index != level.segs.size())
  {
    throw RuntimeException("[{}] miscounted segs ({} != {})", __func__, cur_seg_index, level.segs.size());
  }
}

static void PutSegs_XNOD(WadIO &io, const Level &level)
{
  uint32_t raw_num = GetLittleEndian(IndexToUInt(level.segs.size()));
  io.AddToLumpZ(&raw_num, sizeof(raw_num));

  for (auto &seg : level.segs)
  {
    MapSegmentXNOD raw;

    raw.start = GetLittleEndian(IndexToUInt(seg->start->index));
    raw.end = GetLittleEndian(IndexToUInt(seg->end->index));
    raw.linedef = GetLittleEndian(IndexToShort(seg->linedef->index));
    raw.side = seg->side;

    io.AddToLumpZ(&raw, sizeof(raw));

    if (HAS_BIT(config.debug, DEBUG_BSP))
    {
      PrintLine(Log::DEBUG, "[{}] {}  Vert {:04X}->{:04X}  Line {:04X} {}  ({:1.1f},{:1.1f}) -> ({:1.1f},{:1.1f})", __func__,
                seg->index, GetLittleEndian(raw.start), GetLittleEndian(raw.end), GetLittleEndian(raw.linedef),
                raw.side ? "L" : "R", seg->start->x, seg->start->y, seg->end->x, seg->end->y);
    }
  }
}

static void PutOneNode_XNOD(WadIO &io, Node *node, size_t &node_cur_index)
{
  if (node == nullptr) return;

  PutOneNode_XNOD(io, node->r.node, node_cur_index);
  PutOneNode_XNOD(io, node->l.node, node_cur_index);

  node->index = node_cur_index++;

  MapNodeXNOD raw;

  raw.x = GetLittleEndian(FloatToShort(node->x));
  raw.y = GetLittleEndian(FloatToShort(node->y));
  raw.dx = GetLittleEndian(FloatToShort(node->dx));
  raw.dy = GetLittleEndian(FloatToShort(node->dy));

  raw.b1.minx = GetLittleEndian(node->r.bounds.minx);
  raw.b1.miny = GetLittleEndian(node->r.bounds.miny);
  raw.b1.maxx = GetLittleEndian(node->r.bounds.maxx);
  raw.b1.maxy = GetLittleEndian(node->r.bounds.maxy);

  raw.b2.minx = GetLittleEndian(node->l.bounds.minx);
  raw.b2.miny = GetLittleEndian(node->l.bounds.miny);
  raw.b2.maxx = GetLittleEndian(node->l.bounds.maxx);
  raw.b2.maxy = GetLittleEndian(node->l.bounds.maxy);

  if (node->r.node)
  {
    raw.right = GetLittleEndian(IndexToUInt(node->r.node->index));
  }
  else if (node->r.subsec)
  {
    raw.right = GetLittleEndian(IndexToUInt(node->r.subsec->index | NF_SUBSECTOR));
  }
  else
  {
    throw RuntimeException("[{}] Bad right child in ZDBSP node {}", __func__, node->index);
  }

  if (node->l.node)
  {
    raw.left = GetLittleEndian(IndexToUInt(node->l.node->index));
  }
  else if (node->l.subsec)
  {
    raw.left = GetLittleEndian(IndexToUInt(node->l.subsec->index | NF_SUBSECTOR));
  }
  else
  {
    throw RuntimeException("[{}] Bad left child in ZDBSP node {}", __func__, node->index);
  }

  io.AddToLumpZ(&raw, sizeof(raw));

  if (HAS_BIT(config.debug, DEBUG_BSP))
  {
    PrintLine(Log::DEBUG, "[{}] {}  Left {:08X}  Right {:08X}  ({},{}) -> ({},{})", __func__, node->index,
              GetLittleEndian(raw.left), GetLittleEndian(raw.right), node->x, node->y, node->x + node->dx, node->y + node->dy);
  }
}

static void PutNodes_XNOD(WadIO &io, const Level &level)
{
  size_t node_cur_index = 0;
  uint32_t raw_num = GetLittleEndian(IndexToUInt(level.nodes.size()));
  io.AddToLumpZ(&raw_num, sizeof(raw_num));

  PutOneNode_XNOD(io, level.root_node, node_cur_index);

  if (node_cur_index != level.nodes.size())
  {
    throw RuntimeException("[{}] miscounted ({} != {})", __func__, node_cur_index, level.nodes.size());
  }
}

static void PutSegs_XGLN(WadIO &io, const Level &level)
{
  uint32_t raw_num = GetLittleEndian(IndexToUInt(level.segs.size()));
  io.AddToLumpZ(&raw_num, sizeof(raw_num));

  for (auto &seg : level.segs)
  {
    MapSegmentXGLN raw;

    raw.vertex = GetLittleEndian(IndexToUInt(seg->start->index));
    raw.partner = GetLittleEndian(IndexToUInt(seg->partner ? seg->partner->index : NO_INDEX));
    raw.linedef = GetLittleEndian(IndexToShort(seg->linedef ? seg->linedef->index : NO_INDEX));
    raw.side = seg->side;

    io.AddToLumpZ(&raw, sizeof(raw));

    if (HAS_BIT(config.debug, DEBUG_BSP))
    {
      PrintLine(Log::DEBUG, "[{}] {}  Vert {:04X}  Line {:04X} {}  ({:1.1f},{:1.1f}) -> ({:1.1f},{:1.1f})", __func__,
                seg->index, GetLittleEndian(raw.vertex), GetLittleEndian(raw.linedef), raw.side ? "L" : "R", seg->start->x,
                seg->start->y, seg->end->x, seg->end->y);
    }
  }
}

static void PutSegs_XGL2(WadIO &io, const Level &level)
{
  uint32_t raw_num = GetLittleEndian(IndexToUInt(level.segs.size()));
  io.AddToLumpZ(&raw_num, sizeof(raw_num));

  for (auto &seg : level.segs)
  {
    MapSegmentXGL2 raw;

    raw.vertex = GetLittleEndian(IndexToUInt(seg->start->index));
    raw.partner = GetLittleEndian(IndexToUInt(seg->partner ? seg->partner->index : NO_INDEX));
    raw.linedef = GetLittleEndian(IndexToUInt(seg->linedef ? seg->linedef->index : NO_INDEX));
    raw.side = seg->side;

    io.AddToLumpZ(&raw, sizeof(raw));

    if (HAS_BIT(config.debug, DEBUG_BSP))
    {
      PrintLine(Log::DEBUG, "[{}] {}  Vert {:04X}  Line {:04X} {}  ({:1.1f},{:1.1f}) -> ({:1.1f},{:1.1f})", __func__,
                seg->index, GetLittleEndian(raw.vertex), GetLittleEndian(raw.linedef), raw.side ? "L" : "R", seg->start->x,
                seg->start->y, seg->end->x, seg->end->y);
    }
  }
}

static void PutOneNode_XGL3(WadIO &io, Node *node, size_t &node_cur_index)
{
  if (node == nullptr) return;

  PutOneNode_XGL3(io, node->r.node, node_cur_index);
  PutOneNode_XGL3(io, node->l.node, node_cur_index);

  node->index = node_cur_index++;

  MapNodeXGL3 raw;

  raw.x = GetLittleEndian(FloatToFixed(node->x));
  raw.y = GetLittleEndian(FloatToFixed(node->y));
  raw.dx = GetLittleEndian(FloatToFixed(node->dx));
  raw.dy = GetLittleEndian(FloatToFixed(node->dy));

  raw.b1.minx = GetLittleEndian(node->r.bounds.minx);
  raw.b1.miny = GetLittleEndian(node->r.bounds.miny);
  raw.b1.maxx = GetLittleEndian(node->r.bounds.maxx);
  raw.b1.maxy = GetLittleEndian(node->r.bounds.maxy);

  raw.b2.minx = GetLittleEndian(node->l.bounds.minx);
  raw.b2.miny = GetLittleEndian(node->l.bounds.miny);
  raw.b2.maxx = GetLittleEndian(node->l.bounds.maxx);
  raw.b2.maxy = GetLittleEndian(node->l.bounds.maxy);

  if (node->r.node)
  {
    raw.right = GetLittleEndian(IndexToUInt(node->r.node->index));
  }
  else if (node->r.subsec)
  {
    raw.right = GetLittleEndian(IndexToUInt(node->r.subsec->index | NF_SUBSECTOR));
  }
  else
  {
    throw RuntimeException("[{}] Bad right child in ZDBSP node {}", __func__, node->index);
  }

  if (node->l.node)
  {
    raw.left = GetLittleEndian(IndexToUInt(node->l.node->index));
  }
  else if (node->l.subsec)
  {
    raw.left = GetLittleEndian(IndexToUInt(node->l.subsec->index | NF_SUBSECTOR));
  }
  else
  {
    throw RuntimeException("[{}] Bad left child in ZDBSP node {}", __func__, node->index);
  }

  io.AddToLumpZ(&raw, sizeof(raw));

  if (HAS_BIT(config.debug, DEBUG_BSP))
  {
    PrintLine(Log::DEBUG, "[{}] {}  Left {:08X}  Right {:08X}  ({},{}) -> ({},{})", __func__, node->index,
              GetLittleEndian(raw.left), GetLittleEndian(raw.right), node->x, node->y, node->x + node->dx, node->y + node->dy);
  }
}

static void PutNodes_XGL3(WadIO &io, const Level &level)
{
  size_t node_cur_index = 0;
  uint32_t raw_num = GetLittleEndian(IndexToUInt(level.nodes.size()));
  io.AddToLumpZ(&raw_num, sizeof(raw_num));

  PutOneNode_XGL3(io, level.root_node, node_cur_index);

  if (node_cur_index != level.nodes.size())
  {
    throw RuntimeException("[{}] miscounted ({} != {})", __func__, node_cur_index, level.nodes.size());
  }
}

//
// The family of ZDBSP BSP tree formats use a single lump no matter what
//
void PutTree_ZDBSP(WadIO &io, Level &level, std::string_view lumpname, BspFormat bsp_format, bool compress)
{
  if (bsp_format == BspFormat::XNOD) NormaliseBspTree(level);

  SortSegs(level);

  io.StartWritingLump(lumpname);

  if (bsp_format == BspFormat::XNOD) io.AddToLump(compress ? "ZNOD" : "XNOD", 4);
  if (bsp_format == BspFormat::XGLN) io.AddToLump(compress ? "ZGLN" : "XGLN", 4);
  if (bsp_format == BspFormat::XGL2) io.AddToLump(compress ? "ZGL2" : "XGL2", 4);
  if (bsp_format == BspFormat::XGL3) io.AddToLump(compress ? "ZGL3" : "XGL3", 4);

  if (compress) io.Begin_Zlib();

  PutVertices_XNOD(io, level);
  PutSubsecs_XNOD(io, level);

  if (bsp_format == BspFormat::XNOD) PutSegs_XNOD(io, level);
  if (bsp_format == BspFormat::XGLN) PutSegs_XGLN(io, level);
  if (bsp_format == BspFormat::XGL2 || bsp_format == BspFormat::XGL3) PutSegs_XGL2(io, level);

  if (bsp_format == BspFormat::XNOD || bsp_format == BspFormat::XGLN || bsp_format == BspFormat::XGL2) PutNodes_XNOD(io, level);
  if (bsp_format == BspFormat::XGL3) PutNodes_XGL3(io, level);

  if (compress) io.Finish_Zlib();
}

//
// glBSP formats
//

// [EB]
template <std::size_t N>
struct FixedString
{
  char data[N]{};

  constexpr FixedString(const char (&str)[N])
  {
    std::copy_n(str, N, data);
  }

  constexpr operator std::string_view() const
  {
    return {data, N - 1};
  }
};

//
// So.. what the fuck is happening?
// Well... the different GLBSP lumps are very similar across versions
// but differ only some slight differences in some key aspects.
//

#define VERT(e, b)                                        \
  if constexpr (format == (GlBspFormat::e))               \
  {                                                       \
    static_assert((B == (b)), #e " format is malformed"); \
  }

#define BARE(e, t)                                                        \
  if constexpr (format == (GlBspFormat::e))                               \
  {                                                                       \
    static_assert(std::is_same_v<RawType, t>, #e " format is malformed"); \
  }

#define PREFIX(e, t, h)                                                                                     \
  if constexpr (format == (GlBspFormat::e))                                                                 \
  {                                                                                                         \
    static_assert(std::is_same_v<RawType, t> && std::string_view(magic) == (h), #e " format is malformed"); \
  }

//
// Data IO
//

#define READER_A(name) static void name(const Level &level, ExtractedGlBspLumps &data)

#define READER_B(name)          \
  template <GlBspFormat format> \
  static void name(const Level &level, ExtractedGlBspLumps &data)

#define WRITER(name)                                                      \
  template <GlBspFormat format, FixedString magic = "", typename RawType> \
  static void name(WadIO &io, std::vector<RawType> &data)

//
// Util
//

constexpr uint16_t GL_VERT_15 = BIT(15);
constexpr uint32_t GL_VERT_30 = BIT(30);
constexpr uint32_t GL_VERT_31 = BIT(31);

template <GlBspFormat format, uint32_t B, typename IndexType>
static IndexType VertexIndex_GLBSP(const Vertex *V)
{
  VERT(V1, GL_VERT_15);
  VERT(V2, GL_VERT_15);
  VERT(V3, GL_VERT_30);
  VERT(V4, GL_VERT_31);
  VERT(V5, GL_VERT_31);

  const auto index_normal = static_cast<IndexType>(V->index);
  const auto index_glbsp = static_cast<IndexType>(V->index_glbsp);
  const IndexType index = !V->is_new ? index_normal : (index_glbsp | B);
  return GetLittleEndian(index);
}

//
// Impl
//

READER_A(GetVertexes0_GLBSP)
{
  MapVertexIntegral v0 = {};
  for (const auto &v : level.vertices)
  {
    if (!v->is_new)
    {
      continue;
    }

    v0.x = GetLittleEndian(FloatToShort(v->x));
    v0.y = GetLittleEndian(FloatToShort(v->y));
    data.vertexes0.push_back(v0);
  }
}

READER_A(GetVertexes1_GLBSP)
{
  MapVertexFractional v1 = {};
  for (const auto &v : level.vertices)
  {
    if (!v->is_new)
    {
      continue;
    }

    v1.x = GetLittleEndian(FloatToFixed(v->x));
    v1.y = GetLittleEndian(FloatToFixed(v->y));
    data.vertexes1.push_back(v1);
  }
}

READER_A(GetNodes0_GLBSP)
{
  MapNodeDoomBSP n0 = {};
  for (const auto &n : level.nodes)
  {
    n0.x = GetLittleEndian(FloatToShort(n->x));
    n0.y = GetLittleEndian(FloatToShort(n->y));
    n0.dx = GetLittleEndian(FloatToShort(n->dx));
    n0.dy = GetLittleEndian(FloatToShort(n->dy));

    n0.b1.minx = GetLittleEndian(n->r.bounds.minx);
    n0.b1.miny = GetLittleEndian(n->r.bounds.miny);
    n0.b1.maxx = GetLittleEndian(n->r.bounds.maxx);
    n0.b1.maxy = GetLittleEndian(n->r.bounds.maxy);

    n0.b2.minx = GetLittleEndian(n->l.bounds.minx);
    n0.b2.miny = GetLittleEndian(n->l.bounds.miny);
    n0.b2.maxx = GetLittleEndian(n->l.bounds.maxx);
    n0.b2.maxy = GetLittleEndian(n->l.bounds.maxy);

    n0.right = GetLittleEndian(IndexToShort(n->r.node ? n->r.node->index : (n->r.subsec->index | NF_SUBSECTOR_VANILLA)));
    n0.left = GetLittleEndian(IndexToShort(n->l.node ? n->l.node->index : (n->l.subsec->index | NF_SUBSECTOR_VANILLA)));

    data.nodes0.push_back(n0);
  }
}

READER_A(GetNodes1_GLBSP)
{
  MapNodeDeePBSPV4 n1 = {};
  for (const auto &n : level.nodes)
  {
    n1.x = GetLittleEndian(FloatToShort(n->x));
    n1.y = GetLittleEndian(FloatToShort(n->y));
    n1.dx = GetLittleEndian(FloatToShort(n->dx));
    n1.dy = GetLittleEndian(FloatToShort(n->dy));

    n1.b1.minx = GetLittleEndian(n->r.bounds.minx);
    n1.b1.miny = GetLittleEndian(n->r.bounds.miny);
    n1.b1.maxx = GetLittleEndian(n->r.bounds.maxx);
    n1.b1.maxy = GetLittleEndian(n->r.bounds.maxy);

    n1.b2.minx = GetLittleEndian(n->l.bounds.minx);
    n1.b2.miny = GetLittleEndian(n->l.bounds.miny);
    n1.b2.maxx = GetLittleEndian(n->l.bounds.maxx);
    n1.b2.maxy = GetLittleEndian(n->l.bounds.maxy);

    n1.right = GetLittleEndian(IndexToUInt(n->r.node ? n->r.node->index : (n->r.subsec->index | NF_SUBSECTOR)));
    n1.left = GetLittleEndian(IndexToUInt(n->l.node ? n->l.node->index : (n->l.subsec->index | NF_SUBSECTOR)));

    data.nodes1.push_back(n1);
  }
}

READER_A(GetSubsectors0_GLBSP)
{
  MapSubsectorDoomBSP ss0 = {};
  for (const auto &ss : level.subsecs)
  {
    ss0.first = GetLittleEndian(IndexToShort(ss->seg_list->index));
    ss0.num = GetLittleEndian(IndexToShort(ss->seg_count));

    data.subsectors0.push_back(ss0);
  }
}

READER_A(GetSubsectors1_GLBSP)
{
  MapSubsectorGlv3 ss1 = {};
  for (const auto &ss : level.subsecs)
  {
    ss1.first = GetLittleEndian(IndexToUInt(ss->seg_list->index));
    ss1.num = GetLittleEndian(IndexToUInt(ss->seg_count));

    data.subsectors1.push_back(ss1);
  }
}

READER_A(GetSubsectors2_GLBSP)
{
  MapSubsectorDeePBSPV4 ss2 = {};
  for (const auto &ss : level.subsecs)
  {
    ss2.first = GetLittleEndian(IndexToUInt(ss->seg_list->index));
    ss2.num = GetLittleEndian(IndexToShort(ss->seg_count));

    data.subsectors2.push_back(ss2);
  }
}

READER_A(GetSegs0_GLBSP)
{
  MapSegmentGlv1 s0 = {};

  for (const auto &s : level.segs)
  {
    s0.start = VertexIndex_GLBSP<GlBspFormat::V1, GL_VERT_15, uint16_t>(s->start);
    s0.end = VertexIndex_GLBSP<GlBspFormat::V1, GL_VERT_15, uint16_t>(s->end);
    s0.linedef = GetLittleEndian(IndexToShort(s->linedef ? s->linedef->index : NO_INDEX));
    s0.flip = s->side;
    s0.partner = GetLittleEndian(IndexToShort(s->partner ? s->partner->index : NO_INDEX));

    data.segs0.push_back(s0);
  }
}

READER_B(GetSegs1_GLBSP)
{
  constexpr auto gl_vert = (format == GlBspFormat::V5) ? GL_VERT_31 : GL_VERT_30;
  MapSegmentGlv3 s1 = {};

  for (const auto &s : level.segs)
  {
    s1.start = VertexIndex_GLBSP<format, gl_vert, uint32_t>(s->start);
    s1.end = VertexIndex_GLBSP<format, gl_vert, uint32_t>(s->end);
    s1.linedef = GetLittleEndian(IndexToShort(s->linedef ? s->linedef->index : NO_INDEX));
    s1.flip = s->side;
    s1.partner = GetLittleEndian(IndexToUInt(s->partner ? s->partner->index : NO_INDEX));

    data.segs1.push_back(s1);
  }
}

READER_A(GetSegs2_GLBSP)
{
  MapSegmentGlv4 s2 = {};

  for (const auto &s : level.segs)
  {
    s2.start = VertexIndex_GLBSP<GlBspFormat::V4, GL_VERT_31, uint32_t>(s->start);
    s2.end = VertexIndex_GLBSP<GlBspFormat::V4, GL_VERT_31, uint32_t>(s->end);
    s2.linedef = GetLittleEndian(IndexToShort(s->linedef ? s->linedef->index : NO_INDEX));
    s2.flip = s->side;

    data.segs2.push_back(s2);
  }
}

WRITER(PutVertices_GLBSP)
{
  BARE(V1, MapVertexIntegral);
  PREFIX(V2, MapVertexFractional, "gNd2");
  PREFIX(V3, MapVertexFractional, "gNd2");
  PREFIX(V4, MapVertexFractional, "gNd4");
  PREFIX(V5, MapVertexFractional, "gNd5");

  io.StartWritingLump(GL_VERT);

  if (!std::string_view(magic).empty())
  {
    // All non-empty headers are 4 characters
    io.AddToLump(&magic, 4);
  }

  for (const auto &v : data)
  {
    io.AddToLump(&v, sizeof(v));
  }
}

WRITER(PutNodes_GLBSP)
{
  BARE(V1, MapNodeDoomBSP);
  BARE(V2, MapNodeDoomBSP);
  BARE(V3, MapNodeDoomBSP);
  BARE(V4, MapNodeDeePBSPV4);
  BARE(V5, MapNodeDeePBSPV4);

  io.StartWritingLump(GL_NODES);

  if (!std::string_view(magic).empty())
  {
    // All non-empty headers are 4 characters
    io.AddToLump(&magic, 4);
  }

  for (const auto &n : data)
  {
    io.AddToLump(&n, sizeof(n));
  }
}

WRITER(PutSubsectors_GLBSP)
{
  BARE(V1, MapSubsectorDoomBSP);
  BARE(V2, MapSubsectorDoomBSP);
  PREFIX(V3, MapSubsectorGlv3, "gNd3");
  BARE(V4, MapSubsectorDeePBSPV4);
  BARE(V5, MapSubsectorGlv3);

  io.StartWritingLump(GL_SSECT);

  if (!std::string_view(magic).empty())
  {
    // All non-empty headers are 4 characters
    io.AddToLump(&magic, 4);
  }

  for (const auto &ss : data)
  {
    io.AddToLump(&ss, sizeof(ss));
  }
}

WRITER(PutSegs_GLBSP)
{
  BARE(V1, MapSegmentGlv1);
  BARE(V2, MapSegmentGlv1);
  PREFIX(V3, MapSegmentGlv3, "gNd3");
  BARE(V4, MapSegmentGlv4);
  BARE(V5, MapSegmentGlv3);

  io.StartWritingLump(GL_SEGS);

  if (!std::string_view(magic).empty())
  {
    // All non-empty headers are 4 characters
    io.AddToLump(&magic, 4);
  }

  for (const auto &s : data)
  {
    io.AddToLump(&s, sizeof(s));
  }
}

#undef VERT
#undef BARE
#undef PREFIX
#undef READER
#undef WRITER

void g()
{
    
}

static uint32_t CalcChecksum_GLBSP(WadIO &io, Level &level)
{
  uint32_t crc = 1;

  auto vertexes = io.ReadLevelLump<byte>(level.lumps.label, "VERTEXES");
  if (!vertexes.empty())
  {
    crc = zng_adler32_z(crc, vertexes.data(), vertexes.size());
  }

  auto linedefs = io.ReadLevelLump<byte>(level.lumps.label, "LINEDEFS");
  if (!linedefs.empty())
  {
    crc = zng_adler32_z(crc, linedefs.data(), linedefs.size());
  }

  return crc;
}

void GetTree_GLBSP(Level &level, ExtractedGlBspLumps &data, GlBspFormat version)
{
  switch (version)
  {
  case GlBspFormat::None:
    // How did we get here?
    break;
  case GlBspFormat::V1:
    throw RuntimeException("[GetTree_GLBSP]: V1 format currently not supported.");
    GetVertexes0_GLBSP(level, data);
    GetSegs0_GLBSP(level, data);
    GetSubsectors0_GLBSP(level, data);
    GetNodes0_GLBSP(level, data);
    break;
  case GlBspFormat::V2:
    GetVertexes1_GLBSP(level, data);
    GetSegs0_GLBSP(level, data);
    GetSubsectors0_GLBSP(level, data);
    GetNodes0_GLBSP(level, data);
    break;
  case GlBspFormat::V3:
    GetVertexes1_GLBSP(level, data);
    GetSegs1_GLBSP<GlBspFormat::V3>(level, data);
    GetSubsectors1_GLBSP(level, data);
    GetNodes0_GLBSP(level, data);
    break;
  case GlBspFormat::V4:
    GetVertexes1_GLBSP(level, data);
    GetSegs2_GLBSP(level, data);
    GetSubsectors2_GLBSP(level, data);
    GetNodes1_GLBSP(level, data);
    break;
  case GlBspFormat::V5:
    GetVertexes1_GLBSP(level, data);
    GetSegs1_GLBSP<GlBspFormat::V5>(level, data);
    GetSubsectors1_GLBSP(level, data);
    GetNodes1_GLBSP(level, data);
    break;
  }
}

// Must be in simple ISO8601 format
// i.e. 1970-01-01 00:00:00.000
static std::string TimeString()
{
  using std::chrono::system_clock;
  using std::chrono::milliseconds;
  const auto now = system_clock::now();
  return std::format("{:%F %T}", floor<milliseconds>(now));
}

static void WriteMarker_GLBSP(WadIO &io, Level &level)
{
  std::string marker;
  uint32_t crc = CalcChecksum_GLBSP(io, level);
  auto name = io.LumpName(level.lumps.label);

  // why not string_view????
  // lemme tell you why, its because this function is cursed and string lifetimes are evil
  // the day that the C++ standard committee ceases existence in their mortal coil will be the day that mother earth will finally heal
  // the phrase "i have seen happier men at the gallows" comes to mind when thinking about how sad and miserable it is to program in C++-heavy C++
  const auto gl_name = io.GlBspHeaderName(level.lumps.label);

  io.StartWritingLump(gl_name);
  marker += std::format("LEVEL={}\n", name);
  marker += std::format("BUILDER={}\n", PROJECT_STRING);
  marker += std::format("CHECKSUM=0x{:08x}\n", crc);
  marker += std::format("TIME={}\n", TimeString());
  io.AddToLump(marker.c_str(), marker.size());
}

void PutTree_GLBSP(WadIO &io, Level &level, ExtractedGlBspLumps &data, GlBspFormat version)
{
  WriteMarker_GLBSP(io, level);

  switch (version)
  {
  case GlBspFormat::None:
    // How did we get here?
    break;
  case GlBspFormat::V1:
    PutVertices_GLBSP<GlBspFormat::V1>(io, data.vertexes0);
    PutSegs_GLBSP<GlBspFormat::V1>(io, data.segs0);
    PutSubsectors_GLBSP<GlBspFormat::V1>(io, data.subsectors0);
    PutNodes_GLBSP<GlBspFormat::V1>(io, data.nodes0);
    break;
  case GlBspFormat::V2:
    PutVertices_GLBSP<GlBspFormat::V2, "gNd2">(io, data.vertexes1);
    PutSegs_GLBSP<GlBspFormat::V2>(io, data.segs0);
    PutSubsectors_GLBSP<GlBspFormat::V2>(io, data.subsectors0);
    PutNodes_GLBSP<GlBspFormat::V2>(io, data.nodes0);
    break;
  case GlBspFormat::V3:
    PutVertices_GLBSP<GlBspFormat::V3, "gNd2">(io, data.vertexes1);
    PutSegs_GLBSP<GlBspFormat::V3, "gNd3">(io, data.segs1);
    PutSubsectors_GLBSP<GlBspFormat::V3, "gNd3">(io, data.subsectors1);
    PutNodes_GLBSP<GlBspFormat::V3>(io, data.nodes0);
    break;
  case GlBspFormat::V4:
    PutVertices_GLBSP<GlBspFormat::V4, "gNd4">(io, data.vertexes1);
    PutSegs_GLBSP<GlBspFormat::V4>(io, data.segs2);
    PutSubsectors_GLBSP<GlBspFormat::V4>(io, data.subsectors2);
    PutNodes_GLBSP<GlBspFormat::V4>(io, data.nodes1);
    break;
  case GlBspFormat::V5:
    PutVertices_GLBSP<GlBspFormat::V5, "gNd5">(io, data.vertexes1);
    PutSegs_GLBSP<GlBspFormat::V5>(io, data.segs1);
    PutSubsectors_GLBSP<GlBspFormat::V5>(io, data.subsectors1);
    PutNodes_GLBSP<GlBspFormat::V5>(io, data.nodes1);
    break;
  }
}
