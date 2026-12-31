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

// HEADER FILES ------------------------------------------------------------

#include <cstdlib>
#include <fstream>
#include <ios>
#include <vector>

#include <scanner/scanner.h>
#include <scanner/scanner_support.h>

#include "core.hpp"
#include "dlight.hpp"

// MACROS ------------------------------------------------------------------

// TYPES -------------------------------------------------------------------

// EXTERNAL FUNCTION PROTOTYPES --------------------------------------------

// PUBLIC FUNCTION PROTOTYPES ----------------------------------------------

// PRIVATE FUNCTION PROTOTYPES ---------------------------------------------

// EXTERNAL DATA DECLARATIONS ----------------------------------------------

// PUBLIC DATA DEFINITIONS -------------------------------------------------

// PRIVATE DATA DEFINITIONS ------------------------------------------------

// CODE --------------------------------------------------------------------

static std::vector<std::string> SplitDelimitedString(const std::string &str, char delimiter)
{
  auto stream = std::stringstream(str);

  std::vector<std::string> split_up_string;
  std::string item;

  while (std::getline(stream, item, delimiter))
  {
    split_up_string.push_back(item);
  }

  return split_up_string;
}

inline static double GetFloat(Scanner &s)
{
  const bool neg = s.CheckToken('-');
  s.MustGetToken(TK_FloatConst);
  return neg ? -s->decimal : s->decimal;
}

static void ParseMap(Scanner &s, ConfigDLight &cfg)
{
  MapLightInfo map;

  s.MustGetToken('{');
  while (not s.CheckToken('}'))
  {
    s.MustGetToken(TK_Identifier);
    auto prop = SCString_GetChars(s->str);

    if (StringCaseCmp(prop, "map"))
    {
      s.MustGetToken(TK_IntConst);
      map.levelnum = static_cast<size_t>(s->number);
    }
    else if (StringCaseCmp(prop, "sun_ignore_tag"))
    {
      s.MustGetToken(TK_IntConst);
      map.sun_ignore_tag = s->number;
    }
    else if (StringCaseCmp(prop, "sun_direction"))
    {
      s.MustGetToken(TK_StringConst);
      auto vec = SplitDelimitedString(SCString_GetChars(s->str), ' ');

      map.sun_direction[0] = std::strtod(vec[0].c_str(), nullptr);
      map.sun_direction[1] = std::strtod(vec[1].c_str(), nullptr);
      map.sun_direction[2] = std::strtod(vec[2].c_str(), nullptr);
    }
    else if (StringCaseCmp(prop, "sun_color"))
    {
      s.MustGetToken(TK_StringConst);
      auto vec = SplitDelimitedString(SCString_GetChars(s->str), ' ');

      map.sun_color[0] = (std::strtod(vec[0].c_str(), nullptr) / 255);
      map.sun_color[1] = (std::strtod(vec[1].c_str(), nullptr) / 255);
      map.sun_color[2] = (std::strtod(vec[2].c_str(), nullptr) / 255);
    }
    else
    {
      s.SkipLine();
    }
  }
  cfg.maps.push_back(map);
}

static void ParseActor(Scanner &s, ConfigDLight &cfg)
{
  ActorLightInfo actor;

  s.MustGetToken('{');
  while (not s.CheckToken('}'))
  {
    s.MustGetToken(TK_Identifier);
    auto prop = SCString_GetChars(s->str);

    if (StringCaseCmp(prop, "doomednum"))
    {
      s.MustGetToken(TK_IntConst);
      actor.ednum = static_cast<int16_t>(s->number);
    }
    else if (StringCaseCmp(prop, "rgb"))
    {
      s.MustGetToken(TK_StringConst);
      auto vec = SplitDelimitedString(SCString_GetChars(s->str), ' ');

      actor.rgb[0] = (std::strtod(vec[0].c_str(), nullptr) / 255);
      actor.rgb[1] = (std::strtod(vec[1].c_str(), nullptr) / 255);
      actor.rgb[2] = (std::strtod(vec[2].c_str(), nullptr) / 255);
    }
    else if (StringCaseCmp(prop, "height"))
    {
      actor.height = GetFloat(s);
    }
    else if (StringCaseCmp(prop, "radius"))
    {
      actor.radius = GetFloat(s);
    }
    else if (StringCaseCmp(prop, "intensity"))
    {
      actor.intensity = GetFloat(s);
    }
    else if (StringCaseCmp(prop, "falloff"))
    {
      actor.falloff = GetFloat(s);
    }
    else if (StringCaseCmp(prop, "ceiling"))
    {
      actor.is_ceiling = true;
    }
    else
    {
      s.SkipLine();
    }
  }
  cfg.actors.push_back(actor);
}

