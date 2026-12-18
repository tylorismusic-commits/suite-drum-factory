#!/usr/bin/env bash
# User-local install from a source build.
set -euo pipefail

SCRIPT_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)"
BUILD_DIR="${SCRIPT_DIR}/build/GlorpDrums_artefacts/Release"
PLUGIN="Suite Drum Factory"

echo "=== Installing ${PLUGIN} ==="

mkdir -p "$HOME/.vst3" "$HOME/.lv2"

if [ -d "${BUILD_DIR}/VST3/${PLUGIN}.vst3" ]; then
    rm -rf "$HOME/.vst3/${PLUGIN}.vst3"
    cp -r "${BUILD_DIR}/VST3/${PLUGIN}.vst3" "$HOME/.vst3/"
    echo "  [OK] VST3: $HOME/.vst3/${PLUGIN}.vst3"
else
    echo "  [WARN] VST3 bundle not found; build with -DGLORP_BUILD_VST3=ON"
fi

if [ -d "${BUILD_DIR}/LV2/${PLUGIN}.lv2" ]; then
    rm -rf "$HOME/.lv2/${PLUGIN}.lv2"
    cp -r "${BUILD_DIR}/LV2/${PLUGIN}.lv2" "$HOME/.lv2/"
    echo "  [OK] LV2: $HOME/.lv2/${PLUGIN}.lv2"
else
    echo "  [WARN] LV2 bundle not found; build with -DGLORP_BUILD_LV2=ON"
fi

if [ -x "${BUILD_DIR}/Standalone/${PLUGIN}" ]; then
    mkdir -p "$HOME/.local/bin"
    install -m 755 "${BUILD_DIR}/Standalone/${PLUGIN}" "$HOME/.local/bin/${PLUGIN}"
    ln -sfn "${PLUGIN}" "$HOME/.local/bin/suite-drum-factory"
    mkdir -p "$HOME/.local/share/icons/hicolor/512x512/apps" "$HOME/.local/share/applications"
    install -m 644 "${SCRIPT_DIR}/assets/factory_app_icon.png" \
        "$HOME/.local/share/icons/hicolor/512x512/apps/suite-drum-factory.png"
    cat > "$HOME/.local/share/applications/suite-drum-factory.desktop" <<EOF
[Desktop Entry]
Name=Suite Drum Factory
Comment=Factory Drum Sampler and Mixer
Exec=$HOME/.local/bin/suite-drum-factory
Icon=suite-drum-factory
Terminal=false
Type=Application
Categories=AudioVideo;Audio;
StartupWMClass=Suite Drum Factory
EOF
    echo "  [OK] Standalone: $HOME/.local/bin/${PLUGIN} (run: suite-drum-factory)"
elif [ -d "${BUILD_DIR}/Standalone/${PLUGIN}.app" ]; then
    mkdir -p "$HOME/Applications"
    rm -rf "$HOME/Applications/${PLUGIN}.app"
    cp -r "${BUILD_DIR}/Standalone/${PLUGIN}.app" "$HOME/Applications/"
    echo "  [OK] Standalone: $HOME/Applications/${PLUGIN}.app"
else
    echo "  [WARN] Standalone app not found; build with -DGLORP_BUILD_STANDALONE=ON"
fi

echo
echo "=== ${PLUGIN} installed. Rescan plugins in your DAW. ==="
echo "Samples are not bundled. Drag a .suitefactory pack onto the plugin window."
echo "See NOTICE.md for sample licences and docs/EXPANSIONS.md for pack authoring."
