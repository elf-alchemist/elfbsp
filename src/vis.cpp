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

#include "vis.hpp"

#include "core.hpp"
#include "local.hpp"
#include "thread.hpp"

#include <algorithm>
#include <atomic>
#include <cmath>
#include <limits>
#include <mutex>
#include <span>
#include <utility>
#include <vector>

#ifdef _WIN32
  #include <windows.h>
#else
  #include <sys/resource.h>
  #include <unistd.h>
#endif

// VIS: generic 2D pairwise visibility engine

// Geometry primitives, surface AABBs, and radially sorted endpoint/portal sample lists

struct SightPoint
{
  double x = 0.0;
  double y = 0.0;
  // [fuji] slice into the touching-wall table for endpoint pre-checks
  uint32_t touchStart = 0;
  uint32_t touchCount = 0;
};

// Hold processed line segment 2D geometry checks.
// Bounds are computed once so the loop never calls min/max.
struct SightSegment
{
  double x1 = 0.0;
  double y1 = 0.0;
  double x2 = 0.0;
  double y2 = 0.0;
  double minX = 0.0;
  double maxX = 0.0;
  double minY = 0.0;
  double maxY = 0.0;
  // [fuji] true for non-degenerate solid walls used to prune rays
  bool solid = false;

  SightSegment(const SightPoint &a, const SightPoint &b)
      : x1(a.x), y1(a.y), x2(b.x), y2(b.y), minX(std::min(a.x, b.x)), maxX(std::max(a.x, b.x)), minY(std::min(a.y, b.y)),
        maxY(std::max(a.y, b.y))
  {
  }
};

// Ray endpoints for one surface, built once and reused for every pair it's in.
struct SurfacePoints
{
  std::vector<SightPoint> verts;      // Every unique line endpoint
  std::vector<SightPoint> firstVerts; // Unique first endpoints only
  std::vector<SightPoint> openMids;   // Midpoints of non-solid lines
  std::vector<SightPoint> openSplit;  // Points along non-solid lines, split into equal parts
  std::vector<SightPoint> allMids;    // Midpoints of every line
};

// Precalculated axis-aligned bounding box (AABB) information per surface.
struct SurfaceBBox
{
  double minX = std::numeric_limits<double>::max();
  double maxX = std::numeric_limits<double>::lowest();
  double minY = std::numeric_limits<double>::max();
  double maxY = std::numeric_limits<double>::lowest();
};

static void SortUnique(std::vector<SightPoint> &points)
{
  std::ranges::sort(points, [](const SightPoint &a, const SightPoint &b) { return a.x < b.x || (a.x == b.x && a.y < b.y); });

  const auto dup =
      std::ranges::unique(points, [](const SightPoint &a, const SightPoint &b) { return a.x == b.x && a.y == b.y; });
  points.erase(dup.begin(), points.end());
}

// Number of parts each open line is cut into. A split of N gives N - 1 points per open line,
// so a pair of open lines gets (N - 1) * (N - 1) portal rays.
static constexpr int32_t SPLIT_SMALL_MAP = 8; // Maps within the ray budget
static constexpr int32_t SPLIT_LARGE_MAP = 4; // Maps over the ray budget

// A surface with this many open lines or fewer sees the map through a narrow window, so the
// thin sight cones past its edges are easy to miss. It will always use the finer split, even with
// maps over the ray budget. Very few surfaces qualify, so the extra rays cost almost nothing.
static constexpr uint64_t NARROW_SURFACE_MAX_OPEN = 1;
static constexpr int32_t SPLIT_NARROW_SURFACE = 16; // Finer split used by qualifying surfaces

// Yardstick for the budget check. The extra portal rays per pair of open lines when going
// from a split of 4 to a split of 8.
// It is not the real extra cost of SPLIT_SMALL_MAP, it only decides the budget line.
static constexpr uint64_t BUDGET_RAYS_PER_PAIR = 8;

// Default budget is 50,000,000, balancing accuracy on small-medium dense maps
// without wasting CPU time on large, open maps.
static constexpr uint64_t OPEN_SPLIT_RAY_BUDGET = 50000000;

// Extracts and groups unique locations (corners, open portals, etc.) once per surface
// to shift allocation and deduplication out of the inner loops.
static SurfacePoints BuildSurfacePoints(std::span<const SightSegment> lines, int32_t split)
{
  SurfacePoints points;

  for (const auto &line : lines)
  {
    points.verts.push_back({.x = line.x1, .y = line.y1});
    points.verts.push_back({.x = line.x2, .y = line.y2});
    points.firstVerts.push_back({.x = line.x1, .y = line.y1});

    const SightPoint mid = {.x = (line.x1 + line.x2) * 0.5, .y = (line.y1 + line.y2) * 0.5};
    points.allMids.push_back(mid);

    if (!line.solid)
    {
      points.openMids.push_back(mid);

      for (int32_t k = 1; k < split; ++k)
      {
        const double t = static_cast<double>(k) / static_cast<double>(split);
        points.openSplit.push_back({.x = line.x1 + (line.x2 - line.x1) * t, .y = line.y1 + (line.y2 - line.y1) * t});
      }
    }
  }

  SortUnique(points.verts);
  SortUnique(points.firstVerts);
  SortUnique(points.openMids);
  SortUnique(points.openSplit);
  SortUnique(points.allMids);

  // The ray loops only ask whether any ray is clear, so the order of the points never
  // changes the result. Ordering them by angle around the surface's center puts neighboring
  // rays in similar directions, so the same wall usually stops several rays in a row.
  if (!points.verts.empty())
  {
    double cx = 0.0;
    double cy = 0.0;
    for (const auto &v : points.verts)
    {
      cx += v.x;
      cy += v.y;
    }
    cx /= static_cast<double>(points.verts.size());
    cy /= static_cast<double>(points.verts.size());

    const auto byAngle = [cx, cy](const SightPoint &a, const SightPoint &b)
    { return std::atan2(a.y - cy, a.x - cx) < std::atan2(b.y - cy, b.x - cx); };

    std::ranges::sort(points.verts, byAngle);
    std::ranges::sort(points.firstVerts, byAngle);
    std::ranges::sort(points.openMids, byAngle);
    std::ranges::sort(points.openSplit, byAngle);
    std::ranges::sort(points.allMids, byAngle);
  }

  return points;
}

// Uniform CSR blocker grid (128-unit cells, 1.0 padding) and per-thread ray scratch space

// Uniform grid of solid blockers in CSR form. One flat array instead of a vector per cell.
struct BlockerGrid
{
  double originX = 0.0;
  double originY = 0.0;
  double cellSize = 128.0;
  ptrdiff_t cols = 0;
  ptrdiff_t rows = 0;
  // [fuji] CSR offsets (cols * rows + 1) into flat blocker index array
  std::vector<uint32_t> cellStart;
  std::vector<uint32_t> items;
};

