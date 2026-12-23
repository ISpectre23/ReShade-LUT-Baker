# Building ReShade LUT Baker

## Prerequisites

- Windows 10 or 11 x64
- Visual Studio 2022 with **Desktop development with C++**
- CMake 3.23 or newer
- Git, to fetch the dependencies
- Python 3.10 or newer for validation tools. Install NumPy (`python -m pip install numpy`) to run the Wilds reference test.

## Build

From a Visual Studio developer PowerShell:

```powershell
cmake -S . -B build -A x64
cmake --build build --config Release
ctest --test-dir build -C Release --output-on-failure
```

The add-on is written to `build/Release/ReShadeLUTBaker.addon64`. Release packages contain the add-on, `README.txt` and the repository's `LICENSE`, which holds the project terms, the third-party notices and the CommonHDR attribution.

The Windows workflow sets `-DREQUIRE_VALIDATION_TESTS=ON` so configuration fails if a Python or NumPy reference test is missing. Local builds can use the same flag.

## Dependencies

CMake fetches pinned source dependencies from their official repositories:

| Dependency | Version | Used for |
| --- | --- | --- |
| ReShade | 6.8.0, commit `18deaa52de0c425a78b329e9cb3c497281cd00ec` | Add-on API headers |
| Dear ImGui | commit `3912b3d9a9c1b3f17431aebafd86d2f40ee6e59c` | Panel UI, the revision ReShade 6.8.0 uses |
| Microsoft DirectStorage and NVIDIA libdeflate | commits `c53f1499d5f67a61b69a1a348d22dcd2b4cb4ede` and `8ba9502fb30d2bf728592d121f0d402e40c8cb05` | CPU GDeflate codec for Wilds TEX files |

PNG encoding uses the encoder included with Windows, so it needs no extra library.
The GDeflate codec is built into the add-on. The build checks the hashes of CommonHDR and the Wilds color model in `fixtures/` and embeds both, so neither building nor exporting needs a Wilds installation.

To build without fetching, point CMake at existing checkouts:

```powershell
cmake -S . -B build -A x64 `
  -DRESHADE_SDK_ROOT="C:\src\reshade" `
  -DIMGUI_ROOT="C:\src\imgui" `
  -DGDEFLATE_ROOT="C:\src\DirectStorage"
