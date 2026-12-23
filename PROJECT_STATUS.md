# Status – verzija 1.0.0

## Provjereno (Linux x64, GCC 13, JUCE 9.0.7)
- Kompajlira se: VST3 i Standalone.
- `CoreTests` 89/89: frekvencije, nagibi, vremena, samooscilacija na 44.1–192 kHz, aliasing, feedback, graf, bez alokacija
  u audio niti, 300 nasumičnih patcheva, svih 100 fabričkih preseta.
- AddressSanitizer, UndefinedBehaviorSanitizer i ThreadSanitizer na jezgru: čisto.
- `PluginTests`: gotov VST3 učitan u JUCE hostu, stanje, undo, MIDI Learn, preseti, povlačenje kablova, skaliranje 75–150 %.
- Opterećenje na testnoj mašini, 48 kHz: oko 0.3–1.1 % jednog jezgra po modulu; sva 32 modula oko 23 %.

## Nije provjereno
- **Windows i macOS build, i AU format:** kod i CI su pripremljeni, ali nisu pokrenuti.
- Rad u pravom DAW-u (Logic, Live, Reaper, Cubase...).
- Poređenje sluhom ili mjerenjem sa stvarnim pedalama.

## Odstupanja od specifikacije
- Rack i Patch su jedan ekran, a modulacija, sekvencer, mikser i lista kablova su kartice ispod njega (sveden izgled).
- Ime je "MF Modular Rack" umjesto "Moogfooger Modular Rack"; 105 se zove "Filter Array".
- Busevi nemaju poseban Wet/Dry: suvi signal se dobija kablom `INPUT > BUS`.
- LFO nema svoj Offset i Glide: svaki CV kabl ima Offset i Slew. Korisnički talas LFO-a zamjenjuje sekvencer.
- LFO nema dugme Reset: faza se vraća na početak kada host krene.
- Vjerovatnoća u sekvenceru je po traci, ne po koraku.
- Phaser ima jednu kontrolu (Reson), jer su rezonanca i feedback isto kolo.
- "Preserve" kod Random-a radi preko zaključavanja modula (meni `...`), koje čuva i njegove kablove; pojedinačni parametri i kablovi se ne zaključavaju.
- Najviše 16 feedback kablova i 500 ms dodatnog kašnjenja po kablu.
- MIDI Clock radi u Standalone verziji i hostovima koji ga prosljeđuju; u VST3 se koristi tempo hosta.
- AU je prijavljen kao običan Audio FX, da bi ga Logic ponudio na audio kanalima. Logic takvim efektima ne šalje MIDI, pa MIDI Learn
  tamo ne radi; koristi automatizaciju ili Logic-ove Controller Assignments.

## Sljedeće
Prvi Windows/macOS build, provjera u DAW-u, pa fino podešavanje zvuka po sluhu.
