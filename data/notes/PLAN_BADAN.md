# Plan badań

Plan prowadzi od montażu do ostatniego pomiaru. Każdy etap ma listę „przed startem” i „po zakończeniu”; odhaczaj je na bieżąco. Większość powtórek bierze się z trzech rzeczy: zła konfiguracja wykryta dopiero w domu, brak notatek o położeniu węzłów i włączony Repeater tam, gdzie miał być wyłączony. Te listy mają temu zapobiec.

Rozdział 5 pracy ma tabele dokładnie pod te scenariusze (S1–S8, tabela 5.1). Numery tabel podane niżej odnoszą się do obecnej wersji pracy.

---

## 1. Dane, które już są (nie usuwać)

| Plik | Co to jest | Gdzie w pracy |
|---|---|---|
| `data/logs/s0_wstepny_869618.csv` (dawniej `s1_indoor.csv`) | pomiar wstępny 10.11, prototypy na płytkach stykowych, powerbanki, 869,618 MHz, Repeater wyłączony, 82,7 min | podrozdz. 5.3, tabela 5.4 |

Najważniejsze z niego wnioski (są już w pracy):

- 6 ramek przyszło przez obce Repeatery (hops 1–9), choć RP-01 był wyłączony. Przyczyna: wspólna częstotliwość z publiczną siecią MeshCore. Repeater przekazuje każdy pakiet flood, nawet z kanału, którego nie zna.
- Obca wiadomość `RED-01 SOLAR-YAGI` (14 hopów) trafiła do logu, bo bramka miała kanał `Public`.
- Interwał 15 s był w praktyce równy 16 s (poprawione w firmware).
- Straty LT-01 przyszły serią (4 z 7 w ciągu 4 min), co wskazuje na kolizje przy zbliżonych fazach czujników (w firmware dodano losowe przesunięcie).
- Napięcie TT-01 skakało między około 3,77 a 4,16 V, bo przy zasilaniu z USB pracowała ładowarka.

Tego pomiaru nie powtarzamy. Nowy S1 jest pomiarem odniesienia w docelowej konfiguracji, a porównanie z pomiarem wstępnym pokazuje wpływ obcej sieci.

---

## 2. Montaż

### Elementy

- 3 × ogniwo 18650 Akyga 2600 mAh z PCM (TT-01, LT-01, RP-01). GW-01 zasilana z USB laptopa.
- płytki uniwersalne, HC-SR04P, rezystory 220 kΩ (4 szt.), kondensatory 100 nF (2 szt.).

### Okablowanie

| Węzeł | Połączenia |
|---|---|
| TT-01 (XIAO nRF52840) | BME280: VCC → 3V3, GND → GND, SDA → D4, SCL → D5. Ogniwo → pady BAT+ / BAT− na spodzie XIAO. Dzielnik napięcia jest na płytce XIAO, nic nie dokładać. |
| LT-01 (XIAO ESP32-S3) | HC-SR04P: VCC → **3V3** (nie 5V), GND → GND, Trig → D1, Echo → D2 **bezpośrednio, bez dzielnika**. Dzielnik ogniwa na D0 (niżej). Ogniwo → BAT+ / BAT−. |
| RP-01 (XIAO ESP32-S3) | Dzielnik ogniwa na D0. Ogniwo → BAT+ / BAT−. |
| GW-01 (XIAO ESP32-S3) | tylko USB-C do laptopa |

Dzielnik na D0 (LT-01 i RP-01):

```
BAT+ ──[220 kΩ]──┬── D0
                 │
              [220 kΩ]   [100 nF]  (kondensator między D0 a GND, jak najbliżej pinu)
                 │          │
GND ─────────────┴──────────┘
```

Pobór dzielnika około 10 µA, pomijalny. Firmware mnoży odczyt × 2.

### Lista kontrolna montażu