```

In the DirectStorage checkout, initialize the codec dependency with `git submodule update --init GDeflate/3rdparty/libdeflate`.

## Tests

CTest runs the C++ tests. If CMake finds Python 3.10 or newer, it also registers the Python tests, including the independent checks of exported files. The Wilds reference test also needs NumPy. These tests run without a game or GPU. Test the bake itself in ReShade.

To run only the Python tests:

```powershell
python -m unittest discover -s tests -p "test_*.py" -v
```

## Validation tools

The `validate_*` tools check exported files offline and compare values at LUT grid points. For `real`, `check_payload.py` also interpolates between grid points and evaluates the Wilds color conversion.

| Tool | Commands |
| --- | --- |
| `validate_cube.py` | `inspect`, `identity`, `compare` |
| `validate_png.py` | `inspect`, `identity`, `compare-cube`; needs `--layout horizontal` or `--layout square` |
| `validate_rise_tex.py` | `inspect`, `identity`, `compare-cube` |
| `validate_wilds_tex.py` | `inspect` verifies the file and prints a format summary. `identity` checks a numerical identity grid. `compare-cube` expects a 33³ CUBE already converted to the native Wilds values. |
| `check_payload.py` | Use `empty` for **Export Wilds Neutral**. Other reference cases are `identity17`, `identity33`, `soft`, `vivid` and `real`. |

`identity` measures an identity export against the ideal values. `compare` and `compare-cube` compare an export against a CUBE of the same size.

```powershell
python tools/validate_cube.py identity Identity.cube --tolerance 1e-6
python tools/validate_cube.py compare reference.cube candidate.cube --tolerance 1e-6
python tools/validate_png.py compare-cube MyGrade.png MyGrade.cube --layout horizontal
python tools/validate_rise_tex.py compare-cube MyGrade.tex.28 MyGrade.cube
```

If **Result** reports a 16-bit float bake, use `--tolerance 0.0005` for CUBE identity, `--tolerance 0.000508` for 16-bit PNG identity and `--tolerance 0.002461` for 8-bit PNG and Rise identity. Keep the default tolerances for 32-bit float bakes. To isolate quantization, use the same grading, size and bake precision for the CUBE and the PNG or Rise file.

For PNG and Rise, add `--clamp` to `compare-cube` only when the file was exported with **Clamp to 0-1**.

### Wilds reference tests

With Python and NumPy available at configure time, CTest checks the three Neutral cases and the `soft`, `vivid` and `real` gradings in `tests/wilds/fixtures/`. The test writes actual TEX files, decodes them and compares their data with the Python references. It also checks `real` with the input rounded to 32-bit float, as it comes back from the GPU. The test also compares the color model with colors measured in the game that weren't used to build it.

```powershell
ctest --test-dir build -C Release -R wilds --output-on-failure
```

For the in-game check, follow the [Wilds grading setup](docs/MONSTER_HUNTER_WILDS.md) and copy `tests/wilds/fixtures/real.cube` to a ReShade texture search path. In `CubeLUT3D.fx`, set `SOURCE_CUBELUT3D_FILE` to `"real.cube"` and `CUBE_3D_SIZE` to `64`. Select **Reload** on the **Home** tab.

Set **Sampling Mode** to **ReShade Internal** and set **LUT Intensity**, **LUT Chroma Amount** and **LUT Luma Amount** to 1. In the baker, choose **Monster Hunter Wilds**, select only **CubeLUT3D** and bake. Run the following command on the exported file.

```powershell
python tools/check_payload.py real "path\to\export.tex.241106027" --decoder build/Release/wilds_tex_validate.exe
```

For an in-game export of `real.cube`, read `pass` for the verdict and `checks` for the individual tests. The row padding must be zero. The ΔE00 color difference limits are 3.0 for the maximum of `random`, 2.0 for the 99th percentile of `night` and about 1.217 for the 95th percentile of `highlights`. For this command, `byte_exact` and `objective_delta_e00_difference_le_0_02` are diagnostic only. Do not use `real` to judge other grades.

### Test fixtures

The build also produces `rise_tex_fixtures.exe`, which writes synthetic CUBE, PNG and Rise fixtures:

```powershell
build/Release/rise_tex_fixtures.exe build/fixtures
```

Use an empty folder with about 150 MiB free. Existing files are never overwritten.

## Release checklist

1. Configure with `-DREQUIRE_VALIDATION_TESTS=ON`, build x64 Release against the pinned dependencies and run CTest.
2. Check that the add-on appears in ReShade's **Add-ons** tab with its name, author and description.
3. Export identity LUTs for CUBE, PNG and Rise and validate each file with its tool. Use **Export Wilds Neutral** and compare the decoded data with CommonHDR using `check_payload.py empty`.
4. Compare PNG and Rise against a CUBE of the same size. For Wilds, bake `real.cube` in-game and check it with `check_payload.py` as above.
5. Switch between all formats and check that each one keeps its settings and file extension.
6. Check that CUBE rejects invalid custom sizes and preserves finite RGB values outside 0-1. For PNG and Rise, check that out-of-range values stop the export with **Clamp to 0-1** off and are clipped with it on.
7. Bake a technique that was never enabled, with unsaved parameter changes. Parameters, states and order must be restored, and the preset file must not change.
8. Cancel during shader compilation. No file may be written and the bake must not restart on its own.
9. In Performance Mode, a technique bake must be rejected and an identity export must still work.
10. Load and compare the exports with the original grading. For Wilds, use the authoring settings from [docs/MONSTER_HUNTER_WILDS.md](docs/MONSTER_HUNTER_WILDS.md) and compare day and night scenes in [Wilds Rehydrated](https://www.nexusmods.com/monsterhunterwilds/mods/50).
11. With **Save to texture search path** on, export a CUBE and a PNG with one and with several search paths, reload effects and load both with their shaders. Only CUBE and PNG may offer the option. A file with the same name in an earlier search path must be reported.
12. On Direct3D 9 and Direct3D 12, bake a grade that clearly changes the colors and compare the LUT with the original techniques.
