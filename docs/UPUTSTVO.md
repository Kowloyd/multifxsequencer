# Uputstvo za korišćenje

## Prvi zvuk

1. Stavi plugin na audio kanal i pokreni DAW. U Standalone verziji pritisni **Play**.
2. Klikni korak, pa klikni efekat u redu ispod koraka. Možeš i prevući efekat na bilo koji korak.
3. Izaberi algoritam i preset u panelu lijevo.

**Shift + klik** na efekat dodaje još jedan u isti korak. Korak prima do četiri različita modula (A-D). Isti modul ne može dva puta u isti korak.

## Koraci

| Radnja | Kako |
|---|---|
| Izbor više koraka | Shift + klik ili Cmd/Ctrl + klik |
| Zamjena mjesta | prevuci korak na korak |
| Kopiranje | Alt + prevlačenje, ili Cmd/Ctrl + C, V, D |
| Uključi/isključi | dupli klik |
| Brisanje | Delete |
| Sve opcije | desni klik |

Tri stanja koraka:

- **Empty**: nema efekta, signal prolazi nepromijenjen, korak traje normalno.
- **Active**: efekti rade.
- **Skip**: ponašanje bira meni *Skip*. **Jump** izbacuje korak iz niza, **Hold** produžava prethodni korak bez novog okidanja, **Repeat** ponovo okida prethodni korak.

*Enabled* isključuje efekte koraka, a *Mute* utišava cijeli korak.

## Rutiranje

**Serial** veže efekte jedan za drugim, **Parallel** ih dijeli u grane, **Hybrid** otvara matricu. U matrici prevuci ćeliju da odrediš nivo, a dupli klik je uključuje ili isključuje. Narandžaste ćelije su povratna sprega; ona je ograničena i ne može da pobjegne.

## Random

*Amount* određuje koliko se mijenja, a dugmad biraju šta. Isto sjeme (seed) sa istim podešavanjima uvijek daje isti rezultat: isključi *New seed each time* da bi ga ponovio. **Lock** štiti korak ili efekat, a desni klik na potenciometar zaključava parametar ili mu zadaje najmanju i najveću vrijednost.

## Modulacija i MIDI

- Desni klik na potenciometar efekta, pa *Modulate with* pravi vezu. Dubinu mijenjaš na kartici **Mod**.
- Desni klik na makro ili master potenciometar, pa *MIDI learn*, pa pomjeri kontroler.
- MIDI note 36-51 (C1 u većini programa sa C3 = 60) drže korake 1-16, i kada DAW stoji.
- Automatizacija iz DAW-a: master kontrole, 8 makroa, izbor paterna, uključenje i nivo svakog koraka. Parametre efekata automatizuješ preko makroa.

## Preseti

Tri nivoa: algoritam, preset efekta i preset cijelog paterna. Kartica **Presets** čuva i cijele projekte. Zvjezdica označava omiljene. Fabrički preseti se ne mogu obrisati ni prepisati.

## Savjeti

- **Freeze**, **Beat Repeat** i **Random Glitch** koriste ono što se čulo neposredno *prije* koraka. Stavi ih korak poslije akorda ili udarca. Ostali Stutter algoritmi puste prvi isječak i zatim ga ponavljaju.
- **Tail** određuje koliko dugo delay i reverb odzvanjaju poslije svog koraka.
- **Spectral FX** dodaje latenciju od jednog FFT okvira (oko 21 ms na 48 kHz), koju DAW sam kompenzuje. Za svirku uživo ga izbjegavaj.
- Za eksterni sidechain u kompresoru izaberi *Sidechain: External* i poveži ulaz u DAW-u.
