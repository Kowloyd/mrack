# DSP

"Iz uputstva" znači da su opseg ili ponašanje uzeti iz priloženih originalnih uputstava. Šeme i mjerenja stvarnih pedala
nisu bili dostupni, pa je ovo modelovanje po dokumentaciji i poznatoj topologiji, a ne kopija konkretnog primjerka.

| Modul | Model | Iz uputstva | Dodato |
|---|---|---|---|
| 101 Lowpass | nelinearni tranzistorski ladder, implicitna povratna petlja, oversampling | 15 Hz–12 kHz, 2/4 pola, oscilacija iznad 8, envelope do 5 oktava, Fast/Smooth | Attack, Release, Sens, Wild |
| 102 Ring Mod | idealni množač, fazno stabilan nosilac | 0.6 Hz–4 kHz, LFO 0.1–25 Hz sinus/kvadrat, samo zbir i razlika frekvencija | još 3 talasa, curenje nosioca |
| 103 Phaser | 6/12 all-pass stepeni sa rezonancom bez kašnjenja | sredina oko 1.2 kHz, razmak oko 2 oktave, Sweep 6 oktava, LFO 0.01–250 Hz, Main/Aux | Spread, stereo izlaz |
| 104 Delay | BBD: fiksan broj ćelija, promjenljiv takt | 40–400 / 80–800 ms, filteri 3.0 / 1.7 kHz, 6 LFO talasa, oscilacija iznad 8 | Tone |
| 105 Filter Array | 8 rezonantnih filtera sa AD envelopama | Bass/Mids frekvencije, oblici Envelope kontrole, LFO 0.08–20 Hz | Seed, Length, Sync; **patterni su originalni** |
| 107 Freq Box | VCO sa hard sync, FM, envelope follower, VCA | 25 Hz–1.6 kHz, trougao>pila>kvadrat>puls, envelope do 8 oktava | Drone |
| 108 Cluster Flux | modulisani delay po kanalu | 0.6–10 / 5–50 ms, bipolarni feedback, 6 LFO talasa | Spread |
| 109 Saturator | 4 krive, bias, tilt | – (MF-109S je softver, ne istorijska pedala; urađeno po sluhu/namjeni) | sve |

Oversampling: polifazni half-band all-pass filteri (minimalna latencija, bezbjedni u petljama). `Quality` na masteru:
Eco / Normal / High = 1/2/4× za 101 i 2/4/8× za 107 i 109. Delay pri promjeni vremena mijenja takt, pa se visina savija
kao kod BBD uređaja i nema klikova. Kompander i šum BBD-a nisu modelovani.
