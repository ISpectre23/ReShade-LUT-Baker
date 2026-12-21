<p align="center">
  <picture>
    <source media="(prefers-reduced-motion: reduce) and (prefers-color-scheme: dark)" srcset="docs/images/lockup-horizontal-dark.svg">
    <source media="(prefers-reduced-motion: reduce)" srcset="docs/images/lockup-horizontal-light.svg">
    <source media="(prefers-color-scheme: dark)" srcset="docs/images/lockup-horizontal-dark-animated.svg">
    <source media="(prefers-color-scheme: light)" srcset="docs/images/lockup-horizontal-light-animated.svg">
    <img alt="ReShade LUT Baker" src="docs/images/lockup-horizontal-light-animated.svg" width="600">
  </picture>
</p>

<p align="center"><i>What you see is what you bake.</i></p>

ReShade LUT Baker is a ReShade add-on that bakes the color grading of the techniques you select into a 3D LUT. Set up your grading in ReShade, pick the techniques, and export a single LUT file that reproduces them.

It exports standard CUBE and PNG files, plus native LUTs for supported games.

The bake runs the techniques on a neutral color grid in floating point, in ReShade's real execution order. It replaces the usual manual workflow (neutral LUT, screenshot, external converter) and its 8-bit limit with a direct floating-point export. Your preset is never saved or changed.

## Features

- Exports CUBE (`.cube`) and PNG (`.png`) LUTs.
- Also writes native LUTs for Monster Hunter Rise (`.tex.28`) and Monster Hunter Wilds (`.tex.241106027`).
- Can save CUBE and PNG straight to a folder in ReShade's texture search paths.
- Bakes several techniques together, in the order ReShade runs them.
- Bakes disabled techniques too, without leaving them enabled.
- Keeps unsaved shader parameters, technique states and order intact during the bake.
- Bakes in 32-bit float when the renderer allows it, with 16-bit float as a fallback.
- Never overwrites an existing file without asking.
- Includes a GPU identity test and offline validation tools.

## What can be baked

A 3D LUT maps one RGB color to another. It can capture any technique whose output depends only on the color of the input pixel: color grading, tone curves, saturation, white balance and similar.

It cannot capture techniques that depend on anything else:

- screen position, resolution or aspect ratio (vignette, lens effects)
- neighboring pixels (sharpening, blur, bloom, chromatic aberration)
- depth, motion or scene geometry
- previous frames or time
- random noise, film grain or dithering

The baker does not check this for you. Compare the exported LUT against the original techniques before relying on it.

## Requirements

- Windows x64
- ReShade 6.8.0 or newer, with full add-on support
- ReShade's Performance mode turned off when baking techniques

The add-on is built against ReShade 6.8.0 (add-on API 20). Newer versions should work while they stay API-compatible. Older versions are not supported.

## Installation

1. Download or [build](BUILDING.md) `ReShadeLUTBaker.addon64`.
2. Copy it next to the game's ReShade DLL, normally the folder of the game executable.
3. Start the game and open ReShade's **Add-ons** tab.
4. Check that **ReShade LUT Baker** is listed.

If it is missing, check `ReShade.log` and make sure your ReShade build supports add-ons.

## Usage

1. Set up your grading techniques and their parameters in ReShade.
2. Open **Add-ons > ReShade LUT Baker**.
3. Under **Techniques**, select the techniques to bake. They are listed in ReShade's execution order, and the **Active** dot shows which ones are enabled.
4. Under **Output**, choose the format and its options.
5. Optionally type a **File name**. If you leave it empty, the file is named with the date and time.
6. Press the bake button. Its label shows what will be written, for example **Bake 3 techniques - CUBE 64x64x64**.

**Select active** selects exactly the techniques that are enabled in ReShade. **Clear** deselects everything, and **Refresh** reloads the list.

While a bake runs, the settings are locked and a progress bar shows the current step. **Cancel export** works until the file starts being written. The **Result** section shows the file, any warnings and the available checks.

With nothing selected, the button exports an identity LUT (no color change) and reports how accurately the GPU reproduced it. For Wilds it becomes **Export Wilds Neutral** and writes the game's Neutral LUT instead.

If you cancel a bake or it times out while ReShade is still loading effects, exports stay locked until your settings are confirmed. Once effects finish loading, select **Check settings**: exports unlock if the preset, shader parameters, technique states and order match the backup. If the check fails, use **Reload** on ReShade's **Home** tab. Reloading can discard unsaved changes.

