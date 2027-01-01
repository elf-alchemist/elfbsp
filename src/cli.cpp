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

#include "cli.hpp"
#include "core.hpp"

#include <cstdint>
#include <cstdio>
#include <cstring>

size_t arg_count;
char **arg_vector;

enum class ArgKind
{
  Null,
  Integer,
  String,
  IntegerArray,
  StringArray,
};

struct ArgConfig
{
  const char *name;
  const char *alias;
  const char *default_value;
  const char *description;

  ArgKind kind;

  size_t lower_limit;
  size_t upper_limit;
  size_t min_count;
  size_t max_count;
};

static ArgConfig arg_cfg[Index(ArgID::MAX)];

static ArgData arg_value[Index(ArgID::MAX)];

static void CLI_ParseIntArg(ArgConfig &cfg, size_t &value, const char *param)
{
  if (sscanf(param, "%zu", &value) != 1)
  {
    if (cfg.kind == ArgKind::Integer)
    {
      throw RuntimeException("{} requires an integer argument", cfg.name);
    }
    else
    {
      throw RuntimeException("{} requires integer arguments", cfg.name);
    }
  }

  if (value < cfg.lower_limit)
  {
    throw RuntimeException("{} argument too low (min is {})", cfg.name, cfg.lower_limit);
  }
  else if (value > cfg.upper_limit)
  {
    throw RuntimeException("{} argument too high (max is {})", cfg.name, cfg.upper_limit);
  }
}

static void CLI_ParseStringArg(ArgConfig &cfg, std::string_view &value, const char *param)
{
  if (cfg.upper_limit && strlen(param) > cfg.upper_limit)
  {
    throw RuntimeException("{} argument too long (max is {})", cfg.name, cfg.upper_limit);
  }

  value = param;
}

static void CLI_ValidateArrayArg(ArgConfig &cfg, ArgData &arg)
{
  if (cfg.min_count == cfg.max_count)
  {
    if (arg.count != cfg.min_count)
    {
      throw RuntimeException("{} requires exactly {} arguments", cfg.name, cfg.min_count);
    }
  }
  else
  {
    if (arg.count < cfg.min_count || arg.count > cfg.max_count)
    {
      if (cfg.max_count == Limits<int32_t>::max())
      {
        throw RuntimeException("{} requires at least {} argument(s)", cfg.name, cfg.min_count);
      }
      else
      {
        throw RuntimeException("{} requires {} to {} argument(s)", cfg.name, cfg.min_count, cfg.max_count);
      }
    }
  }
}

static void CLI_ParseArg(ArgConfig &cfg, ArgData &arg, size_t argv_i)
{
  for (arg.count = 0; argv_i + arg.count < arg_count - 1; ++arg.count)
  {
    size_t x;
    bool is_integer = sscanf(arg_vector[argv_i + arg.count + 1], "%zu", &x);

    if (arg_vector[argv_i + arg.count + 1][0] == '-' && !is_integer) break;

    // only valid integers should be interpreted as arguments
    if (not is_integer and (cfg.kind == ArgKind::Integer or cfg.kind == ArgKind::IntegerArray))
    {
      throw RuntimeException("{} does not accept string arguments", cfg.name);
    }
  }

  arg.found = true;

  switch (cfg.kind)
  {
  case ArgKind::Null:
    if (arg.count)
    {
      throw RuntimeException("{} does not take an argument", cfg.name);
    }
    break;

  case ArgKind::Integer:
    if (arg.count == 0)
    {
      if (cfg.default_value)
      {
        CLI_ParseIntArg(cfg, arg.integer, cfg.default_value);
        break;
      }
      throw RuntimeException("{} requires an integer argument", cfg.name);
    }

    if (arg.count > 1)
    {
      throw RuntimeException("{} takes only one argument", cfg.name);
    }
    CLI_ParseIntArg(cfg, arg.integer, arg_vector[argv_i + 1]);
    break;

  case ArgKind::String:
    if (arg.count == 0)
    {
      if (cfg.default_value)
      {
        arg.string = cfg.default_value;

        break;
      }

      throw RuntimeException("{} requires a string argument", cfg.name);
    }

    if (arg.count > 1)
    {
      throw RuntimeException("{} takes only one argument", cfg.name);
    }
    CLI_ParseStringArg(cfg, arg.string, arg_vector[argv_i + 1]);
    break;

  case ArgKind::IntegerArray:
    CLI_ValidateArrayArg(cfg, arg);
    arg.integer_list.reserve(arg.count);
    for (size_t i = argv_i; i < argv_i + arg.count; ++i)
    {
      CLI_ParseIntArg(cfg, arg.integer_list[i - argv_i], arg_vector[i + 1]);
    }
    break;

  case ArgKind::StringArray:
    CLI_ValidateArrayArg(cfg, arg);
    arg.string_array.reserve(arg.count);
    for (size_t i = argv_i; i < argv_i + arg.count; ++i)
    {
      CLI_ParseStringArg(cfg, arg.string_array[i - argv_i], arg_vector[i + 1]);
    }
    break;
  }
}

