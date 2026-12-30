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

#include "surfaces.hpp"
#include "core.hpp"
#include "local.hpp"

static void CreateSurfacesFromSegment(Level &level, Subsector *leaf, Segment *seg)
{
  const auto L = seg->linedef;
  const auto side_back = L->left;
  const auto side_front = L->right;

  const auto *front = side_front->sector;
  const auto *back = side_back ? side_back->sector : nullptr;

  const auto *side = seg->side ? side_back : side_front;

  const auto start_x = seg->start->x;
  const auto start_y = seg->start->y;
  const auto end_x = seg->end->x;
  const auto end_y = seg->end->y;

  double top = front->height_ceil;
  double bottom = front->height_floor;

  if (back)
  {
    double bTop = back->height_ceil;
    double bBottom = back->height_floor;

    if (bTop == top && bBottom == bottom)
    {
      return;
    }

    // bottom seg
    if (bottom < bBottom)
    {
      if (side->tex_lower[0] != '-')
      {
        Surface B;

        auto &V = B.vertices;
        V.reserve(4);
        V[0].x = V[2].x = start_x;
        V[0].y = V[2].y = start_y;
        V[1].x = V[3].x = end_x;
        V[1].y = V[3].y = end_y;
        V[0].z = V[1].z = bottom;
        V[2].z = V[3].z = bBottom;

        B.plane.SetNormal(V[0], V[1], V[2], V[0]);
        B.kind = SurfaceKind::LowerSeg;
        B.kind_index = seg->index;
        B.leaf = leaf;
        B.seg = seg;

        level.surf_lower.push_back(B);
      }
      bottom = bBottom;
    }

    // top seg
    if (top > bTop)
    {
      const auto is_sky = front->visible_to_sky                       //
                          and back->visible_to_sky                    //
                          and front->height_ceil != back->height_ceil //
                          and side->tex_upper[0] == '-';

      if (side->tex_upper[0] != '-' || is_sky)
      {
        Surface T;

        auto &V = T.vertices;
        V.reserve(4);
        V[0].x = V[2].x = start_x;
        V[0].y = V[2].y = start_y;
        V[1].x = V[3].x = end_x;
        V[1].y = V[3].y = end_y;
        V[0].z = V[1].z = bTop;
        V[2].z = V[3].z = top;

        T.plane.SetNormal(V[0], V[1], V[2], V[0]);
        T.kind = SurfaceKind::UpperSeg;
        T.kind_index = seg->index;
        T.leaf = leaf;
        T.seg = seg;
        T.sky = is_sky;

        level.surf_upper.push_back(T);
      }

      top = bTop;
    }
  }

  // middle seg
  if (back == nullptr)
  {
    Surface M;
    auto &V = M.vertices;
    V.reserve(4);
    V[0].x = V[2].x = start_x;
    V[0].y = V[2].y = start_y;
    V[1].x = V[3].x = end_x;
    V[1].y = V[3].y = end_y;
    V[0].z = V[1].z = bottom;
    V[2].z = V[3].z = top;

    M.plane.SetNormal(V[0], V[1], V[2], V[0]);
    M.kind = SurfaceKind::MiddleSeg;
    M.kind_index = seg->index;
    M.leaf = leaf;
    M.seg = seg;

    level.surf_middle.push_back(M);
  }
}

static void CreateSurfacesFromLeaf(Level &level, Subsector *leaf)
{
  const auto sec = leaf->GetSector();
  const auto refs = leaf->seg_count;
  Segment *seg_p = nullptr;

  Surface C;
  auto normal_ceiling = Vector3(0, 0, 1);
  C.vertices.reserve(refs);
  seg_p = leaf->seg_list;
  for (auto &SV : C.vertices)
  {
    const auto &V = *seg_p->start;
    SV.x = V.x;
    SV.y = V.y;
    SV.z = sec->height_ceil;
    seg_p = seg_p->next;
  }
  C.plane.SetNormal(normal_ceiling, C.vertices[0]);
  C.kind = SurfaceKind::Ceiling;
  C.kind_index = leaf->index;

  Surface F;
  auto normal_floor = Vector3(0, 0, -1);
  F.vertices.reserve(refs);
  for (auto &SV : F.vertices)
  {
    const auto &V = *seg_p->start;
    SV.x = V.x;
    SV.y = V.y;
    SV.z = sec->height_floor;
    seg_p = seg_p->next;
  }
  F.plane.SetNormal(normal_floor, F.vertices[0]);
  F.kind = SurfaceKind::Floor;
  F.kind_index = leaf->index;

  level.surf_ceiling.push_back(C);
  level.surf_floor.push_back(F);

  for (Segment *S = leaf->seg_list; S != nullptr; S = S->next)
  {
    if (S->linedef) CreateSurfacesFromSegment(level, leaf, S);
  }
}

static void CreateSurfacesRecursive(Level &level, Node *node, size_t &node_cur_index)
{
  if (node == nullptr) return;

  CreateSurfacesRecursive(level, node->l.node, node_cur_index);
  CreateSurfacesRecursive(level, node->r.node, node_cur_index);

  if (node->r.subsec) CreateSurfacesFromLeaf(level, node->r.subsec);
  if (node->l.subsec) CreateSurfacesFromLeaf(level, node->l.subsec);
}

void CreateSurfaces(Level &level)
{
  auto mark = Benchmarker(__func__);
  size_t node_cur_index = 0;

  CreateSurfacesRecursive(level, level.root_node, node_cur_index);

  if (node_cur_index != level.nodes.size())
  {
    throw RuntimeException("[{}] miscounted ({} != {})", __func__, node_cur_index, level.nodes.size());
  }
}
