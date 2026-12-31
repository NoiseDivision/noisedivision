# The plugins: CMake target name, product name (file names), Audio Unit subtype code.
PLUGINS="SHEAR:SHEAR:Shea PeakSlayer:PEAKSLAYER:Pksl MASTERFUSE:MASTERFUSE:Tknb SPECTRAKILL:SPECTRAKILL:Spkl CHAINR:CHAINR:Rcol FLASHOVER:FLASHOVER:Pyre SNAPLINE:SNAPLINE:Flat TRANSPLANT:TRANSPLANT:Trpl VITALS:VITALS:Vtls MERGE:MERGE:Mrge ALLOY:ALLOY:Aloy SOLID:SOLID:Sold SAUCE:SAUCE:Sauc HAZMAT:HAZMAT:Hzmt BASSYNCER:BASSYNCER:Bsyn AZIMOTH:AZIMOTH:Azmt SPOTLIGHT:SPOTLIGHT:Sptl TARNISH:TARNISH:Trns QUENCH:QUENCH:Qnch BRUNT:BRUNT:Brnt RECALL:RECALL:Rcll TARE:TARE:Tare VERDICT:VERDICT:Vrdc STITCH:STITCH:Stch ALLIGATER:ALLIGATER:Algt WAVER:WAVER:Wavr TMINUS:T-MINUS:Tmns DECANT:DECANT:Dcnt BACKDRAFT:BACKDRAFT:Bkdf"
AU_MANUFACTURER="Nsdv"
# Plugins that take MIDI input (CHAINR: MIDI notes can be its trigger; BASSYNCER: the bass notes; ALLIGATER: notes trigger and switch patterns) are Audio Unit "music effects" (aumf), not "aufx".
AU_MUSIC_EFFECTS="SHEAR CHAINR BASSYNCER ALLIGATER"
# Plugins that are instruments (MERGE: MIDI plays the compound; BACKDRAFT: MIDI plays the riser) are Audio Unit "music devices" (aumu).
AU_INSTRUMENTS="MERGE BACKDRAFT"
# Plugins whose downloads have no standalone app: they only make sense inside a DAW. VITALS (meters what the computer plays)
# and DECANT (works on a finished song file) have one.
NO_STANDALONE="SHEAR PEAKSLAYER MASTERFUSE SPECTRAKILL CHAINR FLASHOVER SNAPLINE TRANSPLANT MERGE ALLOY SOLID SAUCE HAZMAT BASSYNCER AZIMOTH SPOTLIGHT TARNISH QUENCH BRUNT RECALL TARE VERDICT STITCH ALLIGATER WAVER T-MINUS BACKDRAFT"

# readme <template> <name> <what the .vst3 is called in the text> <has an app: true/false>
readme() {
  if [ "$4" = true ]; then sed -e '/^\[\/\{0,1\}APP\]$/d' -e "s/{PRODUCT}/$2/g" -e "s/{VST3}/$3/g" "$1"
  else sed -e '/^\[APP\]$/,/^\[\/APP\]$/d' -e "s/{PRODUCT}/$2/g" -e "s/{VST3}/$3/g" "$1"; fi
}
