#!/usr/bin/env bash
# Builds and runs Saltline on Linux. UE is the folder that contains Engine/.
#   UE=~/UnrealEngine ./Tools/build.sh            compile, then build all content and the map
#   UE=~/UnrealEngine ./Tools/build.sh play       run the game
#   UE=~/UnrealEngine ./Tools/build.sh package    make a standalone game in ./Packaged
#   UE=~/UnrealEngine ./Tools/build.sh test Handling   also Drive, Shots, Traffic, Soak
# SALT_FORCE=1 rebuilds content that already exists.
set -euo pipefail
ROOT="$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)"; PROJECT="$ROOT/Saltline.uproject"; UE="${UE:-$HOME/UnrealEngine}"
EDITOR_BIN="$UE/Engine/Binaries/Linux/UnrealEditor"
[ -x "$EDITOR_BIN" ] || { echo "No Unreal Engine at $UE. Set UE to the folder that contains Engine/."; exit 1; }
if head -c 20 "$ROOT/SourceArt/Textures/T_Asphalt_BC.png" | grep -q '^version '; then echo "The art files are missing. Run: git lfs install && git lfs pull"; exit 1; fi
case "${1:-build}" in
build)
	"$UE/Engine/Build/BatchFiles/Linux/Build.sh" SaltlineEditor Linux Development "-Project=$PROJECT" -WaitMutex
	REPORT="$ROOT/Saved/content_build.json"; rm -f "$REPORT"
	"$EDITOR_BIN" "$PROJECT" "-ExecutePythonScript=$ROOT/Tools/unreal/build_content.py" -unattended -nosplash -log || true
	[ -f "$REPORT" ] || { echo "The content build did not finish. See Saved/Logs/Saltline.log"; exit 1; }
	cat "$REPORT"; echo
	grep -q '"ok": true' "$REPORT" || { echo "The content build reported problems (above)."; exit 1; }
	echo "Done. Play with: ./Tools/build.sh play" ;;
play) "$EDITOR_BIN" "$PROJECT" /Game/Maps/L_Island -game -log ;;
package) "$UE/Engine/Build/BatchFiles/RunUAT.sh" BuildCookRun "-project=$PROJECT" -noP4 -platform=Linux -clientconfig=Shipping -build -cook -stage -pak -iostore -compressed -archive "-archivedirectory=$ROOT/Packaged" ;;
test)
	T="${2:-Handling}"; rm -f "$ROOT/Saved/SaltTests/$T.json"; R=0
	"$EDITOR_BIN" "$PROJECT" /Game/Maps/L_Island -game "-SaltTest=$T" -log -unattended -nosplash || R=$?
	cat "$ROOT/Saved/SaltTests/$T.json"; echo; exit $R ;;
*) echo "Use: build, play, package or test"; exit 2 ;;
esac