struct GridParams
{
  double originX = 0.0;
  double originY = 0.0;
  size_t cols = 0;
  size_t rows = 0;
  double cellSize = 128.0;
  double padding = 1.0;
};

// Per-thread space for the ray walk. A blocker that spans several cells
// would otherwise be tested once per cell; the stamp makes it once per ray.
// Cache-line alignment prevents false sharing between worker threads updating these counters.
struct alignas(std::hardware_destructive_interference_size) RayWalkSpace
{
  static constexpr int32_t RING_SIZE = 8;

  std::vector<uint32_t> seen; // Stamp of the last ray that tested each blocker
  uint32_t stamp = 0;

  // The blockers that most recently stopped a ray, newest first. Consecutive rays
  // tend to be stopped by the same few walls, so testing these before the grid walk
  // resolves most blocked rays without walking the grid at all.
  uint32_t ring[RING_SIZE] = {};
  int32_t ringCount = 0;

  // Per-thread analysis counters summed once all worker threads finish.
  uint64_t rayCasts = 0;
  uint64_t cellSteps = 0;
  std::vector<uint64_t> surfaceRays;

  RayWalkSpace(size_t blockerCount, size_t surfaceCount) : seen(blockerCount, 0), surfaceRays(surfaceCount, 0)
  {
  }

  uint32_t Next()
  {
    if (++stamp == 0)
    {
      std::ranges::fill(seen, 0);
      stamp = 1;
    }
    return stamp;
  }

  void Promote(int32_t i)
  {
    const uint32_t id = ring[i];
    for (int32_t j = i; j > 0; --j)
    {
      ring[j] = ring[j - 1];
    }
    ring[0] = id;
  }

  void Push(uint32_t id)
  {
    const int32_t n = (ringCount < RING_SIZE) ? ringCount + 1 : RING_SIZE;
    for (int32_t j = n - 1; j > 0; --j)
    {
      ring[j] = ring[j - 1];
    }
    ring[0] = id;
    ringCount = n;
  }
};

static inline size_t GetCellIndex(double v, double origin, size_t limit, double cellSize)
{
  const double c = std::floor((v - origin) / cellSize);
  return static_cast<size_t>(std::clamp(c, 0.0, static_cast<double>(limit)));
}

static BlockerGrid BuildBlockerGrid(std::span<const SightSegment> blockers, const GridParams &params)
{
  BlockerGrid grid;
  grid.originX = params.originX;
  grid.originY = params.originY;
  grid.cellSize = params.cellSize;
  grid.cols = static_cast<ptrdiff_t>(params.cols);
  grid.rows = static_cast<ptrdiff_t>(params.rows);
  grid.cellStart.assign(params.cols * params.rows + 1, 0);

  const auto forEachCell = [&](const SightSegment &s, auto &&fn)
  {
    const size_t x0 = GetCellIndex(s.minX - params.padding, params.originX, params.cols - 1, params.cellSize);
    const size_t x1 = GetCellIndex(s.maxX + params.padding, params.originX, params.cols - 1, params.cellSize);
    const size_t y0 = GetCellIndex(s.minY - params.padding, params.originY, params.rows - 1, params.cellSize);
    const size_t y1 = GetCellIndex(s.maxY + params.padding, params.originY, params.rows - 1, params.cellSize);

    for (size_t y = y0; y <= y1; ++y)
    {
      for (size_t x = x0; x <= x1; ++x)
      {
        fn(y * params.cols + x);
      }
    }
  };

  for (const auto &b : blockers)
  {
    forEachCell(b, [&](size_t cell) { grid.cellStart[cell + 1]++; });
  }

  for (size_t i = 0; i < params.cols * params.rows; ++i)
  {
    grid.cellStart[i + 1] += grid.cellStart[i];
  }

  grid.items.resize(grid.cellStart.back());
  std::vector<uint32_t> fillPos(grid.cellStart.begin(), grid.cellStart.end() - 1);

  for (size_t i = 0; i < blockers.size(); ++i)
  {
    forEachCell(blockers[i], [&](size_t cell) { grid.items[fillPos[cell]++] = static_cast<uint32_t>(i); });
  }

  return grid;
}

// 2D segment intersection, DDA grid traversal, recent-blocker ring cache, and shadow-box culling

static inline double SegmentSide(const SightSegment &seg, double cx, double cy)
{
  return (seg.x2 - seg.x1) * (cy - seg.y1) - (seg.y2 - seg.y1) * (cx - seg.x1);
}

static inline bool IsPointOnSegment(const SightSegment &seg, double cx, double cy)
{
  if (cx < seg.minX - DIST_EPSILON || cx > seg.maxX + DIST_EPSILON) return false;
  if (cy < seg.minY - DIST_EPSILON || cy > seg.maxY + DIST_EPSILON) return false;

  return std::abs(SegmentSide(seg, cx, cy)) < DIST_EPSILON;
}

// How far from a line a point has to be before it counts as clearly on one side of it.
static constexpr double SIDE_MARGIN = 1e-3;

// The shadow shortcut uses twice that margin, so rounding can never make it accept a ray
// that TrueSegmentsIntersect would not call blocked. Keep it derived from SIDE_MARGIN.
static constexpr double SHADOW_MARGIN = SIDE_MARGIN * 2.0;

static inline bool TrueSegmentsIntersect(const SightSegment &s1, const SightSegment &s2)
{
  const double d1 = SegmentSide(s2, s1.x1, s1.y1);
  const double d2 = SegmentSide(s2, s1.x2, s1.y2);
  const double d3 = SegmentSide(s1, s2.x1, s2.y1);
  const double d4 = SegmentSide(s1, s2.x2, s2.y2);

  if (((d1 > SIDE_MARGIN && d2 < -SIDE_MARGIN) || (d1 < -SIDE_MARGIN && d2 > SIDE_MARGIN))
      && ((d3 > SIDE_MARGIN && d4 < -SIDE_MARGIN) || (d3 < -SIDE_MARGIN && d4 > SIDE_MARGIN)))
  {
    return true;
  }

  // Each check below can only succeed when its cross product (d1..d4) is smaller than
  // DIST_EPSILON. If none of them are, all four calls would fail, so skip them.
  const bool s1Outside = (std::abs(d1) >= DIST_EPSILON) && (std::abs(d2) >= DIST_EPSILON);
  const bool s2Outside = (std::abs(d3) >= DIST_EPSILON) && (std::abs(d4) >= DIST_EPSILON);

  if (s1Outside && s2Outside)
  {
    return false;
  }

  if (IsPointOnSegment(s2, s1.x1, s1.y1)) return true;
  if (IsPointOnSegment(s2, s1.x2, s1.y2)) return true;
  if (IsPointOnSegment(s1, s2.x1, s2.y1)) return true;
  if (IsPointOnSegment(s1, s2.x2, s2.y2)) return true;

  return false;
}