static void ParseSurface(Scanner &s, ConfigDLight &cfg)
{
  SurfaceLightInfo surf;

  s.MustGetToken('{');
  while (not s.CheckToken('}'))
  {
    s.MustGetToken(TK_Identifier);
    auto prop = SCString_GetChars(s->str);

    if (StringCaseCmp(prop, "tag"))
    {
      s.MustGetToken(TK_IntConst);
      surf.tag = s->number;
    }
    else if (StringCaseCmp(prop, "rgb"))
    {
      s.MustGetToken(TK_StringConst);
      auto vec = SplitDelimitedString(SCString_GetChars(s->str), ' ');

      surf.rgb[0] = (std::strtod(vec[0].c_str(), nullptr) / 255);
      surf.rgb[1] = (std::strtod(vec[1].c_str(), nullptr) / 255);
      surf.rgb[2] = (std::strtod(vec[2].c_str(), nullptr) / 255);
    }
    else if (StringCaseCmp(prop, "cone_outer"))
    {
      s.MustGetToken(TK_IntConst);
      surf.cone_outer = s->decimal / 180.0;
    }
    else if (StringCaseCmp(prop, "cone_inner"))
    {
      s.MustGetToken(TK_IntConst);
      surf.cone_inner = s->decimal / 180.0;
    }
    else if (StringCaseCmp(prop, "falloff"))
    {
      surf.falloff = GetFloat(s);
    }
    else if (StringCaseCmp(prop, "intensity"))
    {
      surf.intensity = GetFloat(s);
    }
    else if (StringCaseCmp(prop, "distance"))
    {
      surf.distance = GetFloat(s);
    }
    else if (StringCaseCmp(prop, "bIgnoreCeiling"))
    {
      s.MustGetToken(TK_IntConst);
      surf.ignore_ceiling = s->boolean;
    }
    else if (StringCaseCmp(prop, "bIgnoreFloor"))
    {
      s.MustGetToken(TK_IntConst);
      surf.ignore_floor = s->boolean;
    }
    else if (StringCaseCmp(prop, "bNoCenterPoint"))
    {
      s.MustGetToken(TK_IntConst);
      surf.no_center_point = s->boolean;
    }
    else
    {
      s.SkipLine();
    }
  }
  cfg.surfaces.push_back(surf);
}