- [ ] **Długość ogniwa z PCM.** Ogniwa z zabezpieczeniem są dłuższe od zwykłych 18650 (często 67–70 mm). Przymierz ogniwo w koszyku i w obudowie przed lutowaniem koszyka.
- [ ] **Polaryzacja ogniwa** sprawdzona multimetrem przed podłączeniem do BAT+ / BAT−. Odwrotna polaryzacja niszczy ładowarkę XIAO.
- [ ] **Antena przykręcona przed pierwszym włączeniem.** Nadawanie z mocą 22 dBm bez anteny może uszkodzić wzmacniacz SX1262. Złącze u.FL wciśnięte do kliknięcia.
- [ ] HC-SR04P zasilony z 3V3. Sprawdzić napis na module (HC-SR04**P**).
- [ ] Połączenia lutowane, bez płytki stykowej.
- [ ] Ogniwa naładowane do pełna (około 4,2 V) przed S7. Ładowarka XIAO ładuje powoli, więc najlepiej ładować przez noc albo zewnętrzną ładowarką.
- [ ] Obudowa: antena pionowo nad obudową, BME280 w osłonie żaluzjowej, przetworniki HC-SR04P w otworach płyty, uszczelka TPU na miejscu.

---

## 3. Pomiar prądu (do bilansu energii w pracy)

Dla TT-01, LT-01 i RP-01, każdy w docelowym firmware i konfiguracji:

1. Odłącz USB. Węzeł zasilany tylko z ogniwa.
2. Multimetr na zakresie mA **w szeregu** z ogniwem (przerwij przewód BAT+). Nie używaj miernika USB, bo zmierzy też ładowarkę i stabilizator.
3. Odczekaj 1 min po starcie (start i advert dają chwilowo większy prąd).
4. Zapisz prąd w stanie spoczynku (odbiór), kilka odczytów w odstępie 10 s. Krótkie skoki przy nadawaniu zignoruj, multimetr ich nie uśredni poprawnie.
5. Zmierz napięcie ogniwa multimetrem i porównaj z `B=` w ramce (LT-01, TT-01) albo w Repeater Status (RP-01). Różnica > 0,05 V oznacza tolerancję rezystorów; zapisz ją.

Zapisz w `data/notes/prad.csv`: węzeł, prąd odbioru [mA], napięcie multimetr [V], napięcie z ramki [V], uwagi. Średni prąd i czas pracy na 2600 mAh policzę z tego i z duty cycle.

---

## 4. Firmware i konfiguracja

Firmware z poprawionym harmonogramem ramek (średnio dokładnie 15 s, odstępy 12–18 s, losowe przesunięcie ±10%) i z pomiarem ogniwa na D0 w LT-01 i RP-01 jest skompilowany. **Wgrywaj LT-01 i RP-01 dopiero po wlutowaniu dzielnika**, bo niepodłączone D0 da przypadkowe napięcie i fałszywe alarmy baterii.

### Kolejność

1. [ ] Wgraj firmware na wszystkie 4 węzły (`pio run -e <env> -t upload` z `id55633/MeshCore`).
2. [ ] Częstotliwość: na TT-01, LT-01 i RP-01 przez USB `set freq 869.462`, potem `reboot`. Zmiany częstotliwości nie da się zrobić zdalnie, tylko przez USB. Bramka: w aplikacji, w ustawieniach radia, 869.462.
3. [ ] Kontrola na każdym węźle: `get radio` (869.462, BW 62.5, SF 8, CR 5), `get tx` (22), `ver`.
4. [ ] W aplikacji usuń z bramki kanał `Public`. Zostaw `Sensors`.
5. [ ] Zaloguj się z aplikacji do TT-01 i LT-01 jako admin (bez tego alarmy nie przyjdą jako wiadomość bezpośrednia).
6. [ ] Na obu czujnikach (Remote Management): `clock sync`, `set mode stream`, `set int 15`.
7. [ ] LT-01: `set tank 100`, `set thresh dist 30`. Zapisz wybraną wysokość zbiornika; trzeba ją wpisać w podrozdz. 5.1.
8. [ ] `status` na kanale: oba czujniki odpowiadają, tryb STREAM, `Int: 15s/...`.
9. [ ] Logger: uruchom na 2 min i sprawdź, że w konsoli pojawia się `rssi=` i że powstał plik `<nazwa>_rx.csv`. Zrób to **z telefonem połączonym przez BLE**, bo to jest punkt `\sprawdz` w pracy (podrozdz. 4.10).
10. [ ] Zamrożenie: w `id55633` commit i `git tag v1.0-badania`. Od tej chwili bez zmian w firmware do końca badań. Jeśli coś trzeba poprawić, nowy tag i powtórzenie badań z tą wersją.

