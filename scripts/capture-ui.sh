#!/usr/bin/env bash
# Pictures of the mod's real windows for the wiki, drawn by Slate in the editor on the software Vulkan driver (no graphics card).
#   scripts/capture-ui.sh PROJECT_ROOT ENGINE_ROOT ICON_FOLDER OUT_FOLDER
# ICON_FOLDER holds the game's IconDesc_*_256.png. Compiles this checkout's plugin in PROJECT_ROOT/Mods first, like build-linux.sh.
set -euo pipefail
ulimit -c 0
(( $# == 4 )) || { sed -n 2,4p "$0" >&2; exit 2; }
root=$(cd "$(dirname "$0")/.." && pwd)
project=$(realpath "$1")/FactoryGame.uproject engine=$(realpath "$2") icons=$(realpath "$3") out=$(mkdir -p "$4" && realpath "$4")
plugin=$(dirname "$project")/Mods/TeleportLogistics
rm -rf "$plugin"
mkdir -p "$plugin"
cp -a "$root/TeleportLogistics/." "$plugin/"
bash "$engine/Engine/Build/BatchFiles/Linux/Build.sh" FactoryEditor Linux Development "-Project=$project" -WaitMutex "-MaxParallelActions=${TELEPORTLOGISTICS_MAX_PARALLEL_ACTIONS:-4}"
# Three shader workers: more run out of memory. The first run compiles the engine's shaders and takes a while.
VK_ICD_FILENAMES=${VK_ICD_FILENAMES:-/usr/share/vulkan/icd.d/lvp_icd.json} "$engine/Engine/Binaries/Linux/UnrealEditor-Cmd" "$project" \
    -ExecCmds="Automation RunTests TeleportLogistics.Wiki.Capture;Quit" -unattended -nosplash -nosound -nopause -vulkan -AllowCPUDevices -RenderOffscreen -stdout \
    "-ini:Engine:[DevOptions.Shaders]:NumUnusedShaderCompilingThreads=$(( $(nproc) - 3 )),[DevOptions.Shaders]:PercentageUnusedShaderCompilingThreads=$(( 100 - 300 / $(nproc) ))" \
    "-ini:Engine:[/Script/Engine.AutomationTestSettings]:DefaultInteractiveFramerate=0.1,[/Script/Engine.AutomationTestSettings]:DefaultInteractiveFramerateDuration=1" \
    "-ini:Engine:[/Script/Engine.RendererSettings]:r.Nanite.ProjectEnabled=False,[/Script/Engine.RendererSettings]:r.DynamicGlobalIlluminationMethod=0,[/Script/Engine.RendererSettings]:r.Shadow.Virtual.Enable=0" \
    "-TeleportLogisticsWikiCapture=$out" "-TeleportLogisticsWikiIcons=$icons"
# The window without its margin.
for f in "$out"/ui-*.png; do magick "$f" -shave 72x72 +repage "$f"; done
