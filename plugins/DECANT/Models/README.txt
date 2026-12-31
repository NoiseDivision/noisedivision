The downloads from the website have the models inside DECANT's VST3 already (Contents/Resources/Models):
nothing to do there but put the whole unzipped DECANT folder in the VST3 folder, where DECANT searches for them.
This folder is for your own builds.

Put DECANT's model files in this folder before you build. The build copies them to the folder the plugin
reads from, so DECANT finds them by itself:

  macOS:    ~/Library/Application Support/Noise Division/DECANT/Models
  Windows:  %APPDATA%\Noise Division\DECANT\Models
  Linux:    ~/.config/Noise Division/DECANT/Models

The files (keep their names):

  4-SOURCE (the usual one, 84 MB)
    ggml-model-htdemucs-4s-f16.bin

  FINE-TUNED (best, slower; all four, 4 x 84 MB)
    ggml-model-htdemucs_ft_drums-4s-f16.bin
    ggml-model-htdemucs_ft_bass-4s-f16.bin
    ggml-model-htdemucs_ft_other-4s-f16.bin
    ggml-model-htdemucs_ft_vocals-4s-f16.bin

  LIVE's light model (all four, 4 x 35 MB)
    drums-9619578f.pth
    bass-8d85a5bd.pth
    other-b52fbbf7.pth
    vocals-b62c91ce.pth

You can also put them straight into the folder above (DECANT's OPEN FOLDER button opens it), or leave them
in Downloads: DECANT looks there too.
