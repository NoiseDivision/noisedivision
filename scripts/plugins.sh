# The plugins: CMake target name, product name (file names), Audio Unit subtype code.
PLUGINS="KRUSH:KRUSH:Krsh PeakSlayer:PEAKSLAYER:Pksl MASTERFUSE:MASTERFUSE:Tknb SPECTRAKILL:SPECTRAKILL:Spkl DARK:DARK:Dark SHRAPNEL:SHRAPNEL:Shrp CHAINR:CHAINR:Rcol FLASHOVER:FLASHOVER:Pyre SNAPLINE:SNAPLINE:Flat TRANSPLANT:TRANSPLANT:Trpl VITALS:VITALS:Vtls MERGE:MERGE:Mrge FEVER:FEVER:Fevr ALLOY:ALLOY:Aloy SOLID:SOLID:Sold SAUCE:SAUCE:Sauc HAZMAT:HAZMAT:Hzmt BASSYNCER:BASSYNCER:Bsyn"
AU_MANUFACTURER="Nsdv"
# Plugins that take MIDI input (CHAINR: MIDI notes can be its trigger; BASSYNCER: the bass notes) are Audio Unit "music effects" (aumf), not "aufx".
AU_MUSIC_EFFECTS="CHAINR BASSYNCER"
# Plugins that are instruments (MERGE: MIDI plays the compound) are Audio Unit "music devices" (aumu).
AU_INSTRUMENTS="MERGE"
# Plugins that are built without a standalone app (they only make sense inside a DAW).
NO_STANDALONE="TRANSPLANT"
