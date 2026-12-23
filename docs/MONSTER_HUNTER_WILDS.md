# Monster Hunter Wilds

Wilds runs its LUT through the rest of its color processing, so a look made in ReShade cannot be copied into the game as it is. The add-on converts it for you, as long as you grade over the game's CommonHDR LUT, called Neutral here. The result loads like any other Wilds LUT: with [Wilds Rehydrated](https://www.nexusmods.com/monsterhunterwilds/mods/50), loose files in `natives`, a PAK or another mod. The add-on only writes the file.

## Usage

1. **Show Neutral.** In Wilds Rehydrated's **LUT Manager**, turn on **LUT replacement**, turn off **Use LUT overrides** and select **Neutral** as the **Replacement LUT**. With another method, choose **Monster Hunter Wilds**, select no techniques and press **Export Wilds Neutral**, then load that file. Other ways of making the game neutral, such as turning off its color correction, have not been compared with CommonHDR and may not match.
2. **Set up the game.** Turn off HDR. Set minimum brightness to **0/20**, maximum brightness to **20/20** and middle brightness to **10/20**. In Wilds Rehydrated, turn off **Custom contrast**, **Custom SDR gamma** and **Custom SDR brightness**. The conversion expects the game's own values, so changing them makes the baked LUT look different from your grading in ReShade. All of this only matters while you grade and compare. Brightness, gamma and contrast work after the LUT, so players can use any values.
3. **Grade and bake.** Set up your look in ReShade while Neutral is active. In the baker, choose **Monster Hunter Wilds** and select only your grading techniques. To save straight to the mod, turn on **Save to Wilds Rehydrated**, which appears when the add-on finds it. Then bake. The add-on always samples your grading at 64³ and converts it to the game's 33³ format. **Cancel export** also works while the file is being converted and checked.
4. **Load it.** If you didn't save it to the mod, copy it from `LUT_Bakes` to `natives\STM\wilds_rehydrated\custom_lut` in the game folder, or load it with your own method. In Wilds Rehydrated, press **Refresh custom LUTs** and select the file as the **Replacement LUT**. Turn off your ReShade grading so the look is not applied twice. If you use LUT overrides, turn **Use LUT overrides** back on. Custom LUTs need REFramework's **Enable Loose File Loader** (LooseFileLoader section).

If you replace a LUT that Wilds has already loaded, restart Wilds to use the new version. **Refresh custom LUTs** updates the list but does not reload that file. The add-on carries its own copy of CommonHDR and the conversion data, so it does not need to unpack anything from the game. Inside Wilds, it warns when HDR is on. It cannot see which LUT is active or read the brightness sliders, so check those yourself.

The conversion is very close, but not exact. The brightest highlights can come out slightly darker and extremely saturated colors can shift a little. See [Conversion](#conversion) for why.

## Format reference

The Wilds export writes TEX version 241106027. It uses the game's 33 × 33 × 33 map and event LUT profile, RGBA16F (16-bit float per channel), and GDeflate compression.

The game also has a 32³ 8-bit neutral LUT with a different layout. This export does not write that one, and a Rise file is not compatible either.

### File layout

A 56-byte header, an 8-byte image header and the compressed data. All fields are little-endian.

| Offset | Field | Value |
| --- | --- | --- |
| 0 | Signature | `TEX\0` |
| 4 | Version, uint32 | 241106027 |
| 8 / 10 / 12 | Width / height / depth, uint16 | 33 / 33 / 33 |
| 14 / 15 | Image count / mip header size | 1 / 16 |
| 16 | DXGI format, uint32 | 10, `R16G16B16A16_FLOAT` |
| 20 | Swizzle control, int32 | -1 |
| 24 | Cubemap marker, uint32 | 0 |
| 28–39 | Control bytes | `00 07 00 00`, then eight zeros |
| 40 | Mip offset, uint64 | 56 |
| 48 | Row pitch, uint32 | 512 |
| 52 | Size of one depth slice, uint32 | 16,896 |
| 56 | Compressed size, uint32 | Size of the GDeflate stream |
| 60 | Image offset, uint32 | 0 |
| 64 | Image data | GDeflate stream, starts with `04 FB` |

The file size varies with compression. The decompressed data is always 557,568 bytes.

### Sample order

Red changes fastest, then green, then blue. Each row holds 33 pixels of 8 bytes, followed by 248 bytes of padding. Alpha is always 1.0. Graded exports zero the padding. Neutral exports preserve every original byte.

```text
sample_index = (blue * 33 + green) * 33 + red
data_offset  = (blue * 33 + green) * 512 + red * 8
pixel        = half(R), half(G), half(B), half(1.0)
```

### Conversion

Wilds applies this LUT before the rest of its color processing, so the file cannot simply store the ReShade grading. The add-on converts it with a model of how Wilds turns LUT values into screen colors. The model was measured in the game in SDR and is embedded in the add-on.

1. The baker always samples the ReShade grading at 64³.
2. For each CommonHDR entry, the model predicts the color it shows on screen.
3. The baked grading is applied to that color, and the result is clamped to 0–1.
4. The converter searches for the 16-bit float entry that shows that graded color on screen. Among entries within 0.15 ΔE00 of the best match, it keeps the one closest to Neutral, so neighboring entries stay smooth. If the grading turns a channel black, that margin is 0.6 ΔE00 for that channel, because many different values look the same there.

Non-finite bake values are rejected. Identity and empty grading return CommonHDR unchanged, byte for byte.

Some colors are out of reach, because the processing after the LUT limits what it can produce. The brightest highlights come out slightly darker, and extremely saturated colors near the edge of the gamut can shift. The model covers SDR only. The LUT also applies in HDR, but it has not been matched there.

GDeflate is lossless. Before saving, the add-on reads its temporary file back and checks that all 557,568 bytes match the conversion. The color checks against reference gradings are described in [BUILDING.md](../BUILDING.md).

### References

- [Microsoft DirectStorage GDeflate](https://github.com/microsoft/DirectStorage/tree/c53f1499d5f67a61b69a1a348d22dcd2b4cb4ede/GDeflate), the codec this add-on builds
- [RE-Mesh-Editor TEX parser](https://github.com/NSACloud/RE-Mesh-Editor/blob/main/modules/tex/file_re_tex.py)
