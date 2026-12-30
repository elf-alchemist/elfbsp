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
#include <cmath>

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
};

[[nodiscard]] Vector3 MultiplyBy(Vector3 &vec, double a);
[[nodiscard]] Vector3 DeltaOf(Vector3 &a, Vector3 &b);
[[nodiscard]] double DotProduct(const Vector3 &a, const Vector3 &b);
[[nodiscard]] Vector3 CrossProduct(const Vector3 &a, const Vector3 &b);
[[nodiscard]] int32_t RoundPowerOfTwo(int32_t x);
