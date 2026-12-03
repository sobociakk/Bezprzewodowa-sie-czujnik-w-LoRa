# Sieć czujników: obsługa i odczyt komunikatów

## Nazwy węzłów

Nazwy według oznaczeń przyrządów ISA-5.1: pierwsza litera to mierzona wielkość, druga to funkcja.

| Nazwa | Węzeł | Mierzy |
|---|---|---|
| `TT-01` | XIAO nRF52840 + BME280 | temperatura, wilgotność, ciśnienie (przetwornik temperatury) |
| `LT-01` | XIAO ESP32-S3 + HC-SR04P | odległość i poziom cieczy (przetwornik poziomu) |
| `RP-01` | XIAO ESP32-S3 | Repeater |
| `GW-01` | XIAO ESP32-S3 | bramka (Companion) |

Ramki na kanale nie zawierają klucza nadawcy, tylko nazwę, więc nazwa musi być unikalna i nie może się zmieniać w trakcie badań. Identyfikator techniczny węzła to jego klucz publiczny; tabelę „nazwa, początek klucza, płytka (numer seryjny USB), położenie” prowadzić w `data/notes`.

## Ramki na kanale `Sensors`

Format: `nazwa: TYP#numer klucz=wartość ...`, np. `LT-01: D#12 D=124.5 L=82.3 B=3.95`

| Typ | Znaczenie | Kiedy |
|---|---|---|
| `BOOT` | węzeł wystartował (numer zawsze 0), np. `BOOT#0 V=1 RST=PWR R=a3f2` | po każdym uruchomieniu |
| `D` | dane pomiarowe | tryb STREAM, domyślnie co 60 s |
| `HB` | heartbeat, węzeł żyje | tryb ECO, domyślnie co 300 s, nie w trakcie alarmu |
| `ALARM` | przekroczony próg | od razu, potem przypomnienie co 5 min |
| `OK` | koniec alarmu | po powrocie poniżej progu z histerezą albo po 60 s bez odczytu (`OK#n E=1`) |

| Klucz | Znaczenie | Klucz | Znaczenie |
|---|---|---|---|
| `T` | temperatura [°C] | `L` | poziom cieczy [%] |
| `H` | wilgotność [%] | `TH` | próg alarmu |
| `P` | ciśnienie [hPa] | `V` | wersja formatu ramek |
| `D` | odległość [cm] | `E=1` | brak odczytu z czujnika |
| `B` | napięcie ogniwa [V], tylko gdy węzeł je mierzy | `TEST=1` | alarm testowy |
| `RST` | przyczyna restartu | `R` | wartość losowa, bez znaczenia dla odczytu |

Numer rośnie o 1 przy każdej ramce danego węzła, niezależnie od typu. Przeskok numeru oznacza utraconą ramkę.

| `RST` | Przyczyna restartu |
|---|---|
| `PWR` | włączenie lub zanik zasilania; na nRF52 także spadek napięcia, na ESP32-S3 także przycisk RESET |
| `BRN` | spadek napięcia (ESP32-S3) |
| `EXT` | przycisk RESET (nRF52) |
| `SW` | restart programowy, np. `reboot` lub wgranie firmware; na nRF52 także błąd programu |
| `PANIC`, `LOCKUP` | błąd programu |
| `WDT` | watchdog |
| `UNK` | nieokreślona |

## Tryby pracy: STREAM i ECO

W obu trybach węzeł mierzy co 2 s i tak samo wykrywa alarmy. Różnią się tylko tym, co nadaje okresowo.

| | STREAM | ECO |
|---|---|---|
| Ramka okresowa (odstępy losowo ±10% wokół interwału, średnio równe interwałowi) | `D` z pełnymi danymi | `HB` ze skróconymi danymi (`TT-01`: `T`, `H`; `LT-01`: `D`, `L`; oba z `B`) i wersją formatu `V` |
| Interwał (domyślny, zakres) | `set int`: 60 s, 15–3600 s | `set hb`: 300 s, 15–86400 s |
| W trakcie alarmu | `D` wysyłane dalej | `HB` wstrzymane, na kanale tylko przypomnienie `ALARM` co 5 min |
| `ALARM` i `OK` | od razu | od razu |
| Obciążenie radia (czujnik) | około 0,8% przy 60 s | około 0,16% przy 300 s |
| Zastosowanie | zapis pomiarów w stałych odstępach, testy PDR | zgłaszanie zdarzeń, mniejszy ruch w sieci |

Zmiana trybu: `set mode stream` / `set mode eco` w Remote Management; aktualny tryb pokazuje `status`. Oszczędność energii w ECO jest niewielka, bo większość prądu zużywa ciągły odbiór radia, a nie nadawanie.

## Kiedy jest alarm

Pomiar odbywa się co 2 s, a alarmy działają w obu trybach.

| Węzeł | Alarm | Koniec alarmu | Domyślny próg |
|---|---|---|---|
| `TT-01` | `T` > próg | `T` < próg − 1 °C | 29 °C |
| `LT-01` | `L` ≥ próg | `L` < próg − 3% | 90% |

- Poziom: `L = (wysokość zbiornika − D) / wysokość zbiornika × 100`. Domyślna wysokość to 100 cm.
- Wiadomość bezpośrednia, np. `ALARM: high liquid level 92% (threshold 90%)`, przychodzi raz na alarm i tylko do bramki zalogowanej do węzła.
- Pojedynczy brak odczytu (`E=1`) nie włącza ani nie kończy alarmu. Jeśli czujnik nie daje odczytu przez 60 s w trakcie alarmu, alarm kończy się wpisem `OK#n E=1` i może się włączyć ponownie.

### Alarmy baterii

