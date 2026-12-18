//------------------------------------------------------------------------------
//
//  ELFBSP
//
//------------------------------------------------------------------------------
//
//  Copyright 2026      Guilherme Miranda
//  Copyright 2002-2006 Marisa Heit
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

#include "core.hpp"
#include "local.hpp"
#include <algorithm>

static constexpr auto FAR_ENOUGH = 17179869184.0; // (4 << 32)

static int32_t PointOnSide(double point_x, double point_y, double x, double y, double dx, double dy)
{
  // For most cases, a simple dot product is enough.
  const double s_num = (y - point_y) * dx - (x - point_x) * dy;

  if (fabs(s_num) < FAR_ENOUGH)
  {
    // Either the point is very near the line, or the segment defining
    // the line is very short: Do a more expensive test to determine
    // just how far from the line the point is.

    double l = dx * dx + dy * dy;             // double l = sqrt(dx * dx + dy * dy);
    double dist = s_num * s_num / l;          // double dist = fabs(s_num)/l;
    if (dist < DIST_EPSILON * DIST_EPSILON) // if (dist < DIST_EPSILON)
    {
      return 0;
    }
  }
  return s_num > 0.0 ? -1 : 1;
}

size_t MarkLoop(const Level &level, Segment &firstseg, size_t poly_loop)
{
  Segment *seg = &firstseg;
  Sector *sec = firstseg.front;

  // already marked
  if (firstseg.poly_loop != NO_INDEX)
  {
    return poly_loop;
  }

  do
  {
    Segment &seg1 = *seg;

    seg1.poly_loop = poly_loop;

    // P(Printf("Mark seg %d (%d,%d)-(%d,%d)\n", seg, level.vertices[s1->v1].x, level.vertices[s1->v1].y,
    // level.vertices[s1->v2].x,
    //          level.vertices[s1->v2].y));

    Segment *bestseg = nullptr;
    Segment *tryseg = seg1.end->segs;
    auto bestang = Limits<double>::max();
    double ang1 = 360;

    while (tryseg != nullptr)
    {
      Segment &seg2 = *tryseg;

      if (seg2.front == sec)
      {
        double ang2 = seg2.subsec_angle + 180;
        double angdiff = ang2 - ang1;

        if (angdiff < bestang && angdiff > 0)
        {
          bestang = angdiff;
          bestseg = tryseg;
        }
      }
      tryseg = seg2->nextforvert;
    }

    seg = bestseg;
  } while (seg != nullptr && seg->poly_loop == NO_INDEX);

  return poly_loop + 1;
}

static void AddSegToBBox(MapBoundBox &bbox, const Segment &seg)
{
  // Note: not using M_AddToBox() here, because it is broken!
  auto s_x = FloatToShort(seg.start->x);
  auto e_x = FloatToShort(seg.end->x);
  auto s_y = FloatToShort(seg.start->y);
  auto e_y = FloatToShort(seg.end->y);

  bbox.minx = std::min(bbox.minx, s_x);
  bbox.minx = std::min(bbox.minx, e_x);
  bbox.miny = std::min(bbox.miny, s_y);
  bbox.miny = std::min(bbox.miny, e_y);

  bbox.maxx = std::max(bbox.maxx, s_x);
  bbox.maxx = std::max(bbox.maxx, e_x);
  bbox.maxy = std::max(bbox.maxy, s_y);
  bbox.maxy = std::max(bbox.maxy, e_y);
}

static bool GetPolyExtents(Level &level, int16_t poly_id, MapBoundBox &bbox)
{
  bbox.minx = bbox.miny = Limits<int16_t>::max();
  bbox.maxx = bbox.maxy = Limits<int16_t>::min();

  // Try to find a polyobj marked with a start line
  Segment *found_seg = nullptr;
  for (const auto &seg : level.segs)
  {
    if (seg->linedef->special == Polyobj_StartLine && seg->linedef->poly_id == poly_id)
    {
      found_seg = seg.get();
      break;
    }
  }

  if (found_seg)
  {
    const auto &vert = found_seg->start;
    auto count = level.segs.size();
    Vertex start;
    start.x = vert->x;
    start.y = vert->y;

    do
    {
      AddSegToBBox(bbox, *found_seg);
      vert = Segs[i].v2;
      i = Vertices[vert].segs;
    } while (--count && i != NO_INDEX && (Vertices[vert].x != start.x || Vertices[vert].y != start.y));

    return true;
  }

  // Try to find a polyobj marked with explicit lines
  found_seg = nullptr;

  for (const auto &S : level.segs)
  {
    if (S->linedef->special == Polyobj_ExplicitLine && S->linedef->poly_id == poly_id)
    {
      AddSegToBBox(bbox, *S);
      found_seg = S.get();
    }
  }
  return found_seg;
}

void FindPolyContainers(Level &level, std::span<const Mobj> &spots, std::span<const Mobj> &anchors)
{
  size_t loop = 1;

  for (const auto &spot : spots)
  {
    MapBoundBox bbox;

    if (GetPolyExtents(level, spot.polynum, bbox))
    {
      const Mobj *anchor = nullptr;

      // FIXME: should have some std function for this...
      for (const auto &A : anchors)
      {
        if (anchor->polynum == spot.polynum)
        {
          anchor = &A;
          break;
        }
      }

      if (anchor != nullptr)
      {
        const auto minx = ShortToFloat(bbox.minx);
        const auto maxx = ShortToFloat(bbox.maxx);
        const auto miny = ShortToFloat(bbox.miny);
        const auto maxy = ShortToFloat(bbox.maxy);

        Vertex mid;
        mid.x = minx + (maxx - minx) / 2;
        mid.y = miny + (maxy - miny) / 2;

        Vertex center;
        center.x = mid.x - anchor->x + spot.x;
        center.y = mid.y - anchor->y + spot.y;

        // Scan right for the seg closest to the polyobject's center after it
        // gets moved to its start spot.
        auto closestdist = Limits<double>::max();
        Segment *closestseg = nullptr;

        // P(printf("start %f,%f -- center %f, %f\n", spot.x, spot.y, center.x, center.y));

        for (const auto &seg : level.segs)
        {
          Vertex &v1 = *seg->start;
          Vertex &v2 = *seg->end;
          double dy = v2.y - v1.y;

          // Horizontal, so skip it
          if (dy == 0) continue;

          // Not crossed
          if ((v1.y < center.y && v2.y < center.y)     //
              || (v1.y > center.y && v2.y > center.y)) //
          {
            continue;
          }

          double dx = v2.x - v1.x;

          if (PointOnSide(center.x, center.y, v1.x, v1.y, dx, dy) <= 0)
          {
            double t = (center.y - v1.y) / dy;
            double sx = v1.x + (dx * t);
            double dist = sx - spot.x;

            if (dist < closestdist && dist >= 0)
            {
              closestdist = dist;
              closestseg = seg.get();
            }
          }
        }

        if (closestdist != Limits<double>::max())
        {
          loop = MarkLoop(level, closestseg, loop);
          // P(Printf("Found polyobj in sector %d (loop %d)\n", level.segs[closestseg]->, Segs[closestseg].loopnum));
        }
      }
    }
  }
}
