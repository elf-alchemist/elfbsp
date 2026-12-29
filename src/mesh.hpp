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
  double x;
  double y;
  double z;

  Vector3(double _x, double _y, double _z)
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
  double Dot(const Vector3 &vec) const
  {
    return (x * vec.x + y * vec.y + z * vec.z);
  }

  [[nodiscard]]
  Vector3 Cross(const Vector3 &vec) const
  {
    return {vec.z * y - z * vec.y, vec.x * z - x * vec.z, x * vec.y - vec.x * y};
  }
};

struct MeshBox
{
  Vector3 start;
  Vector3 end;


  void AddPoint();
};
