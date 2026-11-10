# Sieć czujników: obsługa i odczyt komunikatów

## Ramki na kanale `Sensors`

Format: `nazwa: TYP#numer klucz=wartość ...`, np. `Node2-HCSR04: D#12 D=124.5 L=82.3`

| Typ | Znaczenie | Kiedy |
|---|---|---|
| `BOOT` | węzeł wystartował (numer zawsze 0), np. `BOOT#0 V=1 RST=PWR R=a3f2` | po każdym uruchomieniu |
| `D` | dane pomiarowe | tryb STREAM, domyślnie co 60 s |
| `HB` | heartbeat, węzeł żyje | tryb ECO, domyślnie co 300 s, nie w trakcie alarmu |
| `ALARM` | przekroczony próg | od razu, potem przypomnienie co 5 min |
| `OK` | koniec alarmu | po powrocie poniżej progu z histerezą |

| Klucz | Znaczenie | Klucz | Znaczenie |
|---|---|---|---|
| `T` | temperatura [°C] | `L` | poziom cieczy [%] |
| `H` | wilgotność [%] | `TH` | próg alarmu |
| `P` | ciśnienie [hPa] | `V` | wersja formatu ramek |
| `D` | odległość [cm] | `E=1` | brak odczytu z czujnika |
| `RST` | przyczyna restartu | `TEST=1` | alarm testowy |
| `R` | wartość losowa, bez znaczenia dla odczytu | | |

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

## Kiedy jest alarm

Pomiar odbywa się co 2 s, a alarmy działają w obu trybach.

| Węzeł | Alarm | Koniec alarmu | Domyślny próg |
|---|---|---|---|
| `Node1` | `T` > próg | `T` < próg − 1 °C | 29 °C |
| `Node2` | `L` ≥ próg | `L` < próg − 3% | 90% |

- Poziom: `L = (wysokość zbiornika − D) / wysokość zbiornika × 100`. Domyślna wysokość to 100 cm.
- Wiadomość bezpośrednia, np. `ALARM: high liquid level 92% (threshold 90%)`, przychodzi raz na alarm i tylko do bramki zalogowanej do węzła.
- `E=1` nie włącza ani nie kończy alarmu.

## Komendy na kanale

Działają tylko odczyty. Prefiks wskazuje adresata, np. `node2 read`. Bez prefiksu odpowiadają oba węzły i odpowiedzi mogą się zderzyć.

| Komenda | Przykładowa odpowiedź |
|---|---|
| `read` | `Dist: 20.3 cm \| Level: 79.7%` albo `T: 23.4C \| H: 54.2% \| P: 1013.2hPa` |
| `status` | `Node2-HCSR04: ECO \| L_th: 90% (hyst -3%) \| Tank: 100cm \| Int: 60s/300s` |
| `help` | lista komend dostępnych na kanale |

W `status` pole `Int` to kolejno interwał STREAM i interwał heartbeatu.

## Komendy w Remote Management

Otwórz kontakt węzła, zaloguj się hasłem admina i wejdź w Remote Management. Te same komendy działają przez USB, z wyjątkiem `clock sync`. Ustawienia zapisują się we flashu.

| Komenda | Działanie | Zakres |
|---|---|---|
| `set mode eco` / `set mode stream` | tryb pracy | |
| `set int <s>` | interwał STREAM | 15–3600 s |
| `set hb <s>` | interwał heartbeatu | 15–86400 s |
| `set thresh temp <°C>` | próg temperatury (`Node1`) | −40…85 |
| `set thresh level <%>` | próg poziomu (`Node2`) | 5–100 |
| `set thresh dist <cm>` | próg podany jako odległość, przeliczany na % (`Node2`) | |
| `set tank <cm>` | odległość czujnika od dna (`Node2`) | 5–400 |
| `alert` | alarm testowy na kanale i w wiadomości | |
| `publish` | natychmiastowa ramka `D` | |
| `clear` | kasuje stan alarmu | |
| `clock sync` | ustawia zegar węzła z telefonu | |
| `get name`, `ver`, `reboot` | nazwa, wersja, restart | |

Jeśli warunek alarmu nadal trwa, `clear` spowoduje nowy alarm przy następnym odczycie.

## Pierwsze uruchomienie

1. Połącz telefon z bramką `Mesh-Gateway` przez Bluetooth.
2. Sprawdź, czy na kanale `Sensors` pojawiają się ramki.
3. Zaloguj się do `Node1-BME280` i `Node2-HCSR04`, bo bez tego nie przyjdą alarmy bezpośrednie.
4. Na każdym węźle wyślij `clock sync`, także po każdej utracie zasilania.
5. Na `Node2` ustaw `set tank <cm>`, a potem próg.
6. Sprawdź działanie komendą `alert`.

## Co zrobić, gdy coś nie działa

| Objaw | Co sprawdzić |
|---|---|
| `E=1` na `Node2` | przedmiot na wprost czujnika, zasilanie 5 V, Trig na D1, Echo przez dzielnik na D2 |
| `E=1` na `Node1` | połączenia I2C i zasilanie BME280 |
| Był `ALARM`, nie ma `OK` | alarm wciąż trwa, wymagany poprawny odczyt poniżej progu albo `clear` |
| Brak wiadomości bezpośredniej | czy bramka jest zalogowana do węzła |
| Węzeł milczy, a potem `BOOT#0` | pole `RST`; `PWR` oznacza zasilanie, powerbank mógł się wyłączyć |

## Logger

```bash
~/.platformio/penv/Scripts/python.exe -u scripts/collector.py --port COMx
```

`COMx` to port bramki. W konsoli `[OK ]` oznacza poprawną ramkę, `[GAP]` przeskok numeru, a `[DUP]` duplikat. Ctrl+C kończy logowanie i pokazuje PDR, hopy i SNR, a dane zostają w pliku CSV.
