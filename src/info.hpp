//------------------------------------------------------------------------------
//
//  ELFBSP
//
//------------------------------------------------------------------------------
//
//  Copyright 2026 Guilherme Miranda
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

#include "local.hpp"
#include "node.hpp"
#include "wad.hpp"

void AnalysisSetup_BSP(std::string_view filename);
void AnalysisSetup_Blockmap(std::string_view filename);

void AnalysisGenerate_BSP(const WadIO &io, Level &level, BuilderBSP &builder);
void AnalysisGenerate_Blockmap(const WadIO &io, const Level &level, byte &best_x, byte &best_y, bool &doing_zero);

void AnalysisWrite_BSP(std::string_view filename);
void AnalysisWrite_Blockmap(std::string_view filename);
