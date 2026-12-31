# Noise Division v2.53.1

## DECANT 1.0.1: its models are found wherever you put the folder
- **Windows: copy the whole unzipped `DECANT` folder to `C:\Program Files\Common Files\VST3`.** DECANT now searches the whole VST3 folder for its models, also in subfolders (the DECANT folder, the suite's folder, or the model files on their own).
- While a model is missing, DECANT notices when something new is put in the VST3 folder and looks again by itself.
- Its messages say where the folder goes, and OPEN FOLDER opens the VST3 folder.
- New install notes in DECANT's download.

## Website
- DECANT's Install section and manual say where the model files are, on Windows and on a Mac.

## Checks (DECANT)
- The plugin tests, with a new one for the model files put in the VST3 folder in six ways: all OK. pluginval, strictness 10: SUCCESS.
- Linux only here: the Windows and macOS folders themselves were not tried.

## Open source
- The plugins are open source under the **GNU AGPL v3** (`LICENSE`; `NOTICE.md` says what it covers). The names, the logos and the website's contents are not part of it.
- A code signing policy page on the website. The Windows install notes also say how to remove a plugin.
