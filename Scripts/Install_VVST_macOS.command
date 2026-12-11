#!/bin/bash
set -euo pipefail

SCRIPT_DIR="$(cd "$(dirname "$0")" && pwd)"
VST3_DIR="$HOME/Library/Audio/Plug-Ins/VST3"
AU_DIR="$HOME/Library/Audio/Plug-Ins/Components"

echo "========================================="
echo "  VVST macOS Plugin Installer (FL Studio)"
echo "========================================="
echo ""

mkdir -p "$VST3_DIR" "$AU_DIR"

install_bundle() {
    local src="$1"
    local dst_dir="$2"
    local name
    name="$(basename "$src")"
    if [ -d "$src" ]; then
        echo "Installing $name -> $dst_dir/"
        rm -rf "$dst_dir/$name"
        cp -R "$src" "$dst_dir/$name"
        xattr -cr "$dst_dir/$name" 2>/dev/null || true
        codesign --force --deep --sign - "$dst_dir/$name" 2>/dev/null || true
    fi
}

install_bundle "$SCRIPT_DIR/VST3/VVST.vst3" "$VST3_DIR"
install_bundle "$SCRIPT_DIR/VST3/VVST Synth.vst3" "$VST3_DIR"
install_bundle "$SCRIPT_DIR/AU/VVST.component" "$AU_DIR"
install_bundle "$SCRIPT_DIR/AU/VVST Synth.component" "$AU_DIR"

echo ""
echo "Done! Installed to:"
echo "  VST3: $VST3_DIR"
echo "  AU:   $AU_DIR"
echo ""
echo "Next steps in FL Studio (macOS):"
echo "  1. Open Options -> Manage plugins"
echo "  2. Click 'Find installed plugins'"
echo "  3. Load VVST (Mixer) or VVST Synth (Channel Rack)"
echo "  4. Open Settings inside VVST and paste your Gemini API key!"
echo ""
read -n 1 -s -r -p "Press any key to close..."
