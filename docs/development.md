# Development and release builds

The internal module is `TeleportLogistics`. Native types and content packages were migrated in 0.5.10. The tested SDK is pinned in `sdk-lock.json`.

## Fast checks

```sh
scripts/lint.sh
bash scripts/test.sh
npm ci --prefix tools/model-viewer
npm run --prefix tools/model-viewer build
node tools/model-viewer/check.mjs
npm run --prefix tools/model-viewer knip
```

`scripts/lint.sh` runs the linters and checks the translations (needs uv, Node and shellcheck).

`scripts/test.sh` runs the production scheduler with address/undefined-behaviour sanitizers, randomized conservation scenarios, source/content checks, connector/LOD validation and archive regression tests. Leak detection is off by default; `ASAN_OPTIONS=detect_leaks=1 bash scripts/test.sh` enables it. Native SDK tests and in-game tests are separate.

Use a configured local Chromium via `PLAYWRIGHT_CHROMIUM_EXECUTABLE` when needed. Viewer checks write to a versioned report directory and must not overwrite historical screenshots.

## Unreal

Follow the [official SDK setup](https://docs.ficsit.app/satisfactory-modding/latest/Development/BeginnersGuide/project_setup.html). Build using the pinned CSS engine, SML project and Audiokinetic integration. Never commit SDK/toolchain binaries or credentials.

```sh
TELEPORTLOGISTICS_MAX_PARALLEL_ACTIONS=2 UE_WINE_MSVC=/path/to/msvc \
  bash scripts/build-linux.sh /path/to/SatisfactoryModLoader /path/to/CSSUnreal WindowsAll
```

This full pipeline clears the generated staging plugin, compiles the editor, regenerates/imports content, inspects it, then packages. It is expensive. For source-only work, copy the changed Source tree and manifest into the existing staging plugin and build there, preserving already validated content. Disable core dumps (`ulimit -c 0`) before editor/Wine commands. Limit parallel actions on memory-limited hosts. Do not add access transformers without understanding their SDK-wide rebuild cost.

Windows alternative:

```powershell
.\scripts\build.ps1 -ProjectRoot D:\SatisfactoryModLoader -EngineRoot 'C:\Program Files\Unreal Engine - CSS' -Target WindowsAll -MaxParallelActions 2
```

The PowerShell workflow is supplied but has not been exercised on this Linux host. A release runs the `Windows`, `WindowsServer` and `LinuxServer` targets, then `scripts/package-release.py` packages all three. The Linux module must not depend on `DummyHeaders`, which the game does not ship: check with `readelf -d` that no `DummyHeaders` entry is listed as NEEDED.

Run `scripts/inspect-content.py` in an Unreal Python commandlet after editor compilation. Run native `TeleportLogistics.` automation separately with `Automation RunTests TeleportLogistics.;Quit` and export its report. Native tests exercise SDK code and reconstructed game APIs; a passing report does not establish retail-game acceptance.

## Assets

Six meshes with two simpler distant levels each, their collision boxes and the 512 px building captures are committed as exported (`assets/PROVENANCE.md`). `scripts/import-assets.py` binds the materials. `generate-ui-symbols.py` touches only the two milestone symbol pairs. Individual building rewards must keep 3D captures. `import-ui-symbols.py` performs a texture-only refresh when no model/material change is needed.

Regenerate the screen atlas, the map and category icons and the 256 px captures with:

```sh
python3 scripts/generate-assets.py
```

`TeleportLogisticsSettings.h` declares the SML mod configuration as a C++ `UModConfiguration` subclass, so it
needs no editor-authored asset; `UTeleportLogisticsGameInstanceModule` registers it through
`ModConfigurations` and values are read back through `UConfigManager::GetConfigurationRootSection`. Only
client-local preferences belong there. SML writes configuration per client, so a gameplay number exposed this
way would let a client disagree with its host, and map-marker visibility cannot work either because
representations are created under `HasAuthority`.

`scripts/svg_glyph.py` renders the vendored Tabler glyphs with Pillow: it samples SVG path data into
polylines and strokes them, because no SVG rasteriser is installed and adding one would put a native
dependency in the asset pipeline. Curves sample at twelve steps per segment, since Pillow stamps a
pixel-rounded circle at every vertex of a joined polyline and a denser curve beads visibly. Callers draw at a
multiple of the target size and downsample. `generate-screen-atlas.py`, `generate-ui-symbols.py` and the map
and category icons in `generate-assets.py` all go through it, so the glyph language stays consistent from the
build menu to the map to the screens on the models.

Preserve the explicit GC roots for research reward presentation. Runtime rendering belongs on the game thread. Keep custom destination icons strongly referenced while Slate uses their brushes.

## Packaging

```sh
python3 scripts/package-source.py
python3 scripts/package-release.py
```

The second command verifies manifests, expected binaries/cooked containers, unsafe/duplicate paths and CRCs, then writes combined Windows/client-server archives and SHA256SUMS. `SHA256SUMS` lists only the archives produced by that run, so run `package-source.py` first for the source zip to appear in it, and move superseded archives out of `dist/` before a release build. The source handoff needs a `LICENSE` at the repo root and excludes toolchains, binaries, intermediate files, node_modules and `reports/model-renders`. The combined archive is the SMR upload artifact, not the source archive.

Read the publication kit, which ships in the kit archive rather than in this tree, and [release validation](validation.md) before upload.
