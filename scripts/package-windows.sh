#!/usr/bin/env bash
# Makes <PRODUCT>-Windows.zip for each plugin (the .vst3, the standalone .exe unless the plugin is in
# NO_STANDALONE, and install notes),
# and NoiseDivision-Suite-Windows.zip with all of them.
set -euo pipefail
cd "$(dirname "$0")/.."
source scripts/plugins.sh
rm -rf stage dist && mkdir -p stage dist

for entry in $PLUGINS; do
  IFS=: read -r target product code <<< "$entry"
  art="build/$target/${target}_artefacts/Release"
  dir="stage/$product"
  mkdir -p "$dir"
  cp -R "$art/VST3/$product.vst3" "$dir/"
  # DECANT: its models go inside its VST3 (the standalone app finds them there too, beside it or once installed)
  [ "$product" = "DECANT" ] && bash scripts/decant-models.sh "$dir/$product.vst3/Contents/Resources/Models"
  if [[ " $NO_STANDALONE " == *" $product "* ]]; then
    # no standalone app: leave its paragraph out of the notes
    sed -e "s/, and {PRODUCT}.exe\././" -e "s/{PRODUCT}/$product/g" -e '/^STANDALONE APP$/,/^$/d' scripts/install-windows.txt > "$dir/How to install.txt"
  else
    cp "$art/Standalone/$product.exe" "$dir/"
    sed "s/{PRODUCT}/$product/g" scripts/install-windows.txt > "$dir/How to install.txt"
  fi
  [ "$product" = "DECANT" ] && cp scripts/install-windows-decant.txt "$dir/How to install.txt"   # (its whole folder goes in, with the models)
  app=true; [[ " $NO_STANDALONE " == *" $product "* ]] && app=false
  readme scripts/readme-windows.txt "$product" "$product.vst3" $app | sed 's/$/\r/' > "$dir/README.txt"
  (cd stage && 7z a -tzip "../dist/$product-Windows.zip" "$product" > /dev/null)
  echo "made dist/$product-Windows.zip"
done

# the full suite: one folder per plugin, one set of install notes
suite="stage/suite/Noise Division Suite"
mkdir -p "$suite"
for entry in $PLUGINS; do
  IFS=: read -r target product code <<< "$entry"
  mkdir -p "$suite/$product"
  cp -R "stage/$product/$product.vst3" "$suite/$product/"
  [ -f "stage/$product/$product.exe" ] && cp "stage/$product/$product.exe" "$suite/$product/"
done
cp scripts/install-windows-suite.txt "$suite/How to install.txt"
readme scripts/readme-windows.txt "The plugin suite" "<plugin>.vst3" true | sed 's/$/\r/' > "$suite/README.txt"
(cd stage/suite && 7z a -tzip "../../dist/NoiseDivision-Suite-Windows.zip" "Noise Division Suite" > /dev/null)
echo "made dist/NoiseDivision-Suite-Windows.zip"
