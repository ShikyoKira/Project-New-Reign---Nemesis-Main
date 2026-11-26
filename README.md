# Project New Reign — Nemesis Unlimited Behavior Engine

Nemesis Unlimited Behavior Engine is an open-source, multithreaded Skyrim animation & behavior framework that enables behavior mods (such as CGO, SkySA, Ultimate Combat, TUDM, and most FNIS-dependent mods) to work together seamlessly.

---

## Features

- **Extensible Animation Templates:** Create new animation classes/templates or modify existing ones using Nemesis Extended XML (`.nemx`) macros and expressions.
- **Fast Multithreaded Compilation:** Compiles behavior, character, animation data, and animation set data files asynchronously in seconds.
- **Built-in Havok Compiler & Patch Generator (`Nemesis_Havok`):** Directly compiles/decompiles Havok packfiles (`.hkx` ↔ `.xml`) across multiple platforms (`win32`, `amd64`, `ps3`, `ps4`, `xb360`) and Havok versions (`hk_660` through `hk_2014.1.0-r1`), and generates behavior patches (`-t:xpatch`) directly from original and modified `.hkx`/`.xml` files.
- **ExAnimation / Alternate Animations & Custom Behaviors:** Full support for custom behaviors, Exclusive/Alternate Animations, and independent male/female animation counting.
- **Python 3.12 Scripting:** Supports pre-run and post-run Python hooks (`scripts/start` and `scripts/end`).
- **Behavior Priority & Diagnostics:** Mod priority ordering, staging output directory support, detailed error attribution (mod author / template author / engine), and CLI automation.
- **Modern Qt 6 / QML UI (`Nemesis_App`):** Cross-platform desktop launcher with shader-backed UI components.

---

## Project Structure

The repository is organized into three CMake subprojects:

| Subproject | Executable | Description |
| :--- | :--- | :--- |
| **`Nemesis_App`** | `Nemesis_App` | Qt 6 Quick / QML desktop frontend for managing mod load order, settings, and launching the engine. |
| **`Nemesis_Core_Engine`** | `Nemesis_Engine` | Core behavior patching and compilation engine. Processes `.nemx` patches, animation templates, FNIS/Nemesis animation requests, ExAnimations, `AnimationDataSingleFile`, and `AnimationSetDataSingleFile`. |
| **`Nemesis_Havok`** | `Nemesis_Havok` | Standalone Havok packfile compiler/decompiler (`.hkx` ↔ `.xml`) and graph-based behavior patch generator (`-t:xpatch`). Also linked as `Nemesis_Havok_Lib` by `Nemesis_Core_Engine`. |

---

## Usage

### For Users (GUI)
1. Launch **Nemesis Unlimited Behavior Engine** (`Nemesis_App`).
2. Check the behavior mods you want to enable and set their priority order.
3. Click **Launch Nemesis Behavior Engine** to generate behavior files.
4. Launch Skyrim.