### Kontrola „czy sieć jest odizolowana” (2 min, przed każdym dniem pomiarów)

RP-01 wyłączony, logger włączony. Wszystkie ramki muszą mieć `hops=0`. Każda ramka z `hops ≥ 1` przy wyłączonym RP-01 oznacza obcy Repeater, czyli zła częstotliwość na którymś węźle.

---

## 5. Zasady pomiarów

### Rozstawienie węzłów

- Węzeł na podstawce (statyw, krzesło + pudełko), antena pionowo, wysokość 1–1,5 m. Zmierz i zapisz wysokość każdego węzła w każdym punkcie.
- Co najmniej 35 cm od anteny: ciało, metal, ściana. Podczas pomiaru odejdź od węzła.
- Nie ruszaj węzłów w trakcie rejestracji. Jeśli coś przesunąłeś, zapisz godzinę.

### Czas rejestracji

- Co najmniej 10 min na punkt, czyli około 40 ramek na czujnik. Daje to dolną granicę PDR 91,2% przy braku strat.
- Start pomiaru liczy się od pierwszej ramki po ustawieniu węzła, nie od włączenia loggera. Odczekaj 30 s po ustawieniu.

### Pliki i notatki

- Jeden plik na punkt i wariant: `--output data/logs/<scenariusz>_<punkt>_<wariant>.csv`, np. `s2_p3.csv`, `s4_200m_h12.csv`, `s5_rp_off.csv`. Logger sam utworzy `<nazwa>_rx.csv`.
- Logger odmówi dopisania do istniejącego pliku o innym układzie kolumn. Zawsze nowa nazwa na nowy pomiar.
- `data/notes/pomiary.csv`, jeden wiersz na plik:
  `plik, scenariusz, punkt, start, koniec, odległość_m, wysokość_GW_m, wysokość_czujnika_m, przeszkody, moc_dBm, RP (wył./wł.), pogoda, uwagi`
- `data/notes/pozycje.csv`: `punkt, opis, współrzędne GNSS albo x/y/piętro`.
- Zdjęcie telefonem każdego rozstawienia (węzeł i otoczenie). Bardzo pomaga przy opisie w pracy i przy rysunkach.

### Przed każdym pomiarem

- [ ] RP-01 włączony lub **wyłączony fizycznie** zgodnie ze scenariuszem. „Daleko” to nie to samo co „wyłączony”.
- [ ] Nowa nazwa pliku w `--output`.
- [ ] Godzina startu zapisana.
- [ ] W konsoli loggera przychodzą ramki obu czujników.

### Po każdym pomiarze

- [ ] Ctrl+C, zapisz podsumowanie z konsoli (zrzut lub skopiuj do `pomiary.csv`): PDR, hopy, SNR, tabela kopii.
- [ ] Sprawdź od razu, czy wynik ma sens (sekcja 8, wartości spodziewane). Jeśli nie, powtórz na miejscu, a nie w domu.
- [ ] Godzina końca i uwagi w `pomiary.csv`.

---

## 6. Scenariusze, w kolejności wykonania

### Etap A: przy biurku

**A1. Sprawdzenie funkcji (tabela 5.3).** Logger włączony przez cały czas (`func_biurko.csv`), każde sprawdzenie z godziną w notatkach.

