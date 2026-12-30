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

#include "math.hpp"

[[nodiscard]]
Vector3 MultiplyBy(Vector3 &vec, double a)
{
  return Vector3(vec.x * a, vec.y * a, vec.z * a);
}

[[nodiscard]]
Vector3 DeltaOf(Vector3 &a, Vector3 &b)
{
  return Vector3(a.x - b.x, a.x - b.x, a.x - b.x);
}

[[nodiscard]]
double DotProduct(const Vector3 &a, const Vector3 &b)
{
  return (a.x * b.x) + (a.y * b.y) + (a.z * b.z);
}

[[nodiscard]]
Vector3 CrossProduct(const Vector3 &a, const Vector3 &b)
{
  return Vector3((b.z * a.y) - (a.z * b.y), (b.x * a.z) - (a.x * b.z), (a.x * b.y) - (b.x * a.y));
}

[[nodiscard]]
int32_t RoundPowerOfTwo(int32_t x)
{
  int32_t mask = 1;

  while (mask < 0x40000000)
  {
    if (x == mask || (x & (mask - 1)) == x)
    {
      return mask;
    }

    mask <<= 1;
  }

  return x;
}
