# Project New Reign — Nemesis Unlimited Behavior Engine

Nemesis Unlimited Behavior Engine is an open-source, multithreaded Skyrim animation & behavior framework that enables behavior mods (such as CGO, SkySA, Ultimate Combat, TUDM, and most FNIS-dependent mods) to work together seamlessly.

---

## Features

- **Extensible Animation Templates:** Create new animation classes/templates or modify existing ones using Nemesis Extended XML (`.nemx`) macros and expressions.
- **Fast Multithreaded Compilation:** Compiles behavior, character, animation data, and animation set data files asynchronously in seconds with incremental caching.
- **Built-in Havok Compiler & Patch Generator (`Nemesis_Havok`):** Directly compiles/decompiles Havok packfiles (`.hkx` ↔ `.xml` ↔ `.nemx`) across multiple platforms (`win32`, `amd64`, `ps3`, `ps4`, `xb360`) and Havok versions (`hk_660` through `hk_2014.1.0-r1`), and generates behavior patches (`-t:xpatch`) directly from original and modified `.hkx`/`.xml`/`.nemx` files.
- **Standalone Patch Extractor GUI (`NemesisX`):** Qt 6 Quick / QML desktop tool for mod authors to compare original vs. modified behavior directories and asynchronously extract `.nemx` patches and `info.ini` metadata.
- **ExAnimation / Alternate Animations & Custom Behaviors:** Full support for custom behaviors, Exclusive/Alternate Animations, and independent male/female animation counting.
- **Python 3.12 Scripting:** Supports pre-run and post-run Python hooks (`scripts/start` and `scripts/end`), initialized lazily only when scripts are present.
- **Behavior Priority & Diagnostics:** Mod priority ordering, staging output directory support, structured NDJSON IPC (`-json`), detailed error attribution (mod author / template author / engine), and CLI automation.
- **Modern Qt 6 / QML Launcher (`Nemesis`):** Cross-platform desktop launcher with shader-backed UI, backdrop blur, runtime JSON localization (`English`, `日本語`, `简体中文`), and background engine preloading.

---

## System Workflow

```mermaid
flowchart TD
    subgraph Authoring["1. Mod Authoring and Base Setup"]
        VanillaHKX["Vanilla .hkx Behavior Files"]
        ModdedHKX["Modified .hkx / .xml / .nemx Files"]

        VanillaHKX -->|"-t:nemx"| HavokBase["Nemesis_Havok"]
        HavokBase --> BaseNemx["Base .nemx Behaviors\n(Data/meshes/...)"]

        VanillaHKX --> Extractor["NemesisX (GUI) or\nNemesis_Havok (-t:xpatch)"]
        ModdedHKX --> Extractor
        Extractor --> ModPatches["Mod .nemx Patches + info.ini\n(mods/mod_code/)"]
    end

    subgraph Runtime["2. Behavior Generation (User Runtime)"]
        Launcher["Nemesis (GUI Launcher)\nPreload + NDJSON IPC"]
        CLI["Direct CLI Invocation"]
        Assets["Runtime Assets\n(alternate_animations, behavior_templates, languages)"]
        AnimReqs["FNIS / Nemesis Animation Lists\nand ExAnimations"]
        PyStart["scripts/start/*.py (Optional)"]
        PyEnd["scripts/end/*.py (Optional)"]

        Launcher --> Engine["Nemesis_Engine"]
        CLI --> Engine
        BaseNemx --> Engine
        ModPatches --> Engine
        Assets --> Engine
        AnimReqs --> Engine
        PyStart -.->|"Lazy Python 3.12"| Engine

        Engine --> Merge["Priority Patching and Template Expansion\n(Emits .nemx with $@EventID$, $@VariableID$, ...)"]
        Merge --> Compile["Nemesis_Havok_Lib (NemxDeserializer)\nMacro Resolution + Binary Packfile Compiler"]
        Compile -.->|"Lazy Python 3.12"| PyEnd
    end

    subgraph Output["3. Generated Output (Data/ or Staging -o)"]
        OutHKX["Compiled .hkx Behaviors and Characters"]
        OutDebug["Debug .debug.xml (-db raw .nemx, -db -xml resolved XML)"]
        OutAnimData["animationdatasinglefile.txt and\nanimationsetdatasinglefile.txt"]
        OutPex["Scripts/Nemesis_aa2.pex"]
    end

    Compile --> OutHKX
    Merge -.->|"-db"| OutDebug
    Compile -.->|"-db -xml"| OutDebug
    Compile --> OutAnimData
    Compile --> OutPex
```