// Does this solid wall stop this ray? Shared by the grid walk, the ring, and the
// endpoint pre-check so all three always agree.
static inline bool SolidBlocksRay(const SightSegment &ray, const SightSegment &blocker)
{
  if (blocker.maxX < ray.minX || blocker.minX > ray.maxX || blocker.maxY < ray.minY || blocker.minY > ray.maxY)
  {
    return false;
  }

  // [fuji] ignore walls sharing the exact ray start vertex
  if ((std::abs(ray.x1 - blocker.x1) < DIST_EPSILON && std::abs(ray.y1 - blocker.y1) < DIST_EPSILON)
      || (std::abs(ray.x1 - blocker.x2) < DIST_EPSILON && std::abs(ray.y1 - blocker.y2) < DIST_EPSILON))
  {
    return false;
  }

  return TrueSegmentsIntersect(ray, blocker);
}

// Walks only the grid cells the ray passes through via DDA, so each ray is tested
// against nearby blockers instead of a gathered list.
static bool IsRayBlocked(const SightSegment &ray, std::span<const SightSegment> blockers, const BlockerGrid &grid,
                         RayWalkSpace &scratch, double maxRayLengthSq)
{
  const double dx = ray.x2 - ray.x1;
  const double dy = ray.y2 - ray.y1;

  if ((dx * dx) + (dy * dy) > maxRayLengthSq) return true;

  const auto blocks = [&ray](const SightSegment &blocker) -> bool { return SolidBlocksRay(ray, blocker); };

  // [fuji] check recent-blocker ring first before walking grid cells
  for (int32_t i = 0; i < scratch.ringCount; ++i)
  {
    if (blocks(blockers[scratch.ring[i]]))
    {
      scratch.Promote(i);
      return true;
    }
  }

  const double inv = 1.0 / grid.cellSize;
  const double fx = (ray.x1 - grid.originX) * inv;
  const double fy = (ray.y1 - grid.originY) * inv;

  const auto clampCell = [](double v, ptrdiff_t limit) -> ptrdiff_t
  { return static_cast<ptrdiff_t>(std::clamp(std::floor(v), 0.0, static_cast<double>(limit))); };

  ptrdiff_t cx = clampCell(fx, grid.cols - 1);
  ptrdiff_t cy = clampCell(fy, grid.rows - 1);
  const ptrdiff_t endCx = clampCell((ray.x2 - grid.originX) * inv, grid.cols - 1);
  const ptrdiff_t endCy = clampCell((ray.y2 - grid.originY) * inv, grid.rows - 1);

  const ptrdiff_t stepX = (dx > 0) - (dx < 0);
  const ptrdiff_t stepY = (dy > 0) - (dy < 0);

  constexpr double kInf = std::numeric_limits<double>::infinity();

  double tMaxX = kInf;
  double tDeltaX = kInf;
  double tMaxY = kInf;
  double tDeltaY = kInf;

  if (stepX != 0)
  {
    const auto border = static_cast<double>(stepX > 0 ? cx + 1 : cx);
    tMaxX = (border - fx) * grid.cellSize / dx;
    tDeltaX = grid.cellSize / std::abs(dx);
  }
  if (stepY != 0)
  {
    const auto border = static_cast<double>(stepY > 0 ? cy + 1 : cy);
    tMaxY = (border - fy) * grid.cellSize / dy;
    tDeltaY = grid.cellSize / std::abs(dy);
  }

  // Walk exactly this many steps. Counting steps stops even if rounding picks a neighboring cell at a corner.
  ptrdiff_t remaining = std::abs(endCx - cx) + std::abs(endCy - cy);
  const uint32_t stamp = scratch.Next();

  for (;;)
  {
    ++scratch.cellSteps;

    const auto cell = static_cast<size_t>(cy * grid.cols + cx);

    for (uint32_t k = grid.cellStart[cell]; k < grid.cellStart[cell + 1]; ++k)
    {
      const uint32_t idx = grid.items[k];
      if (scratch.seen[idx] == stamp) continue;
      scratch.seen[idx] = stamp;

      if (blocks(blockers[idx]))
      {
        scratch.Push(idx);
        return true;
      }
    }

    if (remaining-- == 0) break;

    bool stepInX = false;
    if (cx == endCx) stepInX = false;
    else if (cy == endCy)
      stepInX = true;
    else
      stepInX = tMaxX < tMaxY;

    if (stepInX)
    {
      cx += stepX;
      tMaxX += tDeltaX;
    }
    else
    {
      cy += stepY;
      tMaxY += tDeltaY;
    }
  }

  return false;
}

// Returns 1 when every corner of the box is clearly on the positive side of the wall,
// -1 when every corner is clearly on the negative side, and 0 otherwise.
static inline int32_t BoxSideOfWall(const SightSegment &wall, const SurfaceBBox &box)
{
  const double s0 = SegmentSide(wall, box.minX, box.minY);
  const double s1 = SegmentSide(wall, box.maxX, box.minY);
  const double s2 = SegmentSide(wall, box.minX, box.maxY);
  const double s3 = SegmentSide(wall, box.maxX, box.maxY);

  if (s0 > SHADOW_MARGIN && s1 > SHADOW_MARGIN && s2 > SHADOW_MARGIN && s3 > SHADOW_MARGIN)
  {
    return 1;
  }

  if (s0 < -SHADOW_MARGIN && s1 < -SHADOW_MARGIN && s2 < -SHADOW_MARGIN && s3 < -SHADOW_MARGIN)
  {
    return -1;
  }

  return 0;
}

// Does this one solid wall stop every ray from 'from' to anywhere inside the box?
// The side-of-ray test is linear across the box, so its extrema are at the four corners.
// If the wall crosses the rays to all four corners, it crosses the rays to every point inside.
static inline bool WallShadowsBox(const SightSegment &wall, int32_t boxSide, const SightPoint &from, const SurfaceBBox &box)
{
  if (boxSide == 0)
  {
    return false;
  }

  if ((std::abs(from.x - wall.x1) < DIST_EPSILON && std::abs(from.y - wall.y1) < DIST_EPSILON)
      || (std::abs(from.x - wall.x2) < DIST_EPSILON && std::abs(from.y - wall.y2) < DIST_EPSILON))
  {
    return false;
  }

  const double d1 = SegmentSide(wall, from.x, from.y);
  if (boxSide > 0 ? !(d1 < -SHADOW_MARGIN) : !(d1 > SHADOW_MARGIN))
  {
    return false;
  }

  const double cornerX[4] = {box.minX, box.maxX, box.minX, box.maxX};
  const double cornerY[4] = {box.minY, box.minY, box.maxY, box.maxY};
  const double u1x = wall.x1 - from.x;
  const double u1y = wall.y1 - from.y;
  const double u2x = wall.x2 - from.x;
  const double u2y = wall.y2 - from.y;

  bool posNeg = true;
  bool negPos = true;

  for (int32_t j = 0; j < 4; ++j)
  {
    const double cx = cornerX[j] - from.x;
    const double cy = cornerY[j] - from.y;
    const double d3 = cx * u1y - cy * u1x;
    const double d4 = cx * u2y - cy * u2x;

    posNeg = posNeg && (d3 > SHADOW_MARGIN && d4 < -SHADOW_MARGIN);
    negPos = negPos && (d3 < -SHADOW_MARGIN && d4 > SHADOW_MARGIN);
  }

  return posNeg || negPos;
}