| Sprawdzenie | Jak | Oczekiwany wynik |
|---|---|---|
| Restart z zachowaniem ustawień | odłącz ogniwo LT-01 na około 1 min | `BOOT#0 ... RST=PWR`, `status` pokazuje te same ustawienia |
| Alarm poziomu | przysuń dłoń lub deskę na mniej niż 30 cm od HC-SR04P | `ALARM` na kanale i powiadomienie w telefonie |
| Koniec alarmu | odsuń przeszkodę | `OK` |
| Brak echa w alarmie | wywołaj alarm, potem zasłoń przetworniki miękką tkaniną | po około 60 s `OK ... E=1` |
| Alarm testowy | `alert` w Remote Management | `ALARM ... TEST=1` i powiadomienie |
| Adresowanie | `LT-01 read` na kanale | odpowiada tylko LT-01 |
| Odpowiedzi w odstępach | `all status` na kanale | oba czujniki, w różnym czasie |
| Zdalna konfiguracja | `set int 30`, restart, `status`, potem z powrotem `set int 15` | 30 s po restarcie, potem 15 s |
| Ochrona kanału | wyślij na kanale `set int 20` | brak zmiany (sprawdź `status`) |

**A2. HC-SR04P z taśmą (tabela 5.2).** Płaska, twarda przeszkoda (ściana, deska), prostopadle do czujnika. Odległości 10, 30, 50, 100 i 200 cm od czoła przetworników. W każdej co najmniej 5 odczytów `read`; zapisz średnią i temperaturę z TT-01 stojącego obok.

**A3. BME280.** TT-01 obok domowego termometru i higrometru przez około 30 min, bez słońca i grzejnika. Ciśnienie porównaj ze stacją IMGW (przelicz na wysokość punktu, około 0,12 hPa na 1 m).

**A4. S8, tryb ECO (tabela 5.11), 1 h.** Plik `s8_eco.csv`, RP-01 wyłączony.
1. Na obu czujnikach `set mode eco`, `set hb 60`.
2. Po około 15 min wywołaj alarm na LT-01 i trzymaj przeszkodę około 6 min (przez ten czas ma nie być `HB` z LT-01, a po 5 min ma przyjść przypomnienie `ALARM`).
3. Po około 40 min drugi, krótki alarm.
4. Na koniec `set mode stream`, `set int 15` na obu i sprawdź `status`.

Wszystkie testy etapu A zostają w konfiguracji docelowej, więc można je robić w dowolnym momencie, także przeplatać z innymi.

### Etap B: budynek (około 3 h)

**Wybór miejsca:** budynek z co najmniej 2–3 kondygnacjami, długim korytarzem i najlepiej piwnicą. Zapisz: rodzaj budynku (biurowy czy mieszkalny, bo od tego zależy porównanie z ITU: 9 dB albo 4 dB na strop), materiał ścian i stropów (beton, cegła, gips).

**B1. S1, pomiar odniesienia (tabela 5.5), 20 min.** `s1_ref.csv`. Bramka i oba czujniki w jednym pomieszczeniu, 3–5 m, w linii widoczności, RP-01 wyłączony.

**B2. S2, punkty w budynku (tabela 5.6), 10 min na punkt.** Bramka stoi w jednym miejscu przez całe S2, najlepiej na parterze przy jednym końcu budynku. Oba czujniki przenosisz razem.

```
          piętro +2   [P5?]
          piętro +1   [P4] nad P3
 parter   [GW]──[P1]──ściana──[P2]─────korytarz─────[P3]
          piwnica     [P5?] pod GW albo pod P3
```

| Punkt | Położenie | Odległość od GW |
|---|---|---|
| P1 | to samo pomieszczenie | 3–5 m |
| P2 | sąsiedni pokój, 1 ściana | 8–10 m |
| P3 | koniec korytarza, 2–3 ściany | 25–40 m |
| P4 | piętro wyżej, nad P3 | 1 strop |
| P5 | 2 piętra wyżej albo piwnica | 2+ stropy |

Zapisz dla każdego punktu liczbę i materiał ścian i stropów oraz odległość (taśma, krokami albo z rzutu budynku).

**Spodziewany wynik:** PDR około 100% we wszystkich punktach, bo budżet łącza (158 dB) jest znacznie większy niż tłumienie w budynku (około 70 dB). To jest poprawny wynik; różnice pokaże RSSI, a nie PDR.

