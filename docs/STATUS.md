# Status 0.1.0

## Provjereno na Linuxu (GCC 13; jezgro i sa Clang 18)

- Jezgro, VST3 i Standalone se kompajliraju. VST3 je učitan i pokrenut u JUCE test hostu: zvuk, stanje, promjena sample rate-a, mono i stereo.
- `smfx_tests`: 113 algoritama pojedinačno (čuje se, stabilan je, razlikuje se od ostalih, ne alocira memoriju), tačnost koraka na uzorak pri raznim veličinama bloka, Empty/Skip, ratchet, vjerovatnoća, transport, MIDI i MIDI clock, rutiranje, randomizacija, preseti, modulacija, 44,1-192 kHz, NaN/Inf na ulazu.
- Isti testovi pod AddressSanitizer-om i UndefinedBehaviorSanitizer-om, a predaja projekta između niti i pod ThreadSanitizer-om.

## Nije provjereno

- **macOS i Windows build.** Kod je pisan za obje platforme i CI je spreman, ali nijednom nije pokrenut.
- **AU**, Logic Pro, Ableton, Cubase, Reaper i ostali pravi DAW-ovi.
- **Slušni test.** Nivoi i ponašanje su izmjereni, ali presete niko nije slušao ni dotjerivao na uho.
- Sopstveni MIDI kontroleri i pravi MIDI clock izvor.

## Svjesna ograničenja

- Četiri efekta po koraku, svaki modul najviše jednom u istom koraku.
- Parametri pojedinačnih efekata nisu direktno u DAW automatizaciji (bilo bi ih preko 12.000), nego preko makroa.
- 629 preseta efekata nastaje od 5-6 karaktera po modulu, sa korekcijama po algoritmu. Eksperimentalni modul ima posebne za svaki algoritam.
- Formanti u Pitch modulu su 10-opsežna aproksimacija, a ne LPC ili PSOLA.
- Taktna mjera iz DAW-a se ne koristi: niz ide po četvrtinkama od početka pjesme.
- Nema instalera (.pkg/.exe), potpisivanja ni notarizacije.

## Predlog za sljedeću fazu

1. Pokrenuti CI, pa `pluginval` i `auval`.
2. Preslušati i dotjerati presete na klaviru, orkestru i bubnjevima.
3. Instaleri i potpisivanje.