struct VisibilityContext
{
  std::span<const SightSegment> blockers;
  const BlockerGrid &grid;
  std::span<const uint32_t> touchWalls;
  double maxRayLengthSq = 0.0;
  bool vertexRays = false;
};

// Tests candidate rays between surface A and surface B. Returns true if any ray is clear.
static bool DoVisibilityTest(const SurfacePoints &A, const SurfacePoints &B, const SurfaceBBox &boxB,
                             const VisibilityContext &ctx, RayWalkSpace &scratch)
{
  // Every point of B lies inside its bounding box. When the wall that blocked the most
  // recent ray also shadows that whole box from a start point, all rays from that point
  // are skipped.
  uint32_t shadowWall = NO_INDEX_INT32;
  int32_t shadowSide = 0;

  const auto shadowed = [&](const SightPoint &from) -> bool
  {
    if (scratch.ringCount == 0) return false;

    const uint32_t id = scratch.ring[0];
    if (id != shadowWall)
    {
      shadowWall = id;
      shadowSide = BoxSideOfWall(ctx.blockers[id], boxB);
    }
    return WallShadowsBox(ctx.blockers[id], shadowSide, from, boxB);
  };

  const auto clear = [&](const SightPoint &from, const SightPoint &to) -> bool
  {
    ++scratch.rayCasts;

    const SightSegment ray(from, to);

    // [fuji] test walls touching the endpoint before walking the grid
    for (uint32_t k = 0; k < to.touchCount; ++k)
    {
      if (SolidBlocksRay(ray, ctx.blockers[ctx.touchWalls[to.touchStart + k]]))
      {
        return false;
      }
    }

    return !IsRayBlocked(ray, ctx.blockers, ctx.grid, scratch, ctx.maxRayLengthSq);
  };

  // Portal split points first: visible pairs usually exit early and narrow windows are not missed.
  for (const auto &a : A.openSplit)
  {
    if (shadowed(a)) continue;

    for (const auto &b : B.openSplit)
    {
      if (clear(a, b)) return true;
    }
  }

  // Split point to corner (maps within ray budget): catches narrow windows near wall corners.
  if (ctx.vertexRays)
  {
    for (const auto &a : A.openSplit)
    {
      if (shadowed(a)) continue;

      for (const auto &b : B.verts)
      {
        if (clear(a, b)) return true;
      }
    }

    for (const auto &a : A.verts)
    {
      if (shadowed(a)) continue;

      for (const auto &b : B.openSplit)
      {
        if (clear(a, b)) return true;
      }
    }
  }

  // Portal midpoint to first endpoint of each line in B.
  for (const auto &a : A.openMids)
  {
    if (shadowed(a)) continue;

    for (const auto &b : B.firstVerts)
    {
      if (clear(a, b)) return true;
    }
  }

  // First endpoint in A to any midpoint in B (including solid midpoints, since rays from a shared
  // corner along a solid wall are not blocked by that wall).
  for (const auto &a : A.firstVerts)
  {
    if (shadowed(a)) continue;

    for (const auto &b : B.allMids)
    {
      if (clear(a, b)) return true;
    }
  }

  // Corner to corner.
  for (const auto &a : A.verts)
  {
    if (shadowed(a)) continue;

    for (const auto &b : B.verts)
    {
      if (clear(a, b)) return true;
    }
  }

  return false;
}

static inline bool CheckGapTooWide(const SurfaceBBox &boxA, const SurfaceBBox &boxB, double maxMapSpanSq)
{
  const double gapX = std::max({0.0, boxB.minX - boxA.maxX, boxA.minX - boxB.maxX});
  const double gapY = std::max({0.0, boxB.minY - boxA.maxY, boxA.minY - boxB.maxY});
  return (gapX * gapX) + (gapY * gapY) > maxMapSpanSq;
}

static inline void RecordTouchingWalls(std::span<SightPoint> list, std::span<const SightSegment> solidBlockers,
                                       const BlockerGrid &grid, std::vector<uint32_t> &touchWalls, const GridParams &params)
{
  for (auto &point : list)
  {
    const size_t cx = GetCellIndex(point.x, params.originX, params.cols - 1, params.cellSize);
    const size_t cy = GetCellIndex(point.y, params.originY, params.rows - 1, params.cellSize);
    const size_t cell = cy * params.cols + cx;

    point.touchStart = static_cast<uint32_t>(touchWalls.size());
    for (uint32_t k = grid.cellStart[cell]; k < grid.cellStart[cell + 1]; ++k)
    {
      const SightSegment &wall = solidBlockers[grid.items[k]];
      if (IsPointOnSegment(wall, point.x, point.y))
      {
        touchWalls.push_back(grid.items[k]);
      }
    }
    point.touchCount = static_cast<uint32_t>(touchWalls.size()) - point.touchStart;
  }
}

// Connected-component island grouping and Tarjan block-cut tree for cut-point pruning

static std::vector<size_t> GroupSurfaces(size_t surfaceCount, std::span<const VisPortal> portals)
{
  std::vector<size_t> parent(surfaceCount);
  for (size_t i = 0; i < surfaceCount; ++i)
  {
    parent[i] = i;
  }

  const auto findRoot = [&](size_t x) -> size_t
  {
    while (parent[x] != x)
    {
      parent[x] = parent[parent[x]];
      x = parent[x];
    }
    return x;
  };

  for (const auto &portal : portals)
  {
    if (portal.blocks_group || portal.front >= surfaceCount || portal.back >= surfaceCount || portal.front == portal.back)
    {
      continue;
    }

    size_t rootA = findRoot(portal.front);
    size_t rootB = findRoot(portal.back);
    if (rootA == rootB) continue;

    // [fuji] merge higher root into lower root to keep canonical island ids
    if (rootA > rootB)
    {
      std::swap(rootA, rootB);
    }
    parent[rootB] = rootA;
  }

  for (size_t i = 0; i < surfaceCount; ++i)
  {
    parent[i] = findRoot(i);
  }

  return parent;
}

static void DebugGroups(std::span<const size_t> groupOf, std::string_view label)
{
  std::vector<size_t> counts(groupOf.size(), 0);
  for (const size_t group : groupOf)
  {
    if (group < counts.size())
    {
      counts[group]++;
    }
  }

  for (size_t group = 0; group < counts.size(); ++group)
  {
    if (counts[group] > 0)
    {
      PrintLine(Log::DEBUG, "[{}] Group {}  Surfaces {}", label, group, counts[group]);
    }
  }
}

