#!/usr/bin/env bash
# DECANT's model files, for the downloads: fetched once (kept in a cache folder), each checked against its
# SHA-256, then copied into the folder given, with the licences beside them.
#   bash scripts/decant-models.sh <destination folder>
# The plugin finds them there (inside its own VST3 bundle: DECANT.vst3/Contents/Resources/Models).
set -euo pipefail
dest="$1"; cache="${DECANT_MODEL_CACHE:-.cache/decant-models}"
hf="https://huggingface.co/datasets/Retrobear/demucs.cpp/resolve/main"
zen="https://zenodo.org/records/3370489/files"
files=(
  "$hf/ggml-model-htdemucs-4s-f16.bin|72b17c42d308982ddb5069bc3bf48b81a5aac4cb6516e4366c0fa7cef6df0064"
  "$hf/ggml-model-htdemucs_ft_drums-4s-f16.bin|cda268755cc80deb5f4616a99f9d09f26bc5ce3882aa35e0bc504708a12604bb"
  "$hf/ggml-model-htdemucs_ft_bass-4s-f16.bin|e6ded215aa15fb4eff7a37f3a51fd596ee17c94ae0ddb7ef3f2f6ecf8b86cdb5"
  "$hf/ggml-model-htdemucs_ft_other-4s-f16.bin|cbc315571584d512e7853c9d40a499182393a7f4155cb8723a9040a685c2435b"
  "$hf/ggml-model-htdemucs_ft_vocals-4s-f16.bin|19186500a45a551a034d96e9500415ebe73c8bd570bf55337ddc8cc8f53a9120"
  "$zen/drums-9619578f.pth|9619578f885c54737cb0234f9f9a4a679ee4f31438fd77fd1dbe02bb16c2da0a"
  "$zen/bass-8d85a5bd.pth|8d85a5bd3f996a8867fca0e8442e077e5a3f5ec747a6112742452a8f347b39c8"
  "$zen/other-b52fbbf7.pth|b52fbbf76479e752bd72e02304c602ac7802aa5bfbfb9cd12054b2695d5093ab"
  "$zen/vocals-b62c91ce.pth|b62c91cedbc7a066f1778ead5b5cecb377aa3a46a31af1cce7c5c8769339d083"
)
sha() { if command -v sha256sum > /dev/null; then sha256sum "$1" | cut -d' ' -f1; else shasum -a 256 "$1" | cut -d' ' -f1; fi; }
mkdir -p "$cache" "$dest"
for f in "${files[@]}"; do
  url="${f%%|*}"; want="${f##*|}"; name="$(basename "$url")"
  if [ ! -f "$cache/$name" ] || [ "$(sha "$cache/$name")" != "$want" ]; then
    echo "DECANT models: downloading $name"
    curl -fL --retry 5 --retry-delay 10 -o "$cache/$name.part" "$url?download=1"
    got="$(sha "$cache/$name.part")"
    if [ "$got" != "$want" ]; then echo "::error::$name: SHA-256 $got, expected $want"; exit 1; fi
    mv "$cache/$name.part" "$cache/$name"
  fi
  cp "$cache/$name" "$dest/$name"
done
cp scripts/decant-models-NOTICES.txt "$dest/THIRD-PARTY-NOTICES.txt"
echo "DECANT models: $(ls "$dest" | wc -l | tr -d ' ') files in $dest ($(du -sh "$dest" | cut -f1))"