**B3. S3, tylko jeśli w którymś punkcie S2 łącze zanikło (PDR < 90%).** Czujniki zostają w tym punkcie, RP-01 w połowie drogi, 20 min, `s3_rp_on.csv`. Przed i po: Repeater Status (zrzut ekranu), Trace Path. Jeśli łącze nigdzie nie zanikło, S3 pomijasz; praca to już przewiduje.

### Etap C: teren otwarty (około 4 h, za dnia)

**Wybór miejsca:** prosty odcinek 300–500 m w linii widoczności (park, boisko, pas zieleni, mało ludzi i samochodów) oraz obok przeszkoda do S5 (budynek, nasyp, zagłębienie terenu). Sprawdź miejsce wcześniej na mapie i w terenie.

**Co zabrać:** laptop naładowany do pełna (bramka i logger), kabel USB-C, 2 statywy lub podstawki, taśma, telefon (GNSS, zdjęcia, aplikacja), wydrukowana karta pomiarów, zapasowy powerbank do laptopa, folia na deszcz.

**C1. S4, odległość (tabela 5.7), 10 min na punkt.**

```
[GW 1,2 m] ── 50 m ── 100 m ── 200 m ── 300 m ── (dalej, jeśli teren pozwala)
                       czujniki przenoszone kolejno, ta sama linia
```

1. Seria (a): bramka na 1,2 m, czujniki na 1,2 m, punkty 50, 100, 200, 300 m i dalej. Pliki `s4_050m_h12.csv` itd.
2. Seria (b): bramka podniesiona na 2,5–3 m (tyczka, murek, okno parteru), czujniki dalej na 1,2 m, punkty 100 i 300 m. Pliki `s4_100m_h30.csv`, `s4_300m_h30.csv`. Zapisz dokładną wysokość.
3. Położenie każdego punktu z GNSS telefonu do `pozycje.csv`.

**C2. S5, retransmisja (tabela 5.8), 2 × 20 min.** To główny test wymagania F4.

```
 [GW-01] ──── 100–150 m ──── [RP-01] ──── 100–150 m ──── [TT-01 + LT-01]
 przed budynkiem             narożnik, widzi              za budynkiem,
 lub przeszkodą              oba końce                    bez widoczności GW
```

1. Ustaw węzły. RP-01 **wyłączony**. Logger 2 min: czy bramka odbiera czujniki?
2. Jeśli odbiera, obniż moc jednakowo na czujnikach i RP-01 (przez USB lub Remote Management `set tx 2`) i na bramce (w aplikacji), i sprawdź znowu. W razie potrzeby niżej (SX1262 przyjmuje do −9 dBm). Zapisz moc.
3. `s5_rp_off.csv`, 20 min, RP-01 wyłączony. Spodziewany PDR około 0%.
4. Repeater Status (zrzut ekranu), włącz RP-01, odczekaj 1 min.
5. `s5_rp_on.csv`, 20 min. Spodziewany PDR wysoki, ramki z `hops=1`.
6. Trace Path z aplikacji do czujnika: zrzut ekranu (rys. 5.3). Repeater Status po pomiarze.
7. **Jeśli obniżałeś moc, przywróć `set tx 22` na wszystkich i sprawdź `get tx`.**

**C3. S6, opóźnienie alarmu (tabela 5.9), od razu w układzie z S5, RP-01 włączony.**

1. Przed wyjściem w teren: zsynchronizuj zegar laptopa (Windows: Ustawienia, Czas, „Synchronizuj teraz”) i włącz czas automatyczny w telefonie.
2. `s6_alarm.csv`. 5 razy: przesłoń LT-01 deską bliżej niż 30 cm, poczekaj na powiadomienie, odsuń, poczekaj na `OK`, odczekaj 1 min.
3. Godzinę przesłonięcia notuj, nagrywając telefonem ekran laptopa z zegarem i deskę w jednym kadrze, albo stoperem uruchamianym w chwili przesłonięcia. Godzinę powiadomienia odczytaj z telefonu.
4. Opóźnienie ramki `ALARM` = czas zapisu w logu minus chwila przesłonięcia.

