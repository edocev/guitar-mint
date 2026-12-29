#!/bin/sh
# install.sh           build the release version and add it to this user's applications menu
# install.sh --remove  take it away again; settings and sounds stay in ~/.config/guitar-and-mic
set -e
cd "$(dirname "$0")/.."
program="$HOME/.local/bin/guitar-and-mic"
entry="${XDG_DATA_HOME:-$HOME/.local/share}/applications/guitar-and-mic.desktop"
if [ "$1" = --remove ]; then
  rm -f "$program" "$entry" "${XDG_CONFIG_HOME:-$HOME/.config}/autostart/guitar-and-mic.desktop"
  echo "Removed."
  exit
fi
cmake --preset release >/dev/null
cmake --build --preset release --target guitar_rig -j "$(nproc)" | tail -1
mkdir -p "$(dirname "$program")" "$(dirname "$entry")"
# A new file instead of writing over the old one, which may be running.
cp "build/release/src/guitar_rig_artefacts/RelWithDebInfo/Guitar and Mic" "$program.new"
strip "$program.new"
mv "$program.new" "$program"
cat > "$entry" <<END
[Desktop Entry]
Type=Application
Name=Guitar and Mic
Comment=Guitar pedalboard, and a clean mic for calls
Exec="$program"
Icon=audio-input-microphone
Categories=AudioVideo;Audio;
StartupWMClass=Guitar and Mic
END
echo "Installed. Open \"Guitar and Mic\" from the menu."
