#!/usr/bin/env bash
# Reinstall just the compiled plugins into the current user's plugin folders.
set -euo pipefail

REPO_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)"
BUILD_DIR="$REPO_DIR/build/GlorpDrums_artefacts/Release"
PLUGIN="Suite Drum Factory"

mkdir -p "$HOME/.vst3" "$HOME/.lv2"

if [ -d "$BUILD_DIR/VST3/$PLUGIN.vst3" ]; then
    rm -rf "$HOME/.vst3/$PLUGIN.vst3"
    cp -r "$BUILD_DIR/VST3/$PLUGIN.vst3" "$HOME/.vst3/"
    echo "Updated $HOME/.vst3/$PLUGIN.vst3"
else
    echo "VST3 not built" >&2
fi

if [ -d "$BUILD_DIR/LV2/$PLUGIN.lv2" ]; then
    rm -rf "$HOME/.lv2/$PLUGIN.lv2"
    cp -r "$BUILD_DIR/LV2/$PLUGIN.lv2" "$HOME/.lv2/"
    echo "Updated $HOME/.lv2/$PLUGIN.lv2"
else
    echo "LV2 not built" >&2
fi

if [ -x "$BUILD_DIR/Standalone/$PLUGIN" ]; then
    mkdir -p "$HOME/.local/bin"
    install -m 755 "$BUILD_DIR/Standalone/$PLUGIN" "$HOME/.local/bin/$PLUGIN"
    ln -sfn "$PLUGIN" "$HOME/.local/bin/suite-drum-factory"
    mkdir -p "$HOME/.local/share/icons/hicolor/512x512/apps" "$HOME/.local/share/applications"
    install -m 644 "$REPO_DIR/assets/factory_app_icon.png" \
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
    echo "Updated $HOME/.local/bin/$PLUGIN"
    echo "Run it with: suite-drum-factory"
elif [ -d "$BUILD_DIR/Standalone/$PLUGIN.app" ]; then
    mkdir -p "$HOME/Applications"
    rm -rf "$HOME/Applications/$PLUGIN.app"
    cp -r "$BUILD_DIR/Standalone/$PLUGIN.app" "$HOME/Applications/"
    echo "Updated $HOME/Applications/$PLUGIN.app"
fi

echo "Rescan plugins in your DAW."
