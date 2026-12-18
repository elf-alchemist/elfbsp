//------------------------------------------------------------------------------
//
//  ELFBSP -- WAD Reading / Writing
//
//------------------------------------------------------------------------------
//
//  Copyright 2025-2026 Guilherme Miranda
//  Copyright 2001-2018 Andrew Apted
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

#include "wad.hpp"
#include "core.hpp"

#include <cstdio>
#include <string_view>

//------------------------------------------------------------------------
//  Utilities
//------------------------------------------------------------------------

//
// BINARY MAP FORMAT:
//   Apart from changes in the actual binary structures themselves, these are the externally visible lump names.
//
// There are 11 lumps in the Doom map format:
//   things, linedefs, sidedefs, segs, subsectors, nodes, vertices, sectors, reject, blockmap
//
// The Hexen map format adds two after the standard 11 lumps:
//   behavior, scripts
//
// The Doom 64 map adds four after the standard 11 lumps:
//   leafs, lights, macros, scripts
//
// There are up to 6 GlBsp lumps:
//   label, gl_vert, gl_nodes, gl_ssect, gl_segs, gl_pvs [historically optional]
//
// There are 6 Dlight lumps:
//   label, cells, sunlight, surfaces, uv coords, lightmaps
//

static constexpr uint32_t MAX_LUMPS_IN_A_LEVEL = 21;

static std::string_view format_name[] = {"ERROR", "Doom Format", "Hexen Format", "Doom64 Format", "UDMF"};

constexpr uint32_t HAS_THINGS = BIT(0);
constexpr uint32_t HAS_LINEDEFS = BIT(1);
constexpr uint32_t HAS_SIDEDEFS = BIT(2);
constexpr uint32_t HAS_VERTEXES = BIT(3);
constexpr uint32_t HAS_SECTORS = BIT(4);

constexpr uint32_t HAS_REQUIRED_LUMPS = HAS_THINGS | HAS_LINEDEFS | HAS_SIDEDEFS | HAS_VERTEXES | HAS_SECTORS;

static uint32_t WhatLevelPart(const std::string_view name)
{
  if (name == "THINGS") return HAS_THINGS;
  if (name == "LINEDEFS") return HAS_LINEDEFS;
  if (name == "SIDEDEFS") return HAS_SIDEDEFS;
  if (name == "VERTEXES") return HAS_VERTEXES;
  if (name == "SECTORS") return HAS_SECTORS;

  return 0;
}

//------------------------------------------------------------------------
//  WAD Reading Interface
//------------------------------------------------------------------------

WadIO::WadIO(const std::string &in_file, const std::string &out_file)
{
  // Input stuff
  this->read_file.open(in_file, std::ios::binary);
  if (this->read_file.fail())
  {
    throw RuntimeException("Could not open input file");
  }

  this->SafeRead(&this->read_header, sizeof(this->read_header));
  if (this->read_header.ident[0] != 'I'    // check for IWADs (base game resources)
      && this->read_header.ident[0] != 'P' // or PWADs (additional/modded resources)
      && this->read_header.ident[1] != 'W' //
      && this->read_header.ident[2] != 'A' //
      && this->read_header.ident[3] != 'D')
  {
    this->read_file.close();
    throw RuntimeException("Input file is not a wad");
  }

  const auto num_entries = GetLittleEndian(this->read_header.num_entries);
  const auto dir_start = GetLittleEndian(this->read_header.dir_start);

  this->read_file.seekg(dir_start);
  if (this->read_file.fail())
  {
    throw RuntimeException("Could not read wad directory");
  }

  this->read_directory.resize(static_cast<size_t>(num_entries));
  this->SafeRead(this->read_directory.data(), this->NumLumps() * sizeof(WadLump));

  for (size_t i = 0; i < this->NumLumps(); ++i)
  {
    this->read_directory[i].pos = GetLittleEndian(this->read_directory[i].pos);
    this->read_directory[i].size = GetLittleEndian(this->read_directory[i].size);
  }

  // Output stuff
  this->write_file.open(out_file, std::ios::binary);
  if (this->write_file.fail())
  {
    throw RuntimeException("Could not open output file");
  }

  this->write_header.ident[0] = this->read_header.ident[0];
  this->write_header.ident[1] = this->read_header.ident[1];
  this->write_header.ident[2] = this->read_header.ident[2];
  this->write_header.ident[3] = this->read_header.ident[3];
  this->write_header.num_entries = 0;
  this->write_header.dir_start = 0;

  this->SafeWrite(&this->write_header, sizeof(this->write_header));
}

