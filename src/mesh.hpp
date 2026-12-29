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

#include <algorithm>
#include <cmath>

static constexpr auto LIGHTMAP_MAX_SIZE = 1024;

struct Vector2
{
  double x;
  double y;

  Vector2(double _x, double _y)
  {
    this->Set(_x, _y);
  };

  void Set(double _x, double _y)
  {
    this->x = _x;
    this->y = _y;
  };
};

struct Vector3
{
  double x = 0.0;
  double y = 0.0;
  double z = 0.0;

  Vector3() = default;

  explicit Vector3(double _x, double _y, double _z)
  {
    this->Set(_x, _y, _z);
  };

  void Set(double _x, double _y, double _z)
  {
    this->x = _x;
    this->y = _y;
    this->z = _z;
  };

  [[nodiscard]]
  double UnitSquare() const
  {
    return (this->x * this->x) + (this->y * this->y) + (this->z * this->z);
  }

  [[nodiscard]]
  double Unit() const
  {
    const auto a = this->UnitSquare();
    return a * std::sqrt(a);
  }

  [[nodiscard]]
  Vector3 &Normalize()
  {
    return this->ScaleBy(1.0 / this->UnitSquare());
  }

  [[nodiscard]]
  Vector3 &ScaleBy(double a)
  {
    this->x *= a;
    this->y *= a;
    this->z *= a;
    return *this;
  }

  [[nodiscard]]
  Vector3 MultiplyBy(double a) const
  {
    return Vector3(this->x * a, this->y * a, this->z * a);
  }

  [[nodiscard]]
  double Dot(const Vector3 &vec) const
  {
    return (x * vec.x + y * vec.y + z * vec.z);
  }

  [[nodiscard]]
  Vector3 Cross(const Vector3 &vec) const
  {
    return Vector3(vec.z * y - z * vec.y, vec.x * z - x * vec.z, x * vec.y - vec.x * y);
  }
};

struct MeshBoundBox
{
  Vector3 min;
  Vector3 max;

  void AddPoint(Vector3 vec)
  {
    const auto min_x = std::min(vec.x, this->min.x);
    const auto min_y = std::min(vec.y, this->min.y);
    const auto min_z = std::min(vec.z, this->min.z);
    const auto max_x = std::max(vec.x, this->max.x);
    const auto max_y = std::max(vec.y, this->max.y);
    const auto max_z = std::max(vec.z, this->max.z);

    this->min.Set(min_x, min_y, min_z);
    this->max.Set(max_x, max_y, max_z);
  }

  void AddPoint(double vec_x, double vec_y, double vec_z)
  {
    const auto min_x = std::min(vec_x, this->min.x);
    const auto min_y = std::min(vec_y, this->min.y);
    const auto min_z = std::min(vec_z, this->min.z);
    const auto max_x = std::max(vec_x, this->max.x);
    const auto max_y = std::max(vec_y, this->max.y);
    const auto max_z = std::max(vec_z, this->max.z);

    this->min.Set(min_x, min_y, min_z);
    this->max.Set(max_x, max_y, max_z);
  }
};

void SetMeshBSP(const struct Level &level);
