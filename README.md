<p align="center">
  <picture>
    <source media="(prefers-color-scheme: dark)" srcset="docs/images/lockup-horizontal-dark.svg">
    <source media="(prefers-color-scheme: light)" srcset="docs/images/lockup-horizontal-light.svg">
    <img alt="ReShade LUT Baker" src="docs/images/lockup-horizontal-light.svg" width="600">
  </picture>
</p>

<p align="center"><i>What you see is what you bake.</i></p>

ReShade LUT Baker is a ReShade add-on that bakes the color grading of the techniques you select into a 3D LUT. Set up your grading in ReShade, pick the techniques, and export a single LUT file that reproduces them.

It exports standard `.cube` and PNG files, plus native LUTs for Monster Hunter Rise and Monster Hunter Wilds.

The bake runs the techniques on a neutral color grid in floating point, in ReShade's real execution order. It replaces the usual manual workflow (neutral LUT, screenshot, external converter) and its 8-bit limit with a direct floating-point export. Your preset is never saved or changed.

## Features

- Exports CUBE, PNG, Monster Hunter Rise (`.tex.28`) and Monster Hunter Wilds (`.tex.241106027`) LUTs.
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

While a bake runs, the settings are locked and a progress bar shows the current step. **Cancel export** works until the file starts being written. For Wilds, it also works while the file is being converted and checked. The **Result** section shows the file, any warnings and the available checks.

With nothing selected, the button exports an identity LUT (no color change) and reports how exactly the GPU reproduced it. Use it to test a new setup.

## Output formats

Files are written to `LUT_Bakes` inside ReShade's base folder by default. If the name already exists, the baker adds a suffix such as `_001`. For Wilds, it asks first: **Keep both** adds the suffix and **Replace file** overwrites the old file.

| Format | LUT size | Precision | Values outside 0-1 |
| --- | --- | --- | --- |
| CUBE (`.cube`) | 16³, 32³, 64³ (default), 128³ or custom from 2 to 128 | Float | Kept |
| PNG (`.png`) | 16³, 32³, 64³ or 128³ | 8-bit (default) or 16-bit | Rejected, or clamped with **Clamp to 0-1** |
| Monster Hunter Rise (`.tex.28`) | 32³, fixed | 8-bit | Rejected, or clamped with **Clamp to 0-1** |
| Monster Hunter Wilds (`.tex.241106027`) | 33³, fixed | 16-bit float | Clamped to 0-1 during conversion |

The size is the number of points per color axis. 64³ is a good default; 128³ has eight times as many samples and is rarely needed.

### CUBE

Each file also records the baked technique order, version and buffer information as comments. Choose CUBE when you need float precision or values outside 0-1.

To load a CUBE file in ReShade, use a shader that reads the format, such as `CubeLUT3D.fx` from [BX-Shade](https://github.com/liuxd17thu/BX-Shade), which the ReShade installer can install. Move the baked LUT to ReShade's `reshade-shaders\Textures` folder or add the output folder to ReShade's texture search paths, then set:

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

To load a Horizontal strip with the standard `LUT.fx`, move the baked LUT to ReShade's `reshade-shaders\Textures` folder or add the output folder to ReShade's texture search paths, then set:

```hlsl
#define fLUT_TextureName "MyGrade.png"
#define fLUT_TileSizeXY 64
#define fLUT_TileAmount 64
```

`fLUT_TileSizeXY` and `fLUT_TileAmount` must both match the size of the exported LUT.

ReShade 6.8.0 loads PNG files as 8-bit, so a 16-bit export only adds precision in applications that read 16-bit PNG.

## Game support

Besides CUBE and PNG, the add-on writes the native LUT format of these games:

| Game | Format | Status | Reference |
| --- | --- | --- | --- |
| Monster Hunter Rise | `.tex.28` | Supported | [RISE_TEX28.md](docs/RISE_TEX28.md) |
| Monster Hunter Wilds | `.tex.241106027` | Supported. Grade in SDR over Neutral | [WILDS_TEX241106027.md](docs/WILDS_TEX241106027.md) |

The add-on never modifies the game. Use a LUT manager or mod loader to apply a native LUT.

### Monster Hunter Wilds

Wilds runs its LUT through the rest of its color processing, so a look made in ReShade cannot be copied into the game as it is. The add-on converts it for you, as long as you grade over the game's CommonHDR LUT, called Neutral here. The result loads like any other Wilds LUT: with Wilds Rehydrated, loose files in `natives`, a PAK or another mod.

1. **Show Neutral.** In Wilds Rehydrated, select **Neutral** under **Color grading**. With another method, choose **Monster Hunter Wilds**, select no techniques and press **Export Wilds Neutral**, then load that file. Other ways of making the game neutral, such as turning off its color correction, have not been compared with CommonHDR and may not match.
2. **Set up the game.** Turn off HDR. Set minimum brightness to **0/20**, maximum brightness to **20/20** and middle brightness to **10/20**. These settings only matter while you grade. The brightness sliders work after the LUT, so players can use any brightness.
3. **Grade and bake.** Set up your look in ReShade while Neutral is active. Select only your grading techniques and bake. The add-on always samples your grading at 64³ and converts it to the game's 33³ format.
4. **Load it.** With **Save to Wilds Rehydrated** on, the file goes straight to the mod's custom LUT folder. Otherwise, copy it from `LUT_Bakes` to `natives\STM\wilds_rehydrated\custom_lut` in the game folder, or load it with your own method. In Wilds Rehydrated, press **Refresh custom LUTs** and select the new file. Turn off your ReShade grading so the look is not applied twice.

**Save to Wilds Rehydrated** appears when the add-on finds the mod. The add-on carries its own copy of CommonHDR and the conversion data, so it does not need to unpack anything from the game. Inside Wilds, it warns when HDR is on. It cannot see which LUT is active or read the brightness sliders, so check those yourself.

## Limitations

- The bake runs on an offscreen floating-point target, not on the game image. Shaders that depend on the buffer size, format or color space (`BUFFER_*`), or on sRGB conversion, can behave differently from gameplay, especially in HDR.
- A shader that cannot compile for that target cannot be baked. The export stops with an error and nothing is written.
- Other add-ons that react to effect rendering events can alter the bake.
- Dynamic shader inputs such as time or frame count are not frozen.
- If two effect files share the same file and technique name, they are listed as numbered instances. Check the selection again after reordering them.
- The Wilds conversion is very close, but not exact. The brightest highlights can come out slightly darker and extremely saturated colors can shift a little, because the game's processing after the LUT limits which colors it can produce. The conversion is calibrated for SDR. The LUT also applies in HDR, but it has not been matched there.

## Building and validation

See [BUILDING.md](BUILDING.md) for build commands, tests and the offline validation tools.

## License

ReShade LUT Baker is source-available under [MIT + Commons Clause](LICENSE). The same file includes the third-party terms and credits for CommonHDR, which belongs to Capcom.
Published releases up to and including 1.1.0 remain under the MIT License.

The license reserves the ReShade LUT Baker name and logo. You may use them to refer or link to this project.