// A sight line can only move from one surface into the next across an open portal. If removing
// surface S splits the graph, S is a cut point and every sight line between the two sides must
// pass through S. When A cannot see S, A cannot see anything past S either (ZokumBSP graph idea).
// Stored as a block-cut tree so the cut points between two surfaces are found by a short walk.
struct CutPoints
{
  std::vector<uint8_t> isCut;
  std::vector<size_t> cutList;
  // [fuji] tree parent: indices below surfaceCount are surfaces, indices above are biconnected blocks
  std::vector<uint32_t> cutParent;
  std::vector<uint32_t> cutDepth;
  std::vector<uint32_t> cutMap;
};

static CutPoints FindCutPoints(const std::vector<std::vector<uint32_t>> &neighbors, size_t surfaceCount)
{
  CutPoints cuts;
  cuts.isCut.assign(surfaceCount, 0);
  cuts.cutParent.assign(surfaceCount, NO_INDEX_INT32);
  cuts.cutMap.assign(surfaceCount, NO_INDEX_INT32);

  std::vector<uint32_t> order(surfaceCount, 0);
  std::vector<uint32_t> lowest(surfaceCount, 0);
  std::vector<uint32_t> nextEdge(surfaceCount, 0);
  std::vector<uint32_t> blockCount(surfaceCount, 0);
  std::vector<uint32_t> surfaceStack;
  // [fuji] explicit stack avoids deep recursion on long chains of surfaces
  std::vector<uint32_t> callStack;

  uint32_t clock = 0;
  uint32_t parts = 0;

  for (size_t first = 0; first < surfaceCount; ++first)
  {
    if (order[first] != 0) continue;

    order[first] = lowest[first] = ++clock;
    cuts.cutMap[first] = parts;
    surfaceStack.push_back(static_cast<uint32_t>(first));
    callStack.push_back(static_cast<uint32_t>(first));

    while (!callStack.empty())
    {
      const uint32_t current = callStack.back();

      if (static_cast<size_t>(nextEdge[current]) < neighbors[current].size())
      {
        const uint32_t neighbor = neighbors[current][nextEdge[current]++];

        if (order[neighbor] == 0)
        {
          order[neighbor] = lowest[neighbor] = ++clock;
          cuts.cutMap[neighbor] = parts;
          surfaceStack.push_back(neighbor);
          callStack.push_back(neighbor);
        }
        else
        {
          lowest[current] = std::min(lowest[current], order[neighbor]);
        }
        continue;
      }

      callStack.pop_back();
      if (callStack.empty()) break;

      const uint32_t above = callStack.back();
      lowest[above] = std::min(lowest[above], lowest[current]);

      if (lowest[current] >= order[above])
      {
        const auto block = static_cast<uint32_t>(cuts.cutParent.size());
        cuts.cutParent.push_back(above);
        blockCount[above]++;

        uint32_t member = 0;
        do
        {
          member = surfaceStack.back();
          surfaceStack.pop_back();
          cuts.cutParent[member] = block;
          blockCount[member]++;
        } while (member != current);
      }
    }

    surfaceStack.clear();
    ++parts;
  }

  for (size_t s = 0; s < surfaceCount; ++s)
  {
    if (blockCount[s] >= 2)
    {
      cuts.isCut[s] = 1;
      cuts.cutList.push_back(s);
    }
  }

  const size_t numNodes = cuts.cutParent.size();
  cuts.cutDepth.assign(numNodes, NO_INDEX_INT32);

  std::vector<uint32_t> chain;
  for (size_t node = 0; node < numNodes; ++node)
  {
    if (cuts.cutDepth[node] != NO_INDEX_INT32) continue;

    chain.clear();
    auto ancestor = static_cast<uint32_t>(node);
    while (ancestor != NO_INDEX_INT32 && cuts.cutDepth[ancestor] == NO_INDEX_INT32)
    {
      chain.push_back(ancestor);
      ancestor = cuts.cutParent[ancestor];
    }

    uint32_t nodeDepth = (ancestor == NO_INDEX_INT32) ? 0 : cuts.cutDepth[ancestor] + 1;
    for (size_t step = chain.size(); step-- > 0;)
    {
      cuts.cutDepth[chain[step]] = nodeDepth++;
    }
  }

  return cuts;
}

// Every pair involving a cut point, grouped by graph distance from the cut point so nearer pairs
// are solved first and farther pairs can infer blindness from them.
static std::vector<std::vector<std::pair<uint32_t, uint32_t>>>
BuildCutLevels(const CutPoints &cuts, const std::vector<std::vector<uint32_t>> &neighbors, size_t surfaceCount,
               std::span<const size_t> activeSurfaces)
{
  std::vector<uint8_t> isActive(surfaceCount, 0);
  for (const size_t surface : activeSurfaces)
  {
    isActive[surface] = 1;
  }

  std::vector<std::vector<std::pair<uint32_t, uint32_t>>> levels;
  std::vector<int32_t> dist(surfaceCount);
  std::vector<uint32_t> queue;

  for (const size_t cutSurface : cuts.cutList)
  {
    if (!isActive[cutSurface]) continue;

    std::ranges::fill(dist, -1);
    dist[cutSurface] = 0;
    queue.assign(1, static_cast<uint32_t>(cutSurface));
    for (size_t head = 0; head < queue.size(); ++head)
    {
      for (const uint32_t v : neighbors[queue[head]])
      {
        if (dist[v] < 0)
        {
          dist[v] = dist[queue[head]] + 1;
          queue.push_back(v);
        }
      }
    }

    for (const uint32_t other : queue)
    {
      if (other == cutSurface || !isActive[other]) continue;
      if (cuts.isCut[other] && other < cutSurface) continue;

      const auto distance = static_cast<size_t>(dist[other]);
      if (levels.size() <= distance) levels.resize(distance + 1);
      levels[distance].emplace_back(static_cast<uint32_t>(std::max<size_t>(other, cutSurface)),
                                    static_cast<uint32_t>(std::min<size_t>(other, cutSurface)));
    }
  }

  return levels;
}

// Packed (view * N + target) and row-aligned (view * ((N + 7) / 8) + (target >> 3)) bit helpers, plus PVS inversion

struct VisMatrix
{
  std::vector<uint8_t> data;
  size_t surfaceCount = 0;
  size_t rowBytes = 0;
  VisMatrixLayout layout = VisMatrixLayout::PackedBlind;

  VisMatrix(size_t count, VisMatrixLayout matrixLayout) : surfaceCount(count), layout(matrixLayout)
  {
    if (layout == VisMatrixLayout::RowAlignedVisible)
    {
      rowBytes = (surfaceCount + 7) / 8;
      data.assign(rowBytes * surfaceCount, 0);
    }
    else
    {
      data.assign((surfaceCount * surfaceCount + 7) / 8, 0);
    }
  }

