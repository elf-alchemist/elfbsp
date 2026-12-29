# Command Line Interface

ELFBSP is a command-line tool.
The output to the terminal is fairly terse, but greater verbosity can be enabled.
Generally all the maps in a wad will processed, but this can be limited to a specific set.

## Basic Usage

The simplest possible operation will rebuild nodes in all of the maps in a provided WAD:
```bash
elfbsp example.wad
```

## Output separate file
The following will rebuild all of the nodes in a separate copy of the provided WAD:
```bash
elfbsp example1.wad --output example2.wad
```

## Specific maps
To build only certain maps' nodes, the following option is available:
```bash
elfbsp example.wad --map MAP01
elfbsp example.wad --map MAP01,MAP03,MAP07 # multiple maps can be provided via comma-separation
elfbsp example.wad --map MAP10-MAP11       # or via a hyphen-separated range
elfbsp example.wad --map MAP04,MAP22-MAP25 # or you may combine both
```

## Exit Codes

- 0 if OK.
- 1 if nothing was built (no matching maps).
- 2 if one or more maps failed to build properly.
- 3 if a fatal error occurred.

## Documentation

### General options

#### `-v --verbose`
Produces more verbose output to the terminal.
Some warnings which are normally hidden (except for a final tally) will be shown when enabled.

#### `-f --fast`
For BSP building, enables a faster method for selecting partition lines.
On large maps this can be significantly faster, however the BSP tree may not be as good.
For REJECT and GL_PVS building, skips visibility checks altogether, and simply uses island grouping.

#### `-m --map  NAME(s)`
Specifies one or more maps to process. All other maps will be skipped (not touched at all).
The same set of maps applies to every given wad file. The default behavior is to process every map in the wad.

Map names must be the lump name, like "MAP01" or "E2M3", and cannot be abbreviated.
A range of maps can be specified using a hyphen, such as "MAP04-MAP07".
Several map names and/or ranges can be given, using commas to separate them, such as "MAP01,MAP03,MAP05".

NOTE: spaces cannot be used to separate map names.

#### `--assume-map-format`
Forces the map format detector to choose one of the ambiguious Doom map formats.
This is the ultimate "I know what I'm doing" button.
The auto-detector is good enough to work by itself, but with this it is trusting your judgement.
Supported values as follows:
* 0 -> Doom
* 1 -> PSX Doom
* 2 -> PSX Final Doom

#### `--no-effects`
Prevents the application of build time [special effects](./special_effects.md), causing them to be ignored.

#### `-o --output  FILE`
This option is provided *only* for compatibility with existing node builders.
It causes the input file to be copied to the specified file, and that file is the one processed.
This option *cannot* be used with multiple input files.

#### `-h --help`
Displays a brief help screen, then exits.

#### `--version`
Displays the version of ELFBSP, then exits.

#### `--debug-blockmap` `--debug-reject` `--debug-pvs` `--debug-load` `--debug-bsp` `--debug-walltips` `--debug-polyobj` `--debug-overlaps` `--debug-picknode` `--debug-split` `--debug-cutlist` `--debug-builder` `--debug-sorter` `--debug-subsec` `--debug-wad`
Debugging utilities to display runtime information.
Any permutation of the above list is valid, though the output will become hard and harder to read.
It is recommended to use as few as needed at once.

### BSP building options

#### `-t --type <0...5>`
Forces a specific BSP tree lump format at build time for the Doom & Hexen map formats.
Only DoomBSP and DeePBSPV4 are support in Doom 64 map format.
Only XGL3 is supported on UDMF map format.
In case of overflow from the DoomBSP format, ELFBSP will automatically promote to DeePBSPV4.
The default is 2, using ZDBSP's XNOD.
Supported formats are as follows:
* 0 -> DoomBSP
* 1 -> DeePBSPV4
* 2 -> XNOD (default)
* 3 -> XGLN
* 4 -> XGL2
* 5 -> XGL3

#### `--glbsp-type`
Forces a specific GLBSP tree lump format at build time for the Doom & Hexen map formats.
Not applicable to the Doom 64 map format or UDMF.
In case of overflow of the V2 format, ELFBSP will automatically promote to V5.
The V1 variant is currently not support due to technical limits
The default is 0, using none.
Supported formats are as follows:
* 0 -> None (Default)
* 1 -> V1
* 2 -> V2
* 3 -> V3
* 4 -> V4
* 5 -> V5

#### `--compress`
Forces all relevant lump formats to use their compressed variants, instead of the normal uncompressed ones.
That is to say, write ZNOD in place of XNOD, write ZGLN in place of XGLN, etc.

#### `-p, --polyobj`
Use Hexen's original polyobject editor numbers (3000, 3001, 3002), instead of ZDoom's polyobject editor numbers (9300, 9301, 9302, 9303).

#### `-c --cost  <1...32>`
Sets the cost for making seg splits. The value is a number between 1 and 32. The default value is 11.
Larger values try to reduce the number of seg splits, whereas smaller values produce more balanced BSP trees.

NOTE: this option has little effect when the --fast option is enabled.

#### `--analysis-bsp`
Generates CSV files containing multiple builds of the input maps, used for data visualization purposes.
"Multiple builds" refers to re-building each map across every valid "split cost" value, from 1 to 32.

#### `--skip-bsp`
Skips building the BSP tree lumps altogether if it is already present on the map.

### BLOCKMAP building options

#### `--bmap <0...1>`
Forces the use of a specific blockmap lump at build time, for all supported map formats.
In case of overflow from the DoomBSP format, ELFBSP will automatically promote to XBM1.
The default is 0, using the vanilla format.
* 0 -> DoomBSP (default)
* 1 -> XBM1

#### `--bmap-zero`
Skips adding the zero line index to all block lists on the blockmap.
This helps save on space for vanilla maps, is thus useless on MBF21 projects.
It is actively harmful on Boom & MBF compatibility settings, as those two are instructed to skip the first element on a blocklist, being in assumption that it is always a zero.

#### `--analysis-bmap`
Generates CSV files containing multiple builds of the input maps, used for data visualization purposes.
"Multiple builds" refers to re-building each blockmap over 128x128 offsets subtracted from the (x,y) origin.
This also makes the actual final map build use the best offset pair, should that pair yield a lump size under vanilla limits.

#### `--skip-bmap`
Skips building the BLOCKMAP lump altogether if it is already present on the map.

### REJECT building options

#### `--skip-reject`
Skips building the REJECT lump altogether if it is already present on the map.
