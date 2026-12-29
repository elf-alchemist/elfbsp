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

#pragma once

#include "local.hpp"
#include "mesh.hpp"
#include <cmath>

struct Plane
{
  double a = 0;
  double b = 0;
  double c = 0;
  double d = 0;

  enum class Axis
  {
    YZ,
    XZ,
    XY,
  };

  [[nodiscard]] Plane &SetNormal(Vector3 p1, Vector3 p2, Vector3 p3);
  [[nodiscard]] Vector3 &Normal();
  [[nodiscard]] const Vector3 &Normal() const;
};

enum class SurfaceKind
{
  Unknown = 0,

  MiddleSeg = 1,
  UpperSeg = 2,
  LowerSeg = 3,

  Ceiling = 4,
  Floor = 5,
};

struct Surface
{
  Plane plane;

  size_t lightmap_num;
  size_t lightmap_dimension_x;
  size_t lightmap_dimension_y;
  int32_t lightmap_offset_x;
  int32_t lightmap_offset_y;
  Vector3 lightmap_origin;
  Vector3 lightmap_steps_width;
  Vector3 lightmap_steps_height;

  Vector3 texture_coords_width;
  Vector3 texture_coords_height;

  MeshBoundBox bounds;

  std::vector<Vector3> vertices;
  std::vector<double> lightmap_coords_width;
  std::vector<double> lightmap_coords_height;

  SurfaceKind kind = SurfaceKind::Unknown;
  int kind_index;
  Segment *seg;
  Subsector *subsector;
  bool sky;
};
