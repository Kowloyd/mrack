# MF Modular Rack

Modularni rack efekata za ličnu upotrebu (VST3, AU, Standalone), zasnovan na ponašanju Moogerfooger pedala opisanom u
uputstvima. DSP je napisan od nule; nema Moog koda, firmvera, logotipa ni izgleda pedala. Nije povezano sa kompanijom Moog Music.

![Rack](docs/gui/rack.png)

- **BUILD.md** – kako da dobiješ plugin za Windows ili macOS
- **DSP_NOTES.md** – šta je modelovano, iz kojih podataka, i koliko vjerno
- **ARCHITECTURE.md** – kako je kod organizovan
- **PROJECT_STATUS.md** – šta radi, šta je provjereno, šta nije

## Upotreba

| Radnja | Kako |
|---|---|
| Dodaj modul | `+ ADD MODULE` (do 4 komada od svakog tipa) |
| Poveži zvuk | vuci sa `OUT` na `IN`. Čuje se samo ono što stigne do `BUS A–D` |
| Moduliraj | vuci sa plavog džeka (LFO, ENV, RANDOM, SEQ, CV modula) na bilo koji potenciometar |
| Modulacija zvukom | vuci sa `OUT` ili `INPUT` na potenciometar |
| Feedback | poveži izlaz nazad na raniji modul; kabl postaje narandžast i isprekidan |
| Iskopčaj | povuci kabl iz `IN` džeka i pusti u prazno, ili klik na kabl |
| Podesi kabl | klik na kabl, ili kartica `CABLES` |
| Fino podešavanje | Shift + vučenje; dvoklik vraća početnu vrijednost; desni klik: unos broja, MIDI Learn |
| Premjesti modul | vuci za naslov |
| Sekvencer | crtaj po koracima; donja ivica koraka pali i gasi gate |
| Šansa po koraku | u sekvenceru uključi `CHANCE` i nacrtaj vjerovatnoću svakog koraka |
| Sačuvaj od Random-a | modul: meni `...`; kontrola: desni klik; kabl: `LOCK` |
| Zaustavi feedback | `KILL FB` |

Boje: svijetlosivo = zvuk, plavo-zeleno = modulacija, narandžasto = feedback ili aktivno.