---

## Project Structure

The repository is organized into four CMake subprojects plus shared runtime assets and tooling:

| Path | Output | Description |
| :--- | :--- | :--- |
| **`Nemesis_App`** | `Nemesis` (`Nemesis.exe`) | Qt 6 Quick / QML desktop frontend for managing mod load order, settings, and launching the engine. |
| **`Nemesis_PatchExtractor`** | `NemesisX` (`NemesisX.exe`) | Qt 6 Quick / QML desktop app for async `DeltaSerializer` `.nemx` patch extraction and `info.ini` generation. |
| **`Nemesis_Core_Engine`** | `Nemesis_Engine` | Core behavior patching and compilation engine. Processes `.nemx` patches, animation templates, FNIS/Nemesis animation requests, ExAnimations, `AnimationDataSingleFile`, and `AnimationSetDataSingleFile`. |
| **`Nemesis_Havok`** | `Nemesis_Havok` | Standalone Havok packfile compiler/decompiler (`.hkx` ↔ `.xml` ↔ `.nemx`) and graph-based behavior patch generator (`-t:xpatch`). Also linked as `Nemesis::Havok` by `Nemesis_Core_Engine` and `Nemesis_PatchExtractor`. |
| **`assets/nemesis_engine`** | Runtime assets | Canonical static assets (`alternate_animations/`, `behavior_templates/`, `languages/`) synced into test/release deployments. |
| **`cmake/SyncTestEnv.cmake`** | `sync_test_env` target | Cross-platform CMake script to sync built executables, Qt runtime files, and canonical assets into a local test environment. |

---

## Usage

### For Users (GUI)

![Nemesis Unlimited Behavior Engine UI](./docs/images/nemesis-ui.png)

1. Launch **Nemesis Unlimited Behavior Engine** (`Nemesis` / `Nemesis.exe`) from your mod manager (MO2 / Vortex) or directly from `Data/nemesis_engine/`.
2. Review the mod list:
   - Mods with matching `auto=` references in `info.ini` are checked automatically (in dev mode you can toggle checkboxes manually, and **Shift+Click** to toggle a range).
   - **Drag and drop** rows to set mod priority order (higher priority overrides lower priority).
   - **Double-click** a mod row to open its mod page URL.
   - Switch UI language anytime from the bottom-right selector (`English`, `日本語`, `简体中文`).
3. Click **START** and wait for the progress bar and log output to finish.
4. Launch Skyrim.

### For Mod Authors (Patch Extraction — `NemesisX`)

![NemesisX Patch Extractor UI](./docs/images/nemesisx-ui.png)

1. Launch **NemesisX** (`NemesisX` / `NemesisX.exe`).
2. Set **ORIGINAL DIR** (Skyrim `Data` folder containing base `.nemx` files) and **MODIFIED DIR** (folder containing your modified `.hkx`/`.xml`/`.nemx` files). NemesisX automatically scans and computes diffs in the background.
3. Set **OUTPUT DIR** (defaults to `Data/nemesis_engine/mods/<mod_code>`):
   - Toggle **`1 file / behavior`** (recommended, default) or **`1 file / node`** (legacy layout / per-node MO2 overrides).
   - Optionally enable **`Clear first`** to clean the output directory before extracting.
4. Open the **Patch Info (`info.ini`)** tab to fill in `Mod Code`, `Mod Name`, `Author`, `Site`, and optional `Auto` reference file.
5. Check the behaviors you want to export under **Diff Results** and click **EXTRACT**.

- **CLI:** You can also extract patches from the command line with `Nemesis_Havok -t:xpatch` (see below).