### Etap D: praca długotrwała

**D1. S7 (tabela 5.10), co najmniej 24 h, RP-01 włączony.** `s7_24h.csv`.

```
 [GW-01 + laptop]       [RP-01]              [TT-01]     [LT-01]
 pokój z komputerem     korytarz / połowa     inny pokój  inny pokój albo balkon
                        mieszkania
```

1. Wszystkie ogniwa naładowane do pełna. USB odłączone od TT-01, LT-01 i RP-01.
2. Laptop podłączony do zasilania, usypianie i wygaszanie USB wyłączone (Opcje zasilania: „Nigdy”; w Menedżerze urządzeń wyłącz oszczędzanie energii dla koncentratora USB). Uśpiony laptop to najczęstsza przyczyna zepsutego S7.
3. Repeater Status na starcie (zrzut ekranu): czas nadawania, pakiety odebrane i przekazane, napięcie.
4. Nie ruszaj węzłów. Jeśli coś się stanie (zanik prądu, restart laptopa), zapisz godzinę.
5. Repeater Status na końcu. Z różnicy policzysz średni czas pakietu i duty cycle Repeatera (tabela 5.12).
6. Jeśli RP-01 i LT-01 mają po 24 h dużo energii, a masz czas, przedłuż do zadziałania alarmu `Battery is low`, żeby zmierzyć rzeczywisty czas pracy.

### Etap E: test akceptacyjny

**E1. (podrozdz. 5.12), około 30 min.** Osoba niezwiązana z projektem, telefon, który nigdy nie był połączony z siecią, tylko instrukcja z dodatku A pracy (wydrukowana). Ty nie podpowiadasz. Notujesz czas, pytania i miejsca, w których utknęła. Cel: odczytać bieżące pomiary obu czujników i odebrać alarm testowy (`alert`). Uwagi wpisz do instrukcji w dodatku A.

---

## 7. Typowe pułapki, które wymuszają powtórkę

- RP-01 włączony w S1, S2 lub S4: ramki mają `hops=1`, wynik nie dotyczy łącza bezpośredniego. Sprawdzaj w podsumowaniu loggera kolumnę hopów.
- Któryś węzeł na starej częstotliwości: ramki znikają albo przychodzą przez obce Repeatery. Kontrola z sekcji 4 przed każdym dniem.
- Zapomniane `set tx 22` po S5: kolejne pomiary mają za małą moc.
- Czujnik w trybie ECO po S8: ramek jest 4 razy mniej, PDR liczy się z `HB`.
- Brak notatek o położeniu i wysokości: pomiar jest bezużyteczny do analizy zasięgu.
- Ten sam `--output` dla dwóch pomiarów: dane się mieszają.
- Uśpiony laptop lub odłączone USB w S7.
- Ogniwo częściowo naładowane na starcie S7: zaniżony czas pracy.
- Za krótka rejestracja (< 10 min): za szeroki przedział ufności PDR.
- Ciało przy antenie w trakcie pomiaru: zaniżone RSSI.

---

## 8. Wartości spodziewane (do sprawdzenia od razu na miejscu)

| Co | Spodziewane | Jeśli inaczej |
|---|---|---|
| Ramek na czujnik w 10 min (15 s) | około 40 | mniej: sprawdź `status` (tryb, interwał) |
| Odstęp ramek | 12–18 s, średnio 15 s | stałe 16 s: stary firmware |
| `hops` przy wyłączonym RP-01 | tylko 0 | ≥ 1: obcy Repeater, zła częstotliwość |
| PDR w S1 i S2 | około 100% | wyraźnie mniej: sprawdź anteny i ogniwa |
| SNR blisko bramki | 12–14 dB (nasycony) | to normalne, porównuj RSSI |
| PDR w S5 bez RP-01 | około 0% | wysoki: łącze bezpośrednie istnieje, obniż moc |
| PDR w S5 z RP-01 | wysoki, `hops=1` | niski: zmień położenie RP-01 (widoczność obu końców) |
| Opóźnienie alarmu (S6) | około 1–4,5 s do ramki `ALARM` | dużo więcej: sprawdź, czy alarm nie poszedł kilkoma skokami |
| Duty cycle RP-01 (S7, 2 czujniki co 15 s) | około 6,2% (225 s/h) | dużo więcej: obcy ruch lub inne ramki |
| Napięcie `B` vs multimetr | różnica < 0,05 V | większa: zapisz poprawkę |