void WadIO::WriteDirectory()
{
  // Output stuff
  const auto num_entries = GetLittleEndian(IndexToUInt(this->write_directory.size()));
  const auto dir_start = GetLittleEndian(static_cast<uint32_t>(this->write_file.tellp()));

  this->SafeWrite(this->write_directory.data(), sizeof(WadLump) * this->write_directory.size());

  this->write_file.seekp(sizeof(char[4]));
  this->SafeWrite(&num_entries, sizeof(num_entries));
  this->SafeWrite(&dir_start, sizeof(dir_start));

  this->directory_written = true;
}

// call only after seeking
void WadIO::SafeRead(void *buffer, size_t size)
{
  this->read_file.read(static_cast<char *>(buffer), static_cast<std::streamsize>(size));

  if (this->read_file.fail())
  {
    throw RuntimeException("Failed to read");
  }
}

size_t WadIO::NumLumps() const
{
  return this->read_directory.size();
}

std::string_view WadIO::LumpName(size_t lump_index) const
{
  SYS_ASSERT(lump_index < this->NumLumps());
  const char *name = this->read_directory[lump_index].name;
  return {name, strnlen(name, 8)};
}

bool WadIO::IsLevelLump(size_t lump_index) const
{
  SYS_ASSERT(lump_index < this->NumLumps());
  const std::string_view name = this->LumpName(lump_index);
  if (name == "SEGS") return true;
  if (name == "SSECTORS") return true;
  if (name == "NODES") return true;
  if (name == "REJECT") return true;
  if (name == "BLOCKMAP") return true;
  if (name == "BEHAVIOR") return true;
  if (name == "SCRIPTS") return true;
  if (name == "LEAFS") return true;
  if (name == "LIGHTS") return true;
  if (name == "MACROS") return true;

  return WhatLevelPart(name) != 0;
}

bool WadIO::IsLevelTextmapFormat(size_t lump_index) const
{
  if (lump_index + 1 >= this->NumLumps())
  {
    return false;
  }

  return (UL_TEXTMAP == this->LumpName(lump_index + 1));
}

bool WadIO::IsLevel(size_t lump_index) const
{
  SYS_ASSERT(lump_index < this->NumLumps());

  // check for UDMF levels
  if (this->IsLevelTextmapFormat(lump_index))
  {
    if (HAS_BIT(config.debug, DEBUG_WAD))
    {
      PrintLine(Log::DEBUG, "[{}] Detected level: {} (UDMF) [Index: {}]", __func__, this->LumpName(lump_index), lump_index);
    }
    return true;
  }

  uint32_t required_lumps = 0;
  for (size_t i = 1; i < MAX_LUMPS_IN_A_LEVEL; ++i)
  {
    // Haven't found all required lumps yet? Out
    if (lump_index + i >= this->NumLumps()) break;
    // Not map lump? Also out
    if (!this->IsLevelLump(lump_index + i)) break;
    // Check if this lump is a required level part
    required_lumps |= WhatLevelPart(this->LumpName(lump_index + i));
  }

  // Have found all required lumps?
  if (HAS_ALL(required_lumps, HAS_REQUIRED_LUMPS))
  {
    if (HAS_BIT(config.debug, DEBUG_WAD))
    {
      const auto format = static_cast<size_t>(this->LevelFormat(lump_index));
      PrintLine(Log::DEBUG, "[{}] Detected level: {} ({}) [Index: {}]", __func__, this->LumpName(lump_index),
                format_name[format].data(), lump_index);
    }
    return true;
  }
  else
  {
    return false;
  }
}