  [[nodiscard]] std::pair<size_t, uint8_t> Locate(size_t row, size_t col) const
  {
    if (layout == VisMatrixLayout::RowAlignedVisible)
    {
      return {row * rowBytes + (col >> 3), static_cast<uint8_t>(1uz << (col & 7uz))};
    }

    const size_t bit = row * surfaceCount + col;
    return {bit >> 3, static_cast<uint8_t>(1uz << (bit & 7uz))};
  }

  void SetPairBlind(size_t view, size_t target)
  {
    const auto [idx1, mask1] = Locate(view, target);
    const auto [idx2, mask2] = Locate(target, view);
    data[idx1] |= mask1;
    data[idx2] |= mask2;
  }

  void SetPairBlindAtomic(size_t view, size_t target)
  {
    const auto [idx1, mask1] = Locate(view, target);
    const auto [idx2, mask2] = Locate(target, view);
    std::atomic_ref<uint8_t>(data[idx1]).fetch_or(mask1, std::memory_order_relaxed);
    std::atomic_ref<uint8_t>(data[idx2]).fetch_or(mask2, std::memory_order_relaxed);
  }

  [[nodiscard]] bool IsBlindInSnapshot(std::span<const uint8_t> snap, size_t view, size_t target) const
  {
    const auto [idx, mask] = Locate(view, target);
    return (snap[idx] & mask) != 0;
  }

  // [fuji] flip internal blind bits to visible bits for GL_PVS and zero trailing row pad bits
  void Finalize()
  {
    if (layout != VisMatrixLayout::RowAlignedVisible || surfaceCount == 0)
    {
      return;
    }

    for (uint8_t &b : data)
    {
      b = static_cast<uint8_t>(~b);
    }

    const size_t rem = surfaceCount & 7uz;
    if (rem != 0)
    {
      const auto tailMask = static_cast<uint8_t>((1uz << rem) - 1uz);
      for (size_t row = 0; row < surfaceCount; ++row)
      {
        data[row * rowBytes + (rowBytes - 1)] &= tailMask;
      }
    }
  }
};

static inline void LowerPriority()
{
#ifdef _WIN32
  SetPriorityClass(GetCurrentProcess(), BELOW_NORMAL_PRIORITY_CLASS);
#else
  setpriority(PRIO_PROCESS, 0, 10);
#endif
}

static inline void RestorePriority()
{
#ifdef _WIN32
  SetPriorityClass(GetCurrentProcess(), NORMAL_PRIORITY_CLASS);
#else
  setpriority(PRIO_PROCESS, 0, 0);
#endif
}

// Visibility analysis stats (mean, median, mode, min, max)

struct VisStats
{
  uint64_t blockerLines = 0;
  uint64_t portalLines = 0;
  uint64_t rayCasts = 0;
  uint64_t totalCells = 0;
  uint64_t cellSteps = 0;

  std::vector<uint64_t> portalsPerSurface;
  std::vector<uint64_t> blockersPerSurface;
  std::vector<uint64_t> raysPerSurface;

  std::vector<uint64_t> linesPerCell;
  uint64_t gridCols = 0;
};

struct CountSummary
{
  size_t count = 0;
  double mean = 0.0;
  double median = 0.0;
  uint64_t mode = 0;
  uint64_t modeFreq = 0;
  uint64_t min = 0;
  uint64_t max = 0;
};

static CountSummary SummarizeCounts(std::vector<uint64_t> values)
{
  CountSummary summary;
  if (values.empty()) return summary;

  std::ranges::sort(values);

  summary.count = values.size();
  summary.min = values.front();
  summary.max = values.back();

  uint64_t sum = 0;
  for (const uint64_t v : values)
  {
    sum += v;
  }

  summary.mean = static_cast<double>(sum) / static_cast<double>(summary.count);

  const size_t mid = summary.count / 2;
  summary.median = (summary.count % 2 == 1) ? static_cast<double>(values[mid])
                                            : (static_cast<double>(values[mid - 1]) + static_cast<double>(values[mid])) * 0.5;

  for (size_t runStart = 0; runStart < values.size();)
  {
    size_t runEnd = runStart;
    while (runEnd < values.size() && values[runEnd] == values[runStart])
      ++runEnd;

    if (static_cast<uint64_t>(runEnd - runStart) > summary.modeFreq)
    {
      summary.mode = values[runStart];
      summary.modeFreq = static_cast<uint64_t>(runEnd - runStart);
    }
    runStart = runEnd;
  }

  return summary;
}

static void PrintCountSummary(std::string_view tag, std::string_view label, std::vector<uint64_t> values)
{
  const CountSummary summary = SummarizeCounts(std::move(values));

  PrintLine(Log::NORMAL, "[{}]   {}: mean {:.2f}  median {:.2f}  mode {} (x{})  min {}  max {}", tag, label, summary.mean,
            summary.median, summary.mode, summary.modeFreq, summary.min, summary.max);
}

static void VisAnalysis(const VisStats &stats, std::string_view tag, bool debugCells)
{
  PrintLine(Log::NORMAL, "[{}] Blocker lines: {}", tag, stats.blockerLines);
  PrintLine(Log::NORMAL, "[{}] Portal lines: {}", tag, stats.portalLines);
  PrintLine(Log::NORMAL, "[{}] Ray casts: {}", tag, stats.rayCasts);
  PrintLine(Log::NORMAL, "[{}] Total cells: {}", tag, stats.totalCells);
  PrintLine(Log::NORMAL, "[{}] Total cell traversal: {}", tag, stats.cellSteps);

  PrintLine(Log::NORMAL, "[{}] Per surface, {} surfaces with lines:", tag, stats.portalsPerSurface.size());
  PrintCountSummary(tag, "Portals per surface", stats.portalsPerSurface);
  PrintCountSummary(tag, "Blockers per surface", stats.blockersPerSurface);
  PrintCountSummary(tag, "Ray casts per surface", stats.raysPerSurface);

  PrintLine(Log::NORMAL, "[{}] Per cell, {} cells:", tag, stats.linesPerCell.size());
  PrintCountSummary(tag, "Blockers per cell", stats.linesPerCell);

  if (!debugCells) return;

  for (size_t i = 0; i < stats.linesPerCell.size(); ++i)
  {
    PrintLine(Log::DEBUG, "[{}] Cell {},{}  Blockers {}", tag, i % stats.gridCols, i / stats.gridCols, stats.linesPerCell[i]);
  }
}

// Main visibility builder coordinating islands, fast mode, threaded passes, and final layout

