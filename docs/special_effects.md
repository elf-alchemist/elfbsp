# Build-time special effects
When moving from effect-less node builders to ELFBSP, it is important to consider the use of the following special effects on lines and sectors.
If you particular level editor is old and does not support the bulk-updating of line tags, you can pass the `--no-effects` CLI flag to turn them off.

## Doom map format
Line tags of value $900 \leq x \leq 999$ are considered "precious" and will not trigger a segment split, unless all other options are exhausted.
This is used to protect deep water and invisible lifts/stairs from being messed up accidentally by splits

| Line Tag | Supported in ELFBSP? | Description |
|----------|----------------------|-------------|
| 997      | :heavy_check_mark:   | Forcibly block the reject table from "seeing" through this two-sided line. |
| 998      | :heavy_check_mark:   | Do not render segments for this linedef. |
| 999      | :heavy_check_mark:   | Do not add this linedef to the blockmap. |

| Line Special | Supported in ELFBSP? | Description |
|--------------|----------------------|-------------|
|   48         | :x:                  | The tag number will determine left scrolling speed by creating additional dummy linedefs as needed. |
|   85         | :x:                  | The tag number will determine right scrolling speed by creating additional dummy linedefs as needed. |
| 1048         | :x:                  | Remote, tagged left scroll. Speed also determined by tag value (modulo 100) creating dummy linedefs. |
| 1049         | :x:                  | Remote, tagged right scroll. Speed also determined by tag value (modulo 100) creating dummy linedefs. |
| 1078         | :x:                  | Change start vertex of all tagged lines to be the same as this line. Makes line non-render, and copies sidedefs. |
| 1079         | :x:                  | Change end vertex of all tagged lines to be the same as this line. Makes line non-render, and copies sidedefs. |
| 1080         | :heavy_check_mark:   | Increment segment angle by degrees defined in line tag. |
| 1081         | :heavy_check_mark:   | Set segment angle to degrees defined in line tag. |
| 1082         | :heavy_check_mark:   | Increment segment angle to BAM defined in line tag. |
| 1083         | :heavy_check_mark:   | Set segment angle to BAM defined in line tag. |
| 1084         | :heavy_check_mark:   | Do not render segment for this linedef on the front/right side. |
| 1085         | :heavy_check_mark:   | Do not render segment for this linedef on the back/left side. |
| 1086         | :heavy_check_mark:   | Do not render segment for this linedef on either sides. |
| 1087         | :heavy_check_mark:   | Do not split segment for this line. |
| 1088         | :x:                  | Change associated segment's target linedef via current linedef's tag. |

## Hexen map format

| #   | Name | Arg1 | Arg2 | Arg3 | Arg4 | Arg5 | Supported in ELFBSP? | Description |
|-----|------|------|------|------|------|------|----------------------|-------------|
| 108 | `BSP_SpecialEffects` | Do Not Add To Blockmap (boolean) | Do Not Split Seg (boolean) | Do Not Render Back Seg (boolean) | Do Not Render Front Seg (boolean) | Block reject line-of-sight checks (boolean) | :heavy_check_mark:   | Apply special effects during the BSP tree building process, must be otherwise ignored by ports. |

## Doom 64 map format

| Line Flag                                            | Supported in ELFBSP? | Description |
|------------------------------------------------------|----------------------|-------------|
| "Merge sides"                                        | :x:                  | Force sidedef merging/compression |
| "No Blockmap"                                        | :heavy_check_mark:   | Do not add this linedef to the blockmap |
| "Never show on automap" AND "Always show on automap" | :heavy_check_mark:   | Do not add this linedef to the blockmap |

| Sector Special | Supported in ELFBSP? | Description |
|----------------|----------------------|-------------|
| 666            | :heavy_check_mark:   | Blocks visibility from other sectors in REJECT. Makes enemies blind to players in it. |

## UDMF

Currently no special effects are supported on the UDMF format.