MapFormat WadIO::LevelFormat(size_t lump_index) const
{
  // UDMF maps can contain BEHAVIOR or MACROS
  // check exclusively TEXTMAP
  if (this->IsLevelTextmapFormat(lump_index))
  {
    return MapFormat::UDMF;
  }

  if (this->LevelHasLump(lump_index, "BEHAVIOR"))
  {
    return MapFormat::Hexen;
  }

  if (this->LevelHasLump(lump_index, "LIGHTS") && this->LevelHasLump(lump_index, "MACROS"))
  {
    return MapFormat::Doom64;
  }

  return MapFormat::Doom;
}

size_t WadIO::LevelLastLump(size_t lump_index) const
{
  size_t count = 1;

  // UDMF level?
  if (this->IsLevelTextmapFormat(lump_index))
  {
    while (count < MAX_LUMPS_IN_A_LEVEL              //
           && lump_index + count < this->NumLumps()) //
    {
      if (UL_ENDMAP == this->LumpName(lump_index + count))
      {
        count++;
        break;
      }

      count++;
    }
  }
  else // all other binary formats
  {
    while (count < MAX_LUMPS_IN_A_LEVEL              //
           && lump_index + count < this->NumLumps()  //
           && this->IsLevelLump(lump_index + count)) //
    {
      count++;
    }
  }

  return lump_index + count - 1;
}

// returns a lump index, NO_INDEX if not found
size_t WadIO::LevelLookupLump(size_t lump_index, std::string_view name) const
{
  const size_t finish = this->LevelLastLump(lump_index);

  for (size_t k = lump_index + 1; k <= finish; k++)
  {
    SYS_ASSERT(k < this->NumLumps());

    if (name == this->LumpName(k))
    {
      return k;
    }
  }

  return NO_INDEX; // not found
}

bool WadIO::LevelHasLump(size_t lump_index, std::string_view name) const
{
  return this->LevelLookupLump(lump_index, name) != NO_INDEX;
}

//
// Handle GlBsp Lumps
//
std::string WadIO::GlBspHeaderName(size_t lump_index) const
{
  SYS_ASSERT(lump_index < this->NumLumps());
  auto map_name = this->LumpName(lump_index);
  if (map_name.size() > 5)
  {
    return std::string(GL_LEVEL);
  }
  else
  {
    return std::string("GL_").append(map_name);
  }
}

bool WadIO::IsGlBspLump(size_t lump_index) const
{
  if (lump_index >= this->NumLumps()) return false;
  auto name = this->LumpName(lump_index);
  return (name == GL_VERT     //
          || name == GL_SEGS  //
          || name == GL_SSECT //
          || name == GL_NODES //
          || name == GL_PVS); //
}

size_t WadIO::GlBspLastLump(size_t lump_index) const
{
  size_t gl_lump = lump_index;                               // starting at glbsp header count all relevant lumps
  for (size_t i = lump_index + 1; i < this->NumLumps(); i++) // all because gl_pvs was an optional extension added later
  {                                                          // header can also have differing names
    if (!this->IsGlBspLump(i)) break;                        //
    gl_lump++;                                               //
  }
  return gl_lump;
}

//
// Handle DLight Lumps
//
std::string WadIO::DLightHeaderName(size_t lump_index) const
{
  SYS_ASSERT(lump_index < this->NumLumps());
  auto map_name = this->LumpName(lump_index);
  if (map_name.size() > 5)
  {
    return std::string(LM_LEVEL);
  }
  else
  {
    return std::string("LM_").append(map_name);
  }
}

bool WadIO::IsDLightLump(size_t lump_index) const
{
  if (lump_index >= this->NumLumps()) return false;
  auto name = this->LumpName(lump_index);
  return (name == LM_CELLS      //
          || name == LM_SUN     //
          || name == LM_SURFS   //
          || name == LM_TXCRD   //
          || name == LM_LMAPS); //
}

size_t WadIO::DLightLastLump(size_t lump_index) const
{
  size_t lm_lump = lump_index;                               // starting at DLight header count all relevant lumps
  for (size_t i = lump_index + 1; i < this->NumLumps(); i++) //
  {                                                          //
    if (!this->IsDLightLump(i)) break;                       //
    lm_lump++;                                               //
  }
  return lm_lump;
}