std::vector<uint8_t> BuildVisibility(const VisInput &input)
{
  const size_t surfaceCount = input.surface_count;
  if (surfaceCount == 0) return {};

  VisMatrix matrix(surfaceCount, input.options.layout);

  const std::vector<size_t> groupOf = GroupSurfaces(surfaceCount, input.vis_portals);

  for (size_t view = 0; view < surfaceCount; ++view)
  {
    for (size_t target = 0; target < view; ++target)
    {
      if (groupOf[view] != groupOf[target])
      {
        matrix.SetPairBlind(view, target);
      }
    }
  }

  if (input.options.debug)
  {
    DebugGroups(groupOf, input.options.label);
  }

  if (input.options.fast)
  {
    matrix.Finalize();
    return matrix.data;
  }

  LowerPriority();

  std::vector<std::vector<SightSegment>> surfaceLines(surfaceCount);
  std::vector<SurfaceBBox> surfaceBoxes(surfaceCount);
  std::vector<SightSegment> solidBlockers;
  solidBlockers.reserve(input.block_lines.size());

  const size_t adjMatrixSize = (surfaceCount * surfaceCount + 7) / 8;
  std::vector<uint8_t> adjacencyMatrix(adjMatrixSize, 0);
  std::vector<std::vector<uint32_t>> neighbors(surfaceCount);

  std::vector<uint64_t> portalsPerSurface(surfaceCount, 0);
  std::vector<uint64_t> blockersPerSurface(surfaceCount, 0);
  uint64_t portalLines = 0;

  double mapMinX = std::numeric_limits<double>::max();
  double mapMaxX = std::numeric_limits<double>::lowest();
  double mapMinY = std::numeric_limits<double>::max();
  double mapMaxY = std::numeric_limits<double>::lowest();

  const auto expandMapBounds = [&](const SightSegment &seg)
  {
    mapMinX = std::min({mapMinX, seg.x1, seg.x2});
    mapMaxX = std::max({mapMaxX, seg.x1, seg.x2});
    mapMinY = std::min({mapMinY, seg.y1, seg.y2});
    mapMaxY = std::max({mapMaxY, seg.y1, seg.y2});
  };

  const auto expandSurfaceBox = [&](size_t idx, const SightSegment &seg)
  {
    auto &box = surfaceBoxes[idx];
    box.minX = std::min({box.minX, seg.x1, seg.x2});
    box.maxX = std::max({box.maxX, seg.x1, seg.x2});
    box.minY = std::min({box.minY, seg.y1, seg.y2});
    box.maxY = std::max({box.maxY, seg.y1, seg.y2});
  };

  for (const auto &line : input.block_lines)
  {
    SightSegment seg({.x = line.x1, .y = line.y1}, {.x = line.x2, .y = line.y2});
    expandMapBounds(seg);

    // [fuji] require length > 1 so degenerate lines are not pruned as solid
    const double ldx = seg.x2 - seg.x1;
    const double ldy = seg.y2 - seg.y1;
    seg.solid = (ldx * ldx + ldy * ldy) > 1.0;

    solidBlockers.push_back(seg);

    if (line.front < surfaceCount)
    {
      surfaceLines[line.front].push_back(seg);
      blockersPerSurface[line.front]++;
      expandSurfaceBox(line.front, seg);
    }

    if (line.back < surfaceCount && line.back != line.front)
    {
      surfaceLines[line.back].push_back(seg);
      blockersPerSurface[line.back]++;
      expandSurfaceBox(line.back, seg);
    }
  }

  for (const auto &portal : input.vis_portals)
  {
    const SightSegment seg({.x = portal.x1, .y = portal.y1}, {.x = portal.x2, .y = portal.y2});
    expandMapBounds(seg);
    portalLines++;

    const bool hasFront = portal.front < surfaceCount;
    const bool hasBack = portal.back < surfaceCount;

    if (hasFront && hasBack && portal.front != portal.back)
    {
      const size_t idx1 = portal.back * surfaceCount + portal.front;
      const size_t idx2 = portal.front * surfaceCount + portal.back;
      if ((adjacencyMatrix[idx1 >> 3] & (1 << (idx1 & 7))) == 0)
      {
        neighbors[portal.back].push_back(static_cast<uint32_t>(portal.front));
        neighbors[portal.front].push_back(static_cast<uint32_t>(portal.back));
      }
      adjacencyMatrix[idx1 >> 3] |= (1 << (idx1 & 7));
      adjacencyMatrix[idx2 >> 3] |= (1 << (idx2 & 7));
    }

    if (hasFront)
    {
      surfaceLines[portal.front].push_back(seg);
      portalsPerSurface[portal.front]++;
      expandSurfaceBox(portal.front, seg);
    }

    if (hasBack && portal.back != portal.front)
    {
      surfaceLines[portal.back].push_back(seg);
      portalsPerSurface[portal.back]++;
      expandSurfaceBox(portal.back, seg);
    }
  }

  if (mapMinX > mapMaxX || mapMinY > mapMaxY)
  {
    RestorePriority();
    matrix.Finalize();
    return matrix.data;
  }

  // The longest possible ray is the diagonal of the whole map.
  const double mapWidth = mapMaxX - mapMinX;
  const double mapHeight = mapMaxY - mapMinY;
  const double maxMapSpanSq = (mapWidth * mapWidth) + (mapHeight * mapHeight);

  std::vector<uint64_t> openCount(surfaceCount, 0);
  for (size_t i = 0; i < surfaceCount; ++i)
  {
    for (const auto &line : surfaceLines[i])
    {
      if (!line.solid) openCount[i]++;
    }
  }

  uint64_t portalPairs = 0;
  for (size_t view = 0; view < surfaceCount; ++view)
  {
    if (openCount[view] == 0) continue;

    for (size_t target = 0; target < view; ++target)
    {
      if (openCount[target] == 0 || groupOf[view] != groupOf[target]) continue;

      // Directly adjacent surfaces share a physical portal and are unconditionally visible.
      const size_t adjIdx = view * surfaceCount + target;
      if ((adjacencyMatrix[adjIdx >> 3uz] & (1uz << (adjIdx & 7uz))) != 0) continue;
      if (CheckGapTooWide(surfaceBoxes[view], surfaceBoxes[target], maxMapSpanSq)) continue;

      portalPairs += openCount[view] * openCount[target];
    }
  }

  const uint64_t extraRays = portalPairs * BUDGET_RAYS_PER_PAIR;
  const bool withinBudget = (extraRays <= OPEN_SPLIT_RAY_BUDGET);
  const int32_t portalSplit = withinBudget ? SPLIT_SMALL_MAP : SPLIT_LARGE_MAP;

  std::vector<SurfacePoints> surfacePoints(surfaceCount);
  for (size_t i = 0; i < surfaceCount; ++i)
  {
    const int32_t split = (openCount[i] <= NARROW_SURFACE_MAX_OPEN) ? SPLIT_NARROW_SURFACE : portalSplit;
    surfacePoints[i] = BuildSurfacePoints(surfaceLines[i], split);
  }

  // 1.0 map-unit padding keeps walls on grid border seams in both adjacent cells to prevent leaks.
  constexpr double CELL_SIZE = 128.0;
  constexpr double PADDING = 1.0;

  const GridParams gridParams = {
    .originX = mapMinX,
    .originY = mapMinY,
    .cols = static_cast<size_t>(std::ceil((mapMaxX - mapMinX) / CELL_SIZE)) + 1,
    .rows = static_cast<size_t>(std::ceil((mapMaxY - mapMinY) / CELL_SIZE)) + 1,
    .cellSize = CELL_SIZE,
    .padding = PADDING,
  };
  const BlockerGrid grid = BuildBlockerGrid(solidBlockers, gridParams);

  std::vector<uint32_t> touchWalls;
  for (auto &sp : surfacePoints)
  {
    RecordTouchingWalls(sp.verts, solidBlockers, grid, touchWalls, gridParams);
    RecordTouchingWalls(sp.firstVerts, solidBlockers, grid, touchWalls, gridParams);
    RecordTouchingWalls(sp.allMids, solidBlockers, grid, touchWalls, gridParams);
  }

  std::vector<size_t> activeSurfaces;
  activeSurfaces.reserve(surfaceCount);
  for (size_t i = 0; i < surfaceCount; ++i)
  {
    if (!surfaceLines[i].empty())
    {
      activeSurfaces.push_back(i);
    }
  }

  const size_t activeCount = activeSurfaces.size();
  const CutPoints cuts = FindCutPoints(neighbors, surfaceCount);
  const bool prune = !cuts.cutList.empty();

  std::vector<std::vector<std::pair<uint32_t, uint32_t>>> cutLevels;
  std::vector<uint8_t> blindSnap;

  if (prune)
  {
    cutLevels = BuildCutLevels(cuts, neighbors, surfaceCount, activeSurfaces);
    blindSnap = matrix.data;
  }

  const auto inferredBlind = [&](size_t surfaceA, size_t surfaceB) -> bool
  {
    if (cuts.cutMap[surfaceA] != cuts.cutMap[surfaceB]) return false;

    auto nodeA = static_cast<uint32_t>(surfaceA);
    auto nodeB = static_cast<uint32_t>(surfaceB);

    while (nodeA != nodeB)
    {
      uint32_t &mover = (cuts.cutDepth[nodeA] >= cuts.cutDepth[nodeB]) ? nodeA : nodeB;
      mover = cuts.cutParent[mover];

      const size_t cut = mover;
      if (cut >= surfaceCount || cut == surfaceA || cut == surfaceB) continue;

      if (matrix.IsBlindInSnapshot(blindSnap, surfaceA, cut) || matrix.IsBlindInSnapshot(blindSnap, surfaceB, cut))
      {
        return true;
      }
    }
    return false;
  };

  const VisibilityContext visCtx = {
    .blockers = solidBlockers,
    .grid = grid,
    .touchWalls = touchWalls,
    .maxRayLengthSq = maxMapSpanSq,
    .vertexRays = withinBudget,
  };

  uint64_t totalRayCasts = 0;
  uint64_t totalCellSteps = 0;
  std::vector<uint64_t> totalSurfaceRays(surfaceCount, 0);

  const size_t threadCount = ChooseThreadCount();
  std::mutex totalsMutex;

  RunTeam(threadCount, [&](size_t threadIndex, TeamSync &team)
  {
    RayWalkSpace scratch(solidBlockers.size(), surfaceCount);

    auto testPair = [&](size_t view, size_t target)
    {
      if (groupOf[view] != groupOf[target])
      {
        return;
      }

      // Directly adjacent surfaces share a physical portal and are unconditionally visible.
      const size_t adjIdx = view * surfaceCount + target;
      if ((adjacencyMatrix[adjIdx >> 3uz] & (1uz << (adjIdx & 7uz))) != 0)
      {
        return;
      }

      const auto &boxA = surfaceBoxes[view];
      const auto &boxB = surfaceBoxes[target];

      if (CheckGapTooWide(boxA, boxB, maxMapSpanSq))
      {
        matrix.SetPairBlindAtomic(view, target);
        return;
      }

      if (prune && inferredBlind(view, target))
      {
        matrix.SetPairBlindAtomic(view, target);
        return;
      }

      const uint64_t raysBefore = scratch.rayCasts;
      const bool visible = DoVisibilityTest(surfacePoints[view], surfacePoints[target], boxB, visCtx, scratch);
      const uint64_t raysUsed = scratch.rayCasts - raysBefore;

      scratch.surfaceRays[view] += raysUsed;
      scratch.surfaceRays[target] += raysUsed;

      if (!visible)
      {
        matrix.SetPairBlindAtomic(view, target);
      }
    };

    // Pairs involving a cut point first, nearest first, snapshotting between levels.
    for (auto &cutLevel : cutLevels)
    {
      team.For(threadIndex, cutLevel.size(), [&](size_t pairIndex)
      {
        const auto &cutPair = cutLevel[pairIndex];
        testPair(cutPair.first, cutPair.second);
      });

      // All threads finished this level at the end of team.For and will block at the start of the next.
      if (threadIndex == 0)
      {
        blindSnap = matrix.data;
      }
    }

    // Walk active rows from largest down so heavy rows start early and do not straggle.
    team.For(threadIndex, activeCount, [&](size_t rowIndex)
    {
      const size_t from = activeCount - 1 - rowIndex;
      const size_t view = activeSurfaces[from];

      for (size_t to = 0; to < from; ++to)
      {
        const size_t target = activeSurfaces[to];

        if (prune && (cuts.isCut[view] || cuts.isCut[target]))
        {
          continue;
        }

        testPair(view, target);
      }
    });

    {
      const std::scoped_lock lock(totalsMutex);

      totalRayCasts += scratch.rayCasts;
      totalCellSteps += scratch.cellSteps;

      for (size_t i = 0; i < surfaceCount; ++i)
      {
        totalSurfaceRays[i] += scratch.surfaceRays[i];
      }
    }
  });

  RestorePriority();

  if (input.options.verbose)
  {
    VisStats stats;
    stats.blockerLines = solidBlockers.size();
    stats.portalLines = portalLines;
    stats.rayCasts = totalRayCasts;
    stats.totalCells = static_cast<uint64_t>(gridParams.cols) * static_cast<uint64_t>(gridParams.rows);
    stats.cellSteps = totalCellSteps;
    stats.gridCols = static_cast<uint64_t>(gridParams.cols);

    for (const size_t surface : activeSurfaces)
    {
      stats.portalsPerSurface.push_back(portalsPerSurface[surface]);
      stats.blockersPerSurface.push_back(blockersPerSurface[surface]);
      stats.raysPerSurface.push_back(totalSurfaceRays[surface]);
    }

    const size_t cellCount = gridParams.cols * gridParams.rows;
    stats.linesPerCell.resize(cellCount);
    for (size_t cell = 0; cell < cellCount; ++cell)
    {
      stats.linesPerCell[cell] = grid.cellStart[cell + 1] - grid.cellStart[cell];
    }

    VisAnalysis(stats, input.options.label, input.options.debug);
  }

  matrix.Finalize();
  return matrix.data;
}