### Core Engine CLI (`Nemesis_Engine`)
```bash
Nemesis_Engine -p amd64 -v hk_2010.2.0-r1 \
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
| `-json` | Emit structured NDJSON events on `stdout` for GUI/IPC consumers |
| `-nc` | Disable cache loading/saving (`nemesis.cache`) |
| `-db` | Enable debug mode (writes `.debug.xml` alongside `.hkx`; cleared on every run) |
| `-xml` | With `-db`, write resolved Havok XML instead of raw `.nemx` into `.debug.xml` |
| `-s` | Run synchronously (for debugging) |
| `-pr` | Preload core assets and read mod codes from `stdin` |
| `-h` | Show help |

### Havok Compiler & Patch Generator CLI (`Nemesis_Havok`)

**Compile or decompile `.hkx` / `.xml` / `.nemx`:**
```bash
# XML or NEMX -> Havok binary (Skyrim LE: win32, Skyrim SE/AE: amd64)
Nemesis_Havok -t:amd64 -v:hk_2010.2.0-r1 input.nemx output.hkx

# Havok binary -> XML
Nemesis_Havok -t:xml -v:hk_2010.2.0-r1 input.hkx output.xml

# Havok binary -> Nemesis Extended XML (.nemx with symbolic macros)
Nemesis_Havok -t:nemx -v:hk_2010.2.0-r1 input.hkx output.nemx
```

**Generate a Nemesis behavior patch (`-t:xpatch`):**
```bash
# Single file pair (outputs 1 bundled <behavior>.nemx by default)
Nemesis_Havok -t:xpatch -v:hk_2010.2.0-r1 original.hkx modified.hkx output_dir <mod_code>

# Batch directory mode
Nemesis_Havok -t:xpatch -v:hk_2010.2.0-r1 vanilla_meshes/ mod_meshes/ output_dir <mod_code>

# Split mode (outputs 1 .nemx file per node for legacy compatibility / per-node MO2 overrides)
Nemesis_Havok -t:xpatch -v:hk_2010.2.0-r1 -split vanilla_meshes/ mod_meshes/ output_dir <mod_code>
```
- Accepts `.hkx`, `.xml`, or `.nemx` for either input (mixed formats supported).
- Uses structural graph matching and Histogram diffing to emit `Nemesis_Core_Engine`-compatible `.nemx` patch files (with `#<mod_code>~<index>` new node IDs and symbolic `$@EventID[...]$` / `$@VariableID[...]$` / `$@AttributeID[...]$` / `$@PropertyID[...]$` macros) into `<output_dir>`.
- Outputs **1 bundled `.nemx` file per behavior** by default, or **1 `.nemx` file per node** when `-split` is passed. Per-node files placed under `<behavior>/#<node_id>.nemx` override (or, if empty, suppress) the corresponding node in a bundled `<behavior>.nemx`.

---

## Building from Source

### Requirements
- **C++23 compiler:** Clang / `clang-cl` or GCC with C++23 support
- **CMake** `>= 3.20` and **Ninja**
- **Qt 6.9+** (`Quick`, `ShaderTools`, `Multimedia`, `Widgets`) — required for `Nemesis_App` and `Nemesis_PatchExtractor`
- **OpenSSL** (managed via [`vcpkg.json`](./vcpkg.json))
- **Python 3.12** — automatically resolved (system Python, prebuilt NuGet on Windows Release, or `FetchContent` CPython build via [`Nemesis_Core_Engine/Python.cmake`](./Nemesis_Core_Engine/Python.cmake)); on Linux, install Python 3.12 development headers

### Build Steps (Windows / Linux)
```bash
# Configure (example on Windows with clang-cl + Ninja)
cmake -B out/build/x64-Release -G Ninja \
  -DCMAKE_BUILD_TYPE=Release \
  -DCMAKE_CXX_COMPILER=clang-cl

# Build all targets
cmake --build out/build/x64-Release

# Or build a specific target
cmake --build out/build/x64-Release --target Nemesis_Havok

# Run unit tests
ctest --test-dir out/build/x64-Release --output-on-failure

# Sync freshly built binaries, Qt runtime, and canonical assets to a local test environment
cmake --build out/build/x64-Release --target sync_test_env
```
> Override the target test folder at configure time with `-DNEMESIS_TEST_ENV_DIR=/path/to/test_env`.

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