//
// Write operations
//
void WadIO::SafeWrite(const void *buffer, size_t size)
{
  if (this->directory_written)
  {
    throw RuntimeException("Attempted to write to a finalized wad.");
  }

  this->write_file.write(static_cast<const char *>(buffer), static_cast<std::streamsize>(size));

  if (this->write_file.fail())
  {
    throw RuntimeException("Failed to write. Check that this directory is writable and that you have enough free disk space.");
  }
}

void WadIO::CreateEmptyLump(std::string_view name)
{
  WadLump lump;
  CopyLumpCString(lump.name, name.data());
  lump.pos = GetLittleEndian(static_cast<int32_t>(this->write_file.tellp()));
  lump.size = 0;
  this->write_directory.push_back(lump);
}

void WadIO::WriteLump(std::string_view name, const void *data, size_t size)
{
  WadLump lump;
  CopyLumpCString(lump.name, name.data());
  lump.pos = GetLittleEndian(static_cast<int32_t>(this->write_file.tellp()));
  lump.size = IndexToInt(size);
  this->write_directory.push_back(lump);
  this->SafeWrite(data, size);
}

void WadIO::CopyLump(size_t index)
{
  auto lump = this->ReadLump<byte>(index);
  if (index < this->NumLumps())
  {
    this->WriteLump(this->LumpName(index), lump.data(), lump.size());
  }
}

void WadIO::LevelCopyLump(size_t lump, std::string_view name)
{
  this->CopyLump(this->LevelLookupLump(lump, name));
}

//
// Partial writing
//

void WadIO::StartWritingLump(std::string_view name)
{
  this->CreateEmptyLump(name);
}

void WadIO::AddToLump(const void *data, size_t len)
{
  const size_t current = this->write_directory.size() - 1;
  this->SafeWrite(data, len);
  this->write_directory[current].size += static_cast<int32_t>(len);
}

//
// Zlib compression support
//

void WadIO::Begin_Zlib()
{
  this->zlib_init = true;
  this->zout_stream.zalloc = nullptr;
  this->zout_stream.zfree = nullptr;
  this->zout_stream.opaque = nullptr;
  if (Z_OK != zng_deflateInit(&this->zout_stream, Z_DEFAULT_COMPRESSION))
  {
    throw RuntimeException("Trouble starting Zlib compression.");
  }
  this->zout_stream.next_out = this->zout_buffer;
  this->zout_stream.avail_out = sizeof(this->zout_buffer);
}

void WadIO::AddToLumpZ(const void *data, size_t length)
{
  if (!this->zlib_init)
  {
    this->AddToLump(data, length);
    return;
  }

  SYS_ASSERT(length > 0);

  this->zout_stream.next_in = static_cast<const byte *>(data);
  this->zout_stream.avail_in = IndexToUInt(length);

  while (this->zout_stream.avail_in > 0)
  {
    if (Z_OK != zng_deflate(&this->zout_stream, Z_NO_FLUSH))
    {
      throw RuntimeException("Trouble Zlib compressing {} bytes.", length);
    }

    if (this->zout_stream.avail_out == 0)
    {
      this->AddToLump(this->zout_buffer, sizeof(this->zout_buffer));

      this->zout_stream.next_out = this->zout_buffer;
      this->zout_stream.avail_out = sizeof(this->zout_buffer);
    }
  }
}

void WadIO::Finish_Zlib()
{
  SYS_ASSERT(this->zout_stream.avail_out > 0);
  size_t left_over;
  this->zlib_init = false;

  this->zout_stream.next_in = Z_NULL;
  this->zout_stream.avail_in = 0;

  while (true)
  {
    const int32_t err = zng_deflate(&this->zout_stream, Z_FINISH);

    if (err == Z_STREAM_END) break;

    if (err != Z_OK)
    {
      throw RuntimeException("Trouble finishing Zlib compression.");
    }

    if (this->zout_stream.avail_out == 0)
    {
      this->AddToLump(&this->zout_buffer, sizeof(this->zout_buffer));

      this->zout_stream.next_out = this->zout_buffer;
      this->zout_stream.avail_out = sizeof(this->zout_buffer);
    }
  }

  left_over = sizeof(zout_buffer) - zout_stream.avail_out;

  if (left_over > 0) this->AddToLump(zout_buffer, left_over);

  zng_deflateEnd(&zout_stream);
}