- Video guide: [YouTube Tutorial](https://www.youtube.com/watch?v=mug-KFBwJTo)

### Core Engine CLI (`Nemesis_Engine`)
```bash
Nemesis_Engine -p win32 -v hk_2010.2.0-r1 \
  -d "C:/Path/To/Skyrim/Data" \
  -o "C:/Path/To/Staging/Output" \
  -m tkuc nemesis bcbi
```

| Flag | Description |
| :--- | :--- |
| `-p <platform>` | Output platform: `win32` (default), `amd64`, `ps3`, `ps4`, `360` |
| `-v <version>` | Havok version (default: `hk_2010.2.0-r1`) |
| `-d <path>` | Skyrim `Data` directory |
| `-o <path>` | Optional staging output directory (defaults to `-d`) |
| `-m <mods...>` | Active mod codes, lowest priority (left) to highest (right). Must be last. |
| `-pi` | Output progress indicator |
| `-db` | Enable debug mode |
| `-s` | Run synchronously (for debugging) |
| `-pr` | Preload core assets and read mod codes from `stdin` |
| `-h` | Show help |

### Havok Compiler & Patch Generator CLI (`Nemesis_Havok`)

**Compile or decompile `.hkx` / `.xml`:**
```bash
# XML -> Havok binary (Skyrim LE: win32, Skyrim SE/AE: amd64)
Nemesis_Havok -t:amd64 -v:hk_2010.2.0-r1 input.xml output.hkx

# Havok binary -> XML
Nemesis_Havok -t:xml -v:hk_2010.2.0-r1 input.hkx output.xml
```

**Generate a Nemesis behavior patch (`-t:xpatch`):**
```bash
# Single file pair
Nemesis_Havok -t:xpatch -v:hk_2010.2.0-r1 original.hkx modified.hkx output_dir <mod_code>

# Batch directory mode
Nemesis_Havok -t:xpatch -v:hk_2010.2.0-r1 vanilla_meshes/ mod_meshes/ output_dir <mod_code>
```
- Accepts `.hkx` or `.xml` for either input (mixed `.hkx` + `.xml` supported).
- Uses structural graph matching and Histogram diffing to emit `Nemesis_Core_Engine`-compatible `.nemx` patch files (with `#<mod_code>~<index>` new node IDs and symbolic `$@EventID[...]$` / `$@VariableID[...]$` / `$@AttributeID[...]$` / `$@PropertyID[...]$` references) into `<output_dir>`.

---

## Building from Source

### Requirements
- **C++23 compiler:** Clang / `clang-cl` or GCC with C++23 support
- **CMake** `>= 3.20` and **Ninja**
- **Qt 6.9+** (`Quick`, `ShaderTools`, `Multimedia`, `Widgets`) — required for `Nemesis_App`
- **OpenSSL** (managed via [`vcpkg.json`](./vcpkg.json))
- **Python 3.12.11** — automatically fetched and built on Windows via `FetchContent` ([`Nemesis_Core_Engine/Python.cmake`](./Nemesis_Core_Engine/Python.cmake)); on Linux, install Python 3.12.11 development headers

### Build Steps (Windows / Visual Studio + Ninja)
```bash
# Configure (using clang-cl + vcpkg toolchain)
cmake -B out/build/x64-Release -G Ninja \
  -DCMAKE_BUILD_TYPE=Release \
  -DCMAKE_CXX_COMPILER=clang-cl

# Build all targets
cmake --build out/build/x64-Release

# Or build a single target (e.g. Nemesis_Havok or Nemesis_Engine)
cmake --build out/build/x64-Release --target Nemesis_Havok
```

> **Note:** On Windows with the 32-bit host `clang-cl.exe`, limit parallel jobs (e.g., `-j 2`) if you encounter out-of-memory errors during large parallel builds.

---

## License

This project is licensed under the **GNU General Public License** — see [`LICENSE`](./LICENSE) for details.

Templates and patches distributed for Nemesis should follow the same GPL license (contact `@ShikyoKira` directly if you need alternative terms). Mod authors and template authors are responsible for issues caused by their own patches or templates.

---

## Before Opening an Issue

Please check the following before submitting a bug report (incomplete or unsupported reports may be closed):

1. **Search existing issues** first — duplicates will be closed.
2. **Use the latest version** — issues that no longer reproduce on the latest build will not be investigated.
3. **Isolate the cause** — test with only essential mods (plus SKSE / Alternate Start if needed) and verify whether the issue reproduces consistently without extra mods.
4. **Provide reproduction steps** — include clear steps, error logs, and screenshots if helpful. Reports like *"it doesn't work"* cannot be acted on.
5. **FNIS incompatibility** — FNIS and Nemesis are not compatible. Completely remove FNIS and its generated output before running Nemesis.
6. **Mod-specific vs. engine issues:**
   - If an error message instructs you to inform the **mod author**, report it to that mod's author, not here.
   - Issues specific to TUDM, PCEA, CBE, or individual animation packs should be reported to their respective authors.
   - If TUDM dodge isn't working with Alternate Start, leave the starting cell first.
   - General support questions ("Does Mod A work with Mod B?") belong on community forums such as `r/skyrimmods`, not the issue tracker.
7. **Warnings:** If everything works in-game, ignore non-fatal warnings.
8. **Motion data (`animationdatasinglefile.txt`):** If you experience movement issues (e.g., dodging in place), check your load order for the winning `meshes/animationdatasinglefile.txt` provided by behavior mods (CGO, SkySA, TUDM, etc.) and ensure it is copied into your Nemesis output `meshes/` folder before running.
9. **LE → SE conversions:** Unconverted LE mods downloaded from incompatible sources are not supported unless properly converted first.