void CLI::ParseCommandLineArgs(size_t argc, char **argv)
{
  arg_count = argc;
  arg_vector = argv;

  for (size_t argv_i = arg_count - 1; argv_i > 0; --argv_i)
  {
    int x;
    bool is_integer = sscanf(arg_vector[argv_i], "%d", &x);

    if (arg_vector[argv_i][0] == '-' && !is_integer)
    {
      size_t i = 0;

      for (; i < Index(ArgID::MAX); ++i)
      {
        ArgConfig &cfg = arg_cfg[i];

        if (StringCaseCmp(cfg.name, arg_vector[argv_i]) || (cfg.alias && StringCaseCmp(cfg.alias, arg_vector[argv_i])))
        {
          if (arg_value[i].found)
          {
            PrintLine(Log::WARN, "[{}]: ignoring duplicate argument {}", __func__, cfg.name);
          }
          else
          {
            CLI_ParseArg(cfg, arg_value[i], argv_i);
          }
          break;
        }
      }

      if (i == Index(ArgID::MAX))
      {
        throw RuntimeException("Unknown command line option {}\n", arg_vector[argv_i]);
      }
    }
  }
}

void CLI::UpdateIntArg(ArgID arg_id, const char *param)
{
  const auto id = Index(arg_id);
  arg_value[id].count = 1;
  arg_value[id].found = true;
  CLI_ParseIntArg(arg_cfg[id], arg_value[id].integer, param);
}

void CLI::UpdateStringArg(ArgID arg_id, const char *param)
{
  const auto id = Index(arg_id);
  arg_value[id].count = 1;
  arg_value[id].found = true;
  CLI_ParseStringArg(arg_cfg[id], arg_value[id].string, param);
}

void CLI::AppendStringArg(ArgID arg_id, const char *param)
{
  const auto id = Index(arg_id);

  if (arg_cfg[id].kind == ArgKind::String)
  {
    CLI::UpdateStringArg(arg_id, param);
    return;
  }

  arg_value[id].count += 1;
  arg_value[id].found = true;
  arg_value[id].string_array.resize(arg_value[id].count);

  CLI_ParseStringArg(arg_cfg[id], arg_value[id].string_array[arg_value[id].count - 1], param);

  CLI_ValidateArrayArg(arg_cfg[id], arg_value[id]);
}

ArgData *CLI::Arg(ArgID id)
{
  return &arg_value[Index(id)];
}

void CLI::UpdateFlag(ArgID id, bool found)
{
  arg_value[Index(id)].found = found;
}

bool CLI::Flag(ArgID id)
{
  return arg_value[Index(id)].found;
}

size_t CLI::SimpleIntArg(ArgID id)
{
  if (arg_value[Index(id)].found)
  {
    return arg_value[Index(id)].integer;
  }

  return 0;
}

void CLI::PrintArgHelp(void)
{
  PrintLine(Log::NORMAL, "Command Line Arguments:\n");

  for (const auto &cfg : arg_cfg)
  {
    if (cfg.alias)
    {
      PrintLine(Log::NORMAL, "  {} / {}:", cfg.name, cfg.alias);
    }
    else
    {
      PrintLine(Log::NORMAL, "  {}:", cfg.name);
    }

    PrintLine(Log::NORMAL, "    {}", cfg.description);
    if (cfg.default_value) PrintLine(Log::NORMAL, "    Default: {}", cfg.default_value);
    PrintLine(Log::NORMAL, "");
  }
}