## Output formats

Files are written to `LUT_Bakes` inside ReShade's base folder by default. If a file with the same name already exists, the baker asks first: **Keep both** adds a suffix such as `_001` and **Replace file** overwrites the old file.

For CUBE and PNG, turn on **Save to texture search path** under **Destination** to save straight to a folder in ReShade's texture search paths. If there are several, choose one under **Search path**. Without this option, copy the file from `LUT_Bakes` to one of those folders, or add `LUT_Bakes` to the texture search paths.

ReShade loads a new or replaced file only after you reload effects. If two search paths hold a file with the same name, it loads the one in the earlier path.

| Format | LUT size | Precision | Values outside 0-1 |
| --- | --- | --- | --- |
| CUBE (`.cube`) | 16³, 32³, 64³ (default), 128³ or custom from 2 to 128 | Float | Kept |
| PNG (`.png`) | 16³, 32³, 64³ or 128³ | 8-bit (default) or 16-bit | Rejected, or clamped with **Clamp to 0-1** |

The size is the number of points per color axis. 64³ is a good default; 128³ has eight times as many samples and is rarely needed. The native game formats are described in their guides, listed under [Game support](#game-support).

### CUBE

Each file also records the baked technique order, version and buffer information as comments. Choose CUBE when you need float precision or values outside 0-1.

To load a CUBE file in ReShade, use a shader that reads the format, such as `CubeLUT3D.fx` from [BX-Shade](https://github.com/liuxd17thu/BX-Shade), which the ReShade installer can install. Set the file name and size in the shader.

```hlsl
#define SOURCE_CUBELUT3D_FILE "MyGrade.cube"
#define CUBE_3D_SIZE 64
```

`CUBE_3D_SIZE` must match the size of the exported LUT.

### PNG

PNG stores the LUT as an image, in one of two layouts:

| Size | Horizontal strip | Square tiles |
| --- | --- | --- |
| 16³ | 256 × 16 | 64 × 64 |
| 32³ | 1024 × 32 | Not available |
| 64³ | 4096 × 64 | 512 × 512 |
| 128³ | 16384 × 128 | Not available |

The shader or application that reads the file must support the same layout and size. Square tiles is not the Hald layout.

To load a Horizontal strip with the standard `LUT.fx`, set the file name and tile dimensions in the shader.

```hlsl
#define fLUT_TextureName "MyGrade.png"
#define fLUT_TileSizeXY 64
#define fLUT_TileAmount 64
```

`fLUT_TileSizeXY` and `fLUT_TileAmount` must both match the size of the exported LUT.

ReShade 6.8.0 loads PNG files as 8-bit, so a 16-bit export only adds precision in applications that read 16-bit PNG.

## Game support

Besides CUBE and PNG, the add-on writes the native LUT format of these games. Each guide covers how to grade, bake and load the LUT in that game, and the format itself.

| Game | Format | Status | Guide |
| --- | --- | --- | --- |
| Monster Hunter Rise | `.tex.28` | Supported | [MONSTER_HUNTER_RISE.md](docs/MONSTER_HUNTER_RISE.md) |
| Monster Hunter Wilds | `.tex.241106027` | Supported | [MONSTER_HUNTER_WILDS.md](docs/MONSTER_HUNTER_WILDS.md) |

The add-on never modifies the game. Each game needs its own grading setup, so read its guide before baking for it.

## Limitations

- The bake runs on an offscreen floating-point target, not on the game image. Shaders that depend on the buffer size, format or color space (`BUFFER_*`), or on sRGB conversion, can behave differently from gameplay, especially in HDR.
- A shader that cannot compile for that target cannot be baked. The export stops with an error and nothing is written.
- Other add-ons that react to effect rendering events can alter the bake.
- Dynamic shader inputs such as time or frame count are not frozen.
- Duplicate effect and technique names can prevent a grading bake. Remove duplicate effect files or search paths, then reload effects.

## Building and validation

See [BUILDING.md](BUILDING.md) for build commands, tests and the offline validation tools.

## License

ReShade LUT Baker is released under the [MIT License](LICENSE), which also includes the third-party notices.

The ReShade LUT Baker name and logo are not covered by this license. You may use them to refer or link to this project, but not to present a modified version as the original or to suggest that it is endorsed by the author.
