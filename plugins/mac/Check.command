#!/bin/zsh
set -eu
cd "$(dirname "$0")"
for suffix in app vst3 clap component
do
  bundle="Resonant Grand.$suffix"
  /usr/bin/file "$bundle/Contents/MacOS/Resonant Grand"
  /usr/bin/plutil -lint "$bundle/Contents/Info.plist"
  /usr/bin/codesign --verify --strict --verbose=2 "$bundle"
done
if [[ -d "$HOME/Library/Audio/Plug-Ins/Components/Resonant Grand.component" ]]
then
  /usr/bin/auval -v aumu RGrd Nfox
else
  echo 'Audio Unit not installed in the user folder. Skipping auval.'
fi