void ConfigDLight::Parse(const std::string &filepath)
{
  auto IN = std::ifstream(filepath, std::ios::binary);

  if (not IN) throw RuntimeException("DLight: Failed to start stream");

  IN.seekg(0, std::ios::end);
  const auto size = IN.tellg();

  if (0 > size) throw RuntimeException("DLight: Failed to get file size.");

  auto text = std::vector<char>(static_cast<size_t>(size));

  IN.seekg(0);
  IN.read(text.data(), size);

  if (IN.fail()) throw RuntimeException("DLight: Failed to read config file");

  auto s = Scanner(text.data(), text.size());

  while (s.TokensLeft())
  {
    s.MustGetToken(TK_Identifier);
    auto prop = SCString_GetChars(s->str);

    if (StringCaseCmp(prop, "mapdef"))
    {
      ParseMap(s, *this);
    }
    else if (StringCaseCmp(prop, "lightdef"))
    {
      ParseActor(s, *this);
    }
    else if (StringCaseCmp(prop, "surfaceLight"))
    {
      ParseSurface(s, *this);
    }
    else
    {
      s.SkipLine();
    }
  }

  if (not HAS_BIT(config.debug, DEBUG_DLIGHT))
  {
    return;
  }

  size_t i = 0;
  for (auto &map : this->maps)
  {
    PrintLine(Log::DEBUG, "[{}] MapLightInfo: {}", __func__, i++);
    PrintLine(Log::DEBUG, "[{}] * Level Num: {}", __func__, map.levelnum);
    PrintLine(Log::DEBUG, "[{}] * Sun Ignore Tag: {}", __func__, map.sun_ignore_tag);
    PrintLine(Log::DEBUG, "[{}] * Sun Color: #{:02X}{:02X}{:02X}", __func__, static_cast<int32_t>(map.sun_color[0] * 255),
              static_cast<int32_t>(map.sun_color[1] * 255), static_cast<int32_t>(map.sun_color[2] * 255));
    PrintLine(Log::DEBUG, "[{}] * Sun direction: ({}, {}, {})", __func__, map.sun_direction[0], map.sun_direction[1],
              map.sun_direction[2]);
  }

  size_t j = 0;
  for (auto &actor : this->actors)
  {
    PrintLine(Log::DEBUG, "[{}] ActorLightInfo: {}", __func__, j++);
    PrintLine(Log::DEBUG, "[{}] * Editor Number: {}", __func__, actor.ednum);
    PrintLine(Log::DEBUG, "[{}] * Height: {}", __func__, actor.height);
    PrintLine(Log::DEBUG, "[{}] * Radius: {}", __func__, actor.radius);
    PrintLine(Log::DEBUG, "[{}] * Intensity: {}", __func__, actor.intensity);
    PrintLine(Log::DEBUG, "[{}] * Falloff: {}", __func__, actor.falloff);
    PrintLine(Log::DEBUG, "[{}] * Ceiling: {}", __func__, actor.is_ceiling);
    PrintLine(Log::DEBUG, "[{}] * RGB: #{:02X}{:02X}{:02X}", __func__, static_cast<int32_t>(actor.rgb[0] * 255),
              static_cast<int32_t>(actor.rgb[1] * 255), static_cast<int32_t>(actor.rgb[2] * 255));
  }

  size_t k = 0;
  for (auto &surf : this->surfaces)
  {
    PrintLine(Log::DEBUG, "[{}] SurfaceLightInfo: {}", __func__, k++);
    PrintLine(Log::DEBUG, "[{}] * Tag: {}", __func__, surf.tag);
    PrintLine(Log::DEBUG, "[{}] * Cone Outer: {}", __func__, static_cast<int32_t>(surf.cone_outer * 180));
    PrintLine(Log::DEBUG, "[{}] * Cone Inner: {}", __func__, static_cast<int32_t>(surf.cone_inner * 180));
    PrintLine(Log::DEBUG, "[{}] * Falloff: {}", __func__, surf.falloff);
    PrintLine(Log::DEBUG, "[{}] * Intensity: {}", __func__, surf.intensity);
    PrintLine(Log::DEBUG, "[{}] * Distance: {}", __func__, surf.distance);
    PrintLine(Log::DEBUG, "[{}] * Ignore Floor: {}", __func__, surf.ignore_floor);
    PrintLine(Log::DEBUG, "[{}] * Ignore Ceiling: {}", __func__, surf.ignore_ceiling);
    PrintLine(Log::DEBUG, "[{}] * No Center Point: {}", __func__, surf.no_center_point);
    PrintLine(Log::DEBUG, "[{}] * RGB: #{:02X}{:02X}{:02X}", __func__, static_cast<int32_t>(surf.rgb[0] * 255),
              static_cast<int32_t>(surf.rgb[1] * 255), static_cast<int32_t>(surf.rgb[2] * 255));
  }
}
