//------------------------------------------------------------------------------
//
//  ELFBSP
//
//------------------------------------------------------------------------------
//
// Copyright (c) 2027      Guilherme Miranda
// Copyright (c) 2017-2018 Magnus Norddahl
// Copyright (c) 2013-2014 Samuel Villarreal
//
// This software is provided 'as-is', without any express or implied
// warranty. In no event will the authors be held liable for any damages
// arising from the use of this software.
//
// Permission is granted to anyone to use this software for any purpose,
// including commercial applications, and to alter it and redistribute it
// freely, subject to the following restrictions:
//
//    1. The origin of this software must not be misrepresented; you must not
//    claim that you wrote the original software. If you use this software
//    in a product, an acknowledgment in the product documentation would be
//    appreciated but is not required.
//
//   2. Altered source versions must be plainly marked as such, and must not be
//   misrepresented as being the original software.
//
//    3. This notice may not be removed or altered from any source
//    distribution.
//

#include "core.hpp"
#include "local.hpp"

static void SetChildMeshBoundingBox(const Level &level, NodeChild &child)
{
  const auto bounds_2d = child.bounds;
  auto &bounds_3d = child.bounds_3d;

  if (child.node and not child.subsec)
  {
    bounds_3d.AddPoint(bounds_2d.maxx, bounds_2d.maxy, level.high);
    bounds_3d.AddPoint(bounds_2d.minx, bounds_2d.miny, level.low);
  }
  else if (child.subsec and not child.node)
  {
    const auto sub = child.subsec;
    const auto sec = sub->GetSector();
    const auto floor = sec->height_floor;
    const auto ceil = sec->height_ceil;

    for (Segment *S = sub->seg_list; S != nullptr; S = S->next)
    {
      const auto x = S->start->x;
      const auto y = S->start->y;
      bounds_3d.AddPoint(x, y, ceil);
      bounds_3d.AddPoint(x, y, floor);
    }
  }
  else
  {
    throw RuntimeException("Trying to set bounds in bad node child");
  }
}

static void SetNodeMeshBounds(const Level &level, Node *node)
{
  if (node == nullptr) return;

  SetNodeMeshBounds(level, node->r.node);
  SetNodeMeshBounds(level, node->l.node);

  SetChildMeshBoundingBox(level, node->r);
  SetChildMeshBoundingBox(level, node->l);
}

void PrepareTreeBounds(const Level &level)
{
  SetNodeMeshBounds(level, level.root_node);
}
