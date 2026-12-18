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

#include "node.hpp"
#include "core.hpp"
#include "local.hpp"

void BuilderBSP::ExtractLeafs()
{
  size_t s_index = 0;

  for (auto &subsec : this->subsecs)
  {
    const Segment *s = subsec->seg_list;
    const auto seg_count = subsec->seg_count;
    this->leafs.push_back(seg_count);

    if (HAS_BIT(config.debug, DEBUG_BSP))
    {
      PrintLine(Log::DEBUG, "[{}] Subsector[{}] leaf references: {}", __func__, subsec->index, seg_count);
    }

    for (size_t _ = 0; _ < seg_count; _++)
    {
      const Vertex *v = s->start;
      size_t v_index = v->index;
      this->leafs.push_back(v_index);

      if (s->linedef)
      {
        this->leafs.push_back(s_index);
        s_index++;
      }
      else
      {
        this->leafs.push_back(NO_INDEX);
      }

      s = s->next;

      if (HAS_BIT(config.debug, DEBUG_BSP))
      {
        PrintLine(Log::DEBUG, "[{}] Segment = {} Vertex = {}", __func__, s_index, v_index);
      }
    }
  }
}

//
// -AJA- Splits the given seg at the point (x,y).  The new seg is
//       returned.  The old seg is shortened (the original start
//       vertex is unchanged), whereas the new seg becomes the cut-off
//       tail (keeping the original end vertex).
//
//       If the seg has a partner, than that partner is also split.
//       NOTE WELL: the new piece of the partner seg is inserted into
//       the same list as the partner seg (and after it) -- thus ALL
//       segs (except the one we are currently splitting) must exist
//       on a singly-linked list somewhere.
//
Segment &BuilderBSP::SplitSeg(Segment &old_seg, double x, double y)
{
  if (HAS_BIT(config.debug, DEBUG_SPLIT))
  {
    if (old_seg.linedef)
    {
      PrintLine(Log::DEBUG, "[{}] Splitting Linedef {} ({}) at ({:1.1f},{:1.1f})", __func__, old_seg.linedef->index,
                old_seg.index, x, y);
    }
    else
    {
      PrintLine(Log::DEBUG, "[{}] Splitting Miniseg ({}) at ({:1.1f},{:1.1f})", __func__, old_seg.index, x, y);
    }
  }

  Vertex *new_vert = &this->NewVertex();

  new_vert->x = x;
  new_vert->y = y;

  new_vert->is_new = true;
  new_vert->is_used = true;

  this->num_new_vert++;
  Segment &new_seg = this->NewSeg();

  // copy seg info
  new_seg = old_seg;
  new_seg.next = nullptr;

  old_seg.end = new_vert;
  new_seg.start = new_vert;

  if (HAS_BIT(config.debug, DEBUG_SPLIT))
  {
    PrintLine(Log::DEBUG, "[{}] Splitting Vertex is {} at ({:1.1f},{:1.1f})", __func__, new_vert->index, new_vert->x,
              new_vert->y);
  }

  // handle partners

  if (old_seg.partner)
  {
    if (HAS_BIT(config.debug, DEBUG_SPLIT))
    {
      PrintLine(Log::DEBUG, "[{}] Splitting Partner ({})", __func__, old_seg.partner->index);
    }

    new_seg.partner = &this->NewSeg();

    // copy seg info
    // [ including the "next" field ]
    *new_seg.partner = *old_seg.partner;

    // IMPORTANT: keep partner relationship valid.
    new_seg.partner->partner = &new_seg;

    old_seg.partner->start = new_vert;
    new_seg.partner->end = new_vert;

    // link it into list
    old_seg.partner->next = new_seg.partner;
  }

  return new_seg;
}

Segment &BuilderBSP::CreateOneSeg(Linedef &line, Vertex *start, Vertex *end, const Sidedef &side, bool what_side)
{
  Segment &seg = this->NewSeg();

  // check for bad sidedef
  if (side.sector == nullptr)
  {
    PrintLine(Log::WARN, "[{}] Bad sidedef on linedef #{} (Z_CheckHeap error)", __func__, line.index);
    config.total_warnings++;
  }

  seg.start = start;
  seg.end = end;
  seg.linedef = &line;
  seg.side = what_side;
  seg.partner = nullptr;
  seg.front = side.sector;

  seg.index = NO_INDEX;

  return seg;
}

static void ListAddSeg(Segment *&list_ptr, Segment &seg)
{
  seg.next = list_ptr;
  list_ptr = &seg;
}

//
// Initially create all segs, one for each linedef.
//
Segment *BuilderBSP::CreateSegs()
{
  const auto mark = Benchmarker(__func__);
  Segment *list = nullptr;

  for (auto &L : this->level.linedefs)
  {
    Segment *left = nullptr;
    Segment *right = nullptr;

    // ignore zero-length lines
    if (HAS_BIT(L->effects, FX_ZeroLength))
    {
      continue;
    }

    if (L->right == nullptr)
    {
      PrintLine(Log::WARN, "[{}] Linedef #{} has no front sidedef!", __func__, L->index);
      config.total_warnings++;
    }
    else if (L->right != nullptr && HAS_NONE(L->effects, FX_DoNotRenderFront))
    {
      right = &this->CreateOneSeg(*L, L->start, L->end, *L->right, false);
      ListAddSeg(list, *right);
    }

    if (L->left == nullptr && HAS_BIT(L->effects, FX_TwoSided))
    {
      PrintLine(Log::WARN, "[{}] Linedef #{} is 2s but has no back sidedef", __func__, L->index);
      config.total_warnings++;
    }
    else if (L->left != nullptr && HAS_NONE(L->effects, FX_DoNotRenderBack))
    {
      left = &this->CreateOneSeg(*L, L->end, L->start, *L->left, true);
      ListAddSeg(list, *left);
    }

    // -AJA- Partner segs.  These always maintain a one-to-one
    //       correspondence, so if one of the gets split, the
    //       other one must be split too.
    if (right && left)
    {
      left->partner = right;
      right->partner = left;

      left->back = right->front;
      right->back = left->front;
    }
  }

  return list;
}

void BuilderBSP::ClearNewVertices()
{
  while (!this->vertices.empty() && this->vertices.back()->is_new)
  {
    this->vertices.pop_back();
  }

  this->num_old_vert = this->vertices.size();
  this->num_new_vert = 0;
}

void BuilderBSP::PrepareVertices()
{
  auto &V = this->level.vertices;

  const auto num_original_vert = V.size();
  while (!V.empty() && !V.back()->is_used)
  {
    V.pop_back();
  }
  const auto unused = num_original_vert - V.size();

  if (config.verbose && unused > 0)
  {
    PrintLine(Log::NORMAL, "[{}] Pruned {} unused vertices at end", __func__, unused);
  }

  this->num_old_vert = V.size();
}

[[nodiscard]]
size_t BuilderBSP::GetVertexBlock(double x, double y) const
{
  const auto block_x = static_cast<size_t>(x - this->level.minx) / BuilderBSP::VertexMap_GridSize;
  const auto block_y = static_cast<size_t>(y - this->level.miny) / BuilderBSP::VertexMap_GridSize;
  return block_x + block_y * vertex_map_columns;
}