Obliczenia pomocnicze (są w pracy, rozdz. 3):

- Czas ramki 53 B (SF8, BW 62,5 kHz, CR 4/5, preambuła 32 symbole): 468 ms.
- Limit duty cycle 10% = 360 s nadawania na godzinę na węzeł.
- Czujników na jeden Repeater: 3 (15 s), 12 (60 s), 64 (300 s).
- Budżet łącza 158 dB; tłumienie w budynku z ITU-R około 57 dB na 15 m + 9 dB na strop.
- Strefa Fresnela w połowie trasy: 2,9 m przy 100 m, 5,1 m przy 300 m. Przy 1,2 m nad gruntem jest zasłonięta, dlatego seria (b) w S4.
- PDR z 40 ramek bez strat: dolna granica 91,2%; z 240: 98,4%.

---

## 9. Co trafia do której części pracy

| Pomiar | Tabela / rysunek w rozdz. 5 | Analiza |
|---|---|---|
| A1 | tabela 5.3 | spełnienie F3, F5, F6 |
| A2, A3 | tabela 5.2, tekst | błąd HC-SR04P vs 0,17%/°C |
| S1 | tabela 5.5 | porównanie z pomiarem wstępnym (wpływ obcej sieci, nowy harmonogram) |
| S2 | tabela 5.6, rys. 5.1 | spadek RSSI na ścianach i stropach vs ITU-R |
| S3 | tekst | tylko jeśli wykonane |
| S4 | tabela 5.7, rys. 5.2 | nachylenie RSSI vs model dwupromieniowy i Petäjäjärvi (2,32), zasięg vs Nakudom, wpływ wysokości bramki |
| S5 | tabela 5.8, rys. 5.3 | PDR z i bez Repeatera, kopie z `_rx.csv`, porównanie z Lee i Ke |
| S6 | tabela 5.9 | zgodność z oszacowaniem 1–4,4 s |
| S7 + prąd | tabela 5.10, rys. 5.4, tabela 5.12 | stabilność, czas pracy, bilans energii, duty cycle vs 6,2% |
| S8 | tabela 5.11 | ramki i czas nadawania w ECO vs STREAM |
| E1 | tekst 5.12 | spełnienie N2, poprawki w dodatku A |

---

## 10. Ważne informacje

- Logger uruchamiasz z `id55633`:
  `~/.platformio/penv/Scripts/python.exe -u scripts/collector.py --port COMx --output data/logs/<plik>.csv`
  `pio run`, wgrywanie i monitor z `id55633/MeshCore`. `platformio.local.ini` leży w `MeshCore` i nie jest w repozytorium (hasła).
- W konsoli loggera `[OK ]` to poprawna ramka, `[GAP]` przeskok numeru, `[DUP]` duplikat. Ctrl+C kończy i wypisuje PDR, hopy, SNR oraz tabelę kopii (bezpośrednio, przez Repeater, obiema drogami).
- `RST`: na ESP32-S3 przycisk RESET daje `PWR` (jak zanik zasilania), na nRF52 daje `EXT`.
- Brak echa (`E=1`) nie włącza ani nie kasuje alarmu; zawieszony alarm kasuje `clear`.
- `poweroff` (Remote Management) usypia węzeł; włączenie tylko przyciskiem RESET lub zasilaniem.
- Zapisane hasło admina ma pierwszeństwo nad wartością z kompilacji. Pusta lista `get acl` oznacza, że żadne logowanie się nie udało. Po komendzie `password` wyślij `advert`.
- Klucz kanału `Sensors`, hasła i PIN są testowe. Przed przekazaniem sieci klientowi: losowy klucz, nowe hasła i PIN.
- Do repozytorium commitować tylko logi wykorzystane w pracy.
