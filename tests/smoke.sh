#!/usr/bin/env bash
# Downloads Godot and runs the smoke test on this machine. Used by CI.
set -euo pipefail

version="${GODOT:-4.7.2-stable}"
dir="${RUNNER_TEMP:-/tmp}/godot"
case "$(uname -s)" in
	Linux) zip="linux.x86_64.zip"; exe="Godot_v${version}_linux.x86_64" ;;
	Darwin) zip="macos.universal.zip"; exe="Godot.app/Contents/MacOS/Godot" ;;
	*) zip="win64.exe.zip"; exe="Godot_v${version}_win64_console.exe" ;;
esac

mkdir -p "$dir"
curl -fsSLo "$dir/godot.zip" "https://github.com/godotengine/godot/releases/download/${version}/Godot_v${version}_${zip}"
python -m zipfile -e "$dir/godot.zip" "$dir"
chmod -R +x "$dir"

"$dir/$exe" --headless --path . --import
"$dir/$exe" --headless --path . -s tests/smoke.gd