Działają tylko na węzłach, które mierzą napięcie ogniwa (`TT-01` zawsze, `LT-01` z dzielnikiem 2 × 220 kΩ i 100 nF na D0; `RP-01` pokazuje napięcie w Repeater Status). Na kanale nie ma osobnej ramki; przychodzi tylko wiadomość bezpośrednia.

| Wiadomość | Włączenie | Ponowne uzbrojenie |
|---|---|---|
| `Battery is low` (jedna próba wysłania) | poniżej 3,6 V | powyżej 3,7 V |
| `Battery is critical!` (do 4 prób) | poniżej 3,4 V | powyżej 3,5 V |

`TT-01` nie uruchomi się przy napięciu ogniwa poniżej 3,3 V (ochrona ogniwa w firmware MeshCore).

## Komendy na kanale

Działają tylko odczyty. Na początku można podać adresata: nazwę węzła albo `all`, np. `LT-01 read`, `all status`. Bez adresata odpowiadają wszystkie czujniki, każdy w swoim odstępie czasowym (0,3–2,9 s po zapytaniu), żeby odpowiedzi się nie nakładały. Dwa węzły mogą wylosować ten sam odstęp, więc przy ważnym odczycie lepiej podać nazwę.

| Komenda | Przykładowa odpowiedź |
|---|---|
| `read` | `Dist: 20.3 cm \| Level: 79.7%` albo `T: 23.4C \| H: 54.2% \| P: 1013.2hPa` |
| `status` | `LT-01: ECO \| L_th: 90% (hyst -3%) \| Tank: 100cm \| Int: 60s/300s` |
| `help` | lista komend dostępnych na kanale |

W `status` pole `Int` to kolejno interwał STREAM i interwał heartbeatu.

## Komendy w Remote Management

Otwórz kontakt węzła, zaloguj się hasłem admina i wejdź w Remote Management. Te same komendy działają przez USB, z wyjątkiem `clock sync`. Ustawienia zapisują się we flashu.

| Komenda | Działanie | Zakres |
|---|---|---|
| `set mode eco` / `set mode stream` | tryb pracy | |
| `set int <s>` | interwał STREAM | 15–3600 s |
| `set hb <s>` | interwał heartbeatu | 15–86400 s |
| `set thresh temp <°C>` | próg temperatury (`TT-01`) | −40…85 |
| `set thresh level <%>` | próg poziomu (`LT-01`) | 5–100 |
| `set thresh dist <cm>` | próg podany jako odległość, przeliczany na % (`LT-01`) | |
| `set tank <cm>` | odległość czujnika od dna (`LT-01`) | 5–400 |
| `alert` | alarm testowy na kanale i w wiadomości | |
| `publish` | natychmiastowa ramka `D` | |
| `clear` | kasuje stan alarmów (także baterii) | |
| `clock sync` | ustawia zegar węzła z telefonu | |
| `get name`, `ver`, `reboot` | nazwa, wersja, restart | |
| `poweroff` | usypia węzeł; włączenie tylko przyciskiem RESET lub zasilaniem | |

Jeśli warunek alarmu nadal trwa, `clear` spowoduje nowy alarm przy następnym odczycie.

## Pierwsze uruchomienie

1. Połącz telefon z bramką `GW-01` przez Bluetooth.
2. Sprawdź, czy na kanale `Sensors` pojawiają się ramki.
3. Zaloguj się do `TT-01` i `LT-01`, bo bez tego nie przyjdą alarmy bezpośrednie.
4. Na każdym węźle wyślij `clock sync`, także po każdej utracie zasilania.
5. Na `LT-01` ustaw `set tank <cm>`, a potem próg.
6. Sprawdź działanie komendą `alert`.

Repeater i bramka pamiętają zapisaną wcześniej nazwę. Jeśli po wgraniu firmware'u nazwa się nie zmieniła: Repeater `set name RP-01` (USB lub Remote Management), bramka w ustawieniach aplikacji. Po zmianie nazwy bramki może być potrzebne ponowne sparowanie Bluetooth.

## Co zrobić, gdy coś nie działa

| Objaw | Co sprawdzić |
|---|---|
| `E=1` na `LT-01` | przedmiot na wprost czujnika, zasilanie 3V3, Trig na D1, Echo bezpośrednio na D2, luty |
| `E=1` na `TT-01` | połączenia I2C i zasilanie BME280 |
| Był `ALARM`, nie ma `OK` | alarm wciąż trwa; potrzebny poprawny odczyt poniżej progu, `clear` albo 60 s bez odczytu |
| Brak wiadomości bezpośredniej | czy bramka jest zalogowana do węzła (`get acl` przez USB) |
| Logowanie się nie udaje | zapisane hasło ma pierwszeństwo nad wartością z kompilacji: przez USB `password <hasło>`, potem `advert`; w aplikacji reset ścieżki |
| Węzeł milczy, a potem `BOOT#0` | pole `RST`; `PWR` oznacza zasilanie lub styki |

## Logger

Uruchamiany z katalogu `id55633`:

```bash
~/.platformio/penv/Scripts/python.exe -u scripts/collector.py --port COMx --output data/logs/<test>.csv
```

`COMx` to port bramki. W konsoli `[OK ]` oznacza poprawną ramkę, `[GAP]` przeskok numeru, a `[DUP]` duplikat; przy ramce widać `snr` i `rssi`. Obok pliku CSV powstaje `<nazwa>_rx.csv` ze wszystkimi kopiami pakietów odebranymi przez bramkę. Ctrl+C kończy logowanie i pokazuje PDR, hopy, SNR i tabelę kopii (bezpośrednio, przez Repeater, obiema drogami).
