# Arhitektura i DSP

## Folderi

```
core/include/smfx/   javni interfejs jezgra
  dsp/               Primitives (filteri, linije, grain, oversampling), Stft, Effect (interfejs i katalog)
  Project.h          cijelo muzičko stanje; samo podaci
  Sequencer.h        pozicija u pjesmi -> korak, ratchet, gate
  Voice.h Engine.h   zvučni motor
  Randomizer.h State.h Presets.h
core/src/dsp/engines jedan fajl po modulu
plugin/src/          JUCE procesor i interfejs
tests/ tools/        testovi i WAV renderer
```

## Tok signala

```
ulaz -> Input gain -> istorija (5,5 s) -> do 4 glasa istovremeno -> Mix -> Output -> limiter
                                             |
                      glas = jedan korak: matrica rutiranja + 16 unaprijed napravljenih modula
sekvencer + MIDI + transport -> okidanje glasova     mod matrica -> parametri
```

- **Glas** je jedan okinuti korak. Novi korak dobija novi glas, a starom se ulaz stiša za 5 ms, pa repovi odzvanjaju bez klika.
- **Istorija** suvog ulaza daje modulima materijal od prije koraka, pa Freeze, Granular i Pitch rade od prvog uzorka. Zato u lancu ti moduli na početku koraka čitaju suvi signal, a ne izlaz modula ispred.
- **Sekvencer nema stanje**. Korak se računa iz PPQ pozicije, pa loop, skok i promjena tempa uvijek daju isti rezultat. Vjerovatnoća i Random smjer su heš od sjemena i rednog broja koraka, pa je svaki render ponovljiv.
- **Tačnost**: blok se dijeli na granici svakog događaja, a najduži komad je 32 uzorka, što je i kontrolni korak parametara.

## Pravila rada u realnom vremenu

- Memorija se rezerviše samo u `prepare()`. Linije kašnjenja se resetuju u jednom koraku, bez brisanja memorije.
- Izmjene iz interfejsa idu kao kompletna kopija projekta kroz trostruki bafer bez zaključavanja.
- Svaka petlja povratne sprege prolazi kroz ograničavač na ±4, izlaz modula na ±8. NaN i beskonačno na ulazu postaju nula, a modul koji ih proizvede se resetuje.
- Denormalni brojevi se gase na x86 i ARM64.

## Latencija

Osnovna je 96 uzoraka i ne mijenja se kada dodaš distorziju (24 uzorka po modulu, 4x oversampling). Spectral FX dodaje jedan FFT okvir: 1024 uzorka do 50 kHz, 2048 do 100 kHz, 4096 iznad. Grane se međusobno poravnavaju, pa paralelno rutiranje ne pravi češljasti filter.

## Moduli

| Modul | Osnova |
|---|---|
| Delay | Hermite linija; BBD takt zavisi od vremena; traka sa klizanjem; Reverse sa dvije glave; difuzija u petlji; grain oblak |
| Reverb | FDN sa 8 linija i Hadamard matricom; Spring ima disperzivni lanac od 36 allpass filtera; Shimmer pitch u petlji; Gated prati ulaz |
| Distortion | 10 krivih, 4x oversampling linearne faze, uklanjanje DC-a |
| Filter | TPT SVF, ladder sa zasićenom petljom, comb, formanti, rezonatori |
| Modulation | linije kašnjenja, 8-stepeni phaser, Rotary sa skretnicom, Hilbert pomjerač |
| Stutter | prsten snimljenog materijala i prozor čitanja; 10 pravila za brzinu, smjer, visinu i pomak |
| Bitcrusher | tri kvantizacije, džiter takta, usrednjavanje, preklapanje, XOR greške |
| Tape | histereza, wow i flutter, gubici glave prema brzini, izbočina u basu, šum, kompresija |
| Pitch | dvije preklopljene glave; formanti kroz 10 opsega spektralne ovojnice |
| Freeze | spektralna resinteza, petlja sa pretapanjem, mreža bez gubitaka, grain |
| Ring Mod | diodni prsten, talasi bez aliasinga, FM, četiri neharmonska nosioca, praćenje visine |
| Compressor | VCA (RMS), FET, Opto sa dva otpuštanja, pumpanje po tempu, tranzijentni |
| Granular | do 24 zrna po oblaku |
| Spectral | STFT, Hann, 75 % preklapanja |
| Dynamics | gate sa histerezom, ekspander, tranzijenti, tri opsega, obrada ovojnice |
| Experimental | pomjerač u petlji, glitch, vremenska glava, gubitak paketa, Lorenz haos, sinusni waveshaper |

## Dodavanje algoritma

1. Upiši ime u `Catalog.cpp`.
2. Dodaj granu u fajlu modula.
3. Dodaj korekcije u `tune()` u `Factory.cpp` ako su potrebne.

Testovi sami obuhvataju novi algoritam: da se čuje, da je stabilan, da se razlikuje od ostalih i da ne alocira memoriju.

## Format zapisa

Tekst sa verzijom u prvom redu (`SMFX-PROJECT 1`). Nepoznati redovi se preskaču, a nedostajući dobijaju podrazumijevane vrijednosti. Prelaz na novu verziju ide u `migrate()` u `State.cpp`.
