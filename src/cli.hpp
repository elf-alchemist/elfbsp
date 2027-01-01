//------------------------------------------------------------------------------
//
//  ELFBSP
//
//------------------------------------------------------------------------------
//
//  Copyright 2027      Guilherme Miranda
//  Copyright 2022-2024 Ryan Krafnick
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

#pragma once

#include <cstddef>

#include <string_view>
#include <vector>

enum class ArgID : size_t
{

  MAX,
};

struct ArgData
{
  size_t count;
  bool found;

  // Only of these is valid depending on the ArgKind
  size_t integer;
  std::vector<size_t> integer_list;
  std::string_view string;
  std::vector<std::string_view> string_array;
};

struct CLI
{
  void ParseCommandLineArgs(size_t argc, char **argv);
  ArgData *Arg(ArgID id);
  bool Flag(ArgID id);
  size_t SimpleIntArg(ArgID id);

  void UpdateIntArg(ArgID id, const char *param);
  void UpdateStringArg(ArgID id, const char *param);
  void AppendStringArg(ArgID id, const char *param);
  void UpdateFlag(ArgID id, bool found);

  void PrintArgHelp();
};
