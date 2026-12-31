//------------------------------------------------------------------------------
//
//  ELFBSP
//
//------------------------------------------------------------------------------
//
//  Copyright 2026-2027 Guilherme Miranda
//  Copyright 2013-2014 Samuel Villarreal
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

#include "core.hpp"

#include <cstdint>
#include <string>
#include <vector>

struct SurfaceLightInfo
{
  int32_t tag = 0;
  double cone_outer = 1.0;
  double cone_inner = 0.0;
  double falloff = 1.0;
  double intensity = 1.0;
  double distance = 32.0;
  bool ignore_floor = false;    // bIgnoreFloor
  bool ignore_ceiling = false;  // bIgnoreCeiling
  bool no_center_point = false; // bNoCenterPoint
  double rgb[3] = {0.0, 0.0, 0.0};
};

struct ActorLightInfo
{
  int16_t ednum = -1;
  double height = 0.0;
  double radius = 0.0;
  double intensity = 2.0;
  double falloff = 1.0;
  bool is_ceiling = false;
  double rgb[3] = {0.0, 0.0, 0.0};
};

struct MapLightInfo
{
  size_t levelnum = NO_INDEX; // ZDoom style
  int32_t sun_ignore_tag = 0;
  double sun_direction[3] = {0.0, 0.0, 0.0};
  double sun_color[3] = {0.0, 0.0, 0.0};
};

struct ConfigDLight
{
  std::vector<SurfaceLightInfo> surfaces;
  std::vector<ActorLightInfo> actors;
  std::vector<MapLightInfo> maps;
  void Parse(const std::string &filepath);
};
