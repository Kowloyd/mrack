# Arhitektura

```
Core/      čist C++17, bez JUCE i bez zavisnosti
  Params      jedina tabela svih parametara: ID, opseg, podrazumijevana vrijednost, tekst
  Modules/    osam procesora, svaki u svom fajlu
  Patch       kompletno stanje: moduli, kablovi, vrijednosti, MIDI mapa; tekstualni format; validacija; redoslijed grafa
  Randomiser  deterministički generator (isti seed = isti patch)
  Engine      izvršavanje u realnom vremenu: graf, feedback, modulacija, sekvencer, busevi, master
Plugin/    JUCE omotač: host parametri, stanje projekta, undo, MIDI, preseti
GUI/       Rack (moduli, kablovi), Dock (modulacija, sekvencer, mikser, lista kablova), Browser, Editor
Tests/     CoreTests (mjerenja), ThreadTest, PluginTests (učitava gotov VST3 i crta GUI)
```

## Odluke
- **Automatizacija:** fiksnih 32 mjesta (8 tipova × 4). Svih 697 parametara je uvijek registrovano, sa ID-jem poput `lpf2.cutoff`.
  Dodavanje, brisanje i premještanje modula ih ne mijenja. Hostovi uz njih mogu prikazati i MIDI CC parametre koje JUCE dodaje za VST3.
- **Graf:** redoslijed se računa pretragom u dubinu od ulaza. Kabl koji zatvara krug postaje feedback i čita iz bafera sa
  kašnjenjem od najmanje 32 uzorka. Rezultat zato ne zavisi od veličine bafera u DAW-u.
- **Zamjena grafa:** novi graf se pravi van audio niti i predaje atomskim pokazivačem. Zvuk se spusti i podigne za oko 5 ms.
  Audio nit ne alocira i ne zaključava (testirano).
- **CV:** normalizovan na −1..1 i sabira se na skali potenciometra 0..1: količina 50 % je pola hoda, bez obzira na jedinicu.
  Više izvora na istom cilju se sabira, pa se zbir ograniči. Svaki kabl ima Amount, Offset, Min, Max i Slew.
- **Preset:** čitljiv tekst, prvi red `MFRACK 1` je verzija. Nepoznati redovi se preskaču, neispravne veze odbacuju.
  Isti tekst služi za stanje projekta i za undo.
- **Feedback zaštita:** *Control* drži energiju petlje automatski; *Advanced* pušta samooscilaciju, sa mekim plafonom.
  Iza svega su limiter na masteru i zamjena neispravnih vrijednosti tišinom.
