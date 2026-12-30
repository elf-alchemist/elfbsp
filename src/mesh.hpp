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

#include "math.hpp"

#include <algorithm>
#include <cmath>

static constexpr auto LIGHTMAP_MAX_SIZE = 1024;

struct LightBoundBox
{
  Vector3 min;
  Vector3 max;

  void AddPoint(double x, double y, double z)
  {
    const auto min_x = std::min(x, this->min.x);
    const auto min_y = std::min(y, this->min.y);
    const auto min_z = std::min(z, this->min.z);
    const auto max_x = std::max(x, this->max.x);
    const auto max_y = std::max(y, this->max.y);
    const auto max_z = std::max(z, this->max.z);

    this->min.Set(min_x, min_y, min_z);
    this->max.Set(max_x, max_y, max_z);
  }
};

void PrepareTreeBounds(const struct Level &level);
