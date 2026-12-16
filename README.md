# Bezprzewodowa sieć czujników LoRa

Sieć czujników LoRa o topologii Mesh oparta na protokole [MeshCore](https://github.com/meshcore-dev/MeshCore) 1.17.1 i modułach Seeed XIAO z układem SX1262. Projekt wykonano w ramach pracy dyplomowej inżynierskiej.

Węzły:

| Węzeł | Moduł                     | Rola                                                   |
| ------- | -------------------------- | ------------------------------------------------------ |
| TT-01   | XIAO nRF52840 + Wio-SX1262 | czujnik BME280 (temperatura, wilgotność, ciśnienie) |
| LT-01   | XIAO ESP32-S3 + Wio-SX1262 | czujnik HC-SR04P (poziom cieczy)                       |
| RP-01   | XIAO ESP32-S3 + Wio-SX1262 | Repeater                                               |
| GW-01   | XIAO ESP32-S3 + Wio-SX1262 | bramka (Companion, BLE i USB)                          |

## Struktura

| Katalog                  | Zawartość                                                                  |
| ------------------------ | ---------------------------------------------------------------------------- |
| `MeshCore/`            | oprogramowanie węzłów: MeshCore 1.17.1 ze zmianami opisanymi w pracy      |
| `scripts/collector.py` | program rejestrujący ramki odbierane przez bramkę                          |
| `data/`                | dane pomiarowe z badań                                                      |
| `node_brd/`            | schematy ideowe węzłów (KiCad i PDF)                                      |
| `node_case/`           | obudowa drukowana 3D: pliki do druku (`print/`) i dokumentacja (`docs/`) |

## Uruchomienie sieci

Kolejne kroki prowadzą od pobrania kodu do odebrania pierwszej ramki w telefonie. Kroki 1–4 wykonuje się raz, na komputerze.

### Co jest potrzebne

- cztery węzły zmontowane według schematów z [`node_brd/pdf/`](node_brd/pdf/); lista części, połączenia i montaż krok po kroku są w [`node_case/print/README.md`](node_case/print/README.md),
- program [Git](https://git-scm.com/downloads) i edytor [VS Code](https://code.visualstudio.com/) z rozszerzeniami PlatformIO IDE i Python,
- przewód USB-C,
- telefon z aplikacją MeshCore: [Android](https://play.google.com/store/apps/details?id=com.liamcottle.meshcore.android) lub [iOS](https://apps.apple.com/us/app/meshcore/id6742354151).

Do sprawdzenia działania wystarczą dwa węzły: bramka GW-01 i jeden czujnik. Repeater RP-01 jest potrzebny dopiero wtedy, gdy czujnik jest poza zasięgiem bramki.

> **Uwaga:** przed włączeniem zasilania należy dołączyć antenę do każdego węzła. Nadawanie bez anteny może uszkodzić układ radiowy.

### 1. Pobranie kodu

```sh
git clone https://github.com/sobociakk/PDI.git
```

W VS Code otworzyć katalog `PDI/MeshCore` (File → Open Folder) i poczekać, aż PlatformIO przygotuje projekt. Polecenia `pio` z dalszych kroków wpisuje się w terminalu PlatformIO: Ctrl+Shift+P → `PlatformIO: New Terminal`.

### 2. Hasło i kod PIN

Konfiguracja węzłów jest w pliku `MeshCore/platformio.local.ini`. Nie ma go w repozytorium, bo zawiera hasła. W katalogu `MeshCore` należy skopiować plik `platformio.local.ini.example` pod nazwą `platformio.local.ini` i zastąpić w nim:

- `<6-digit-pin>` – własnym sześciocyfrowym kodem PIN do parowania telefonu z bramką,
- `<admin-password>` (w trzech miejscach) – własnym hasłem administratora, najwyżej 15 znaków, bez usuwania otaczających cudzysłowów.

### 3. Kompilacja i wgranie oprogramowania

Węzły należy podłączać do komputera pojedynczo i dla każdego uruchomić odpowiednie polecenie:

| Węzeł | Polecenie                                  |
| ------- | ------------------------------------------ |
| GW-01   | `pio run -e node4_s3_GW-01 -t upload`    |
| RP-01   | `pio run -e node3_s3_RP-01 -t upload`    |
| LT-01   | `pio run -e node2_s3_LT-01 -t upload`    |
| TT-01   | `pio run -e node1_nrf52_TT-01 -t upload` |

Pierwsza kompilacja trwa kilka–kilkanaście minut, ponieważ PlatformIO pobiera kompilator i biblioteki. Jeśli komputer nie wykrywa modułu:

- **XIAO ESP32-S3:** odłączyć przewód, przytrzymać przycisk BOOT, podłączyć przewód i puścić przycisk,
- **XIAO nRF52840:** szybko nacisnąć dwa razy przycisk RESET.

### 4. Częstotliwość czujników i Repeatera

Po wgraniu węzły pracują na domyślnej częstotliwości MeshCore 869,618 MHz, na której działa publiczna sieć. Wszystkie węzły tej sieci muszą mieć ustawione **869,462 MHz**. Dla TT-01, LT-01 i RP-01 robi się to przez port USB:

```sh
pio device monitor -b 115200
```

W otwartej konsoli wpisać kolejno, zatwierdzając klawiszem Enter:

```text
set freq 869.462
reboot
```

Po pierwszym poleceniu węzeł odpowiada `OK - reboot to apply`. Ustawienie zostaje w pamięci węzła także po wyłączeniu zasilania. Konsolę zamyka się skrótem Ctrl+C.

### 5. Połączenie telefonu z bramką

1. Włączyć GW-01 i w aplikacji MeshCore połączyć się z nią przez Bluetooth, podając kod PIN z kroku 2.
2. W ustawieniach radia w aplikacji ustawić: częstotliwość **869,462 MHz**, szerokość pasma **62,5 kHz**, SF **8**, CR **5**, moc **22 dBm**.
3. Otworzyć kanał `Sensors`. Jest już skonfigurowany w oprogramowaniu bramki. Domyślny kanał `Public` można usunąć.
4. Włączyć czujniki. Po uruchomieniu każdy wysyła na kanał ramkę `BOOT`.
5. Wysłać na kanale wiadomość `read`. Czujniki odpowiadają bieżącym pomiarem, np. temperaturą albo odległością i poziomem.

Nowo wgrany czujnik pracuje w trybie oszczędnym (ECO) i sam wysyła ramkę tylko co 5 minut. Częstsze ramki (domyślnie co 60 s) włącza polecenie `set mode stream`, dostępne po zalogowaniu do czujnika (krok 6) lub w konsoli USB.

### 6. Alarmy i zdalne zarządzanie

1. Na liście kontaktów w aplikacji odszukać `TT-01` i `LT-01`. Pojawiają się do kilku minut po włączeniu. Jeśli czujnik łączy się z bramką tylko przez Repeater, trzeba raz wpisać w jego konsoli USB polecenie `advert`.
2. Zalogować się do każdego czujnika hasłem administratora z kroku 2. Bez tego alarmy nie przychodzą jako powiadomienia.
3. Wysłać do każdego czujnika polecenie `clock sync`.
4. Dla LT-01 ustawić odległość czujnika od dna zbiornika i próg alarmu, np. `set tank 100` i `set thresh level 70`. Dla TT-01 próg temperatury, np. `set thresh temp 29`.
5. Wysłać polecenie `alert`. Na telefonie powinno pojawić się powiadomienie o alarmie testowym.

### 7. Zapis pomiarów na komputerze (opcjonalnie)

1. Podłączyć bramkę do komputera przez USB i sprawdzić, jaki port otrzymała:

   ```sh
   pio device list
   ```

   Polecenie wypisuje porty szeregowe, np. `COM7`.
2. W głównym katalogu repozytorium (`PDI`) uruchomić program, wpisując zamiast `<port>` odczytany numer:

   ```sh
   python -m pip install pyserial
   python scripts/collector.py --port <port>
   ```

Program zapisuje ramki do pliku CSV i wypisuje współczynnik dostarczenia pakietów (PDR). Kończy się go skrótem Ctrl+C.

### Przed użyciem poza testami

Klucz kanału `Sensors` jest zapisany w kodzie, więc zna go każdy, kto ma dostęp do repozytorium. We własnej sieci należy go zmienić na losowy w dwóch plikach, w obu na ten sam: `MeshCore/examples/simple_sensor/main.cpp` (`private_sensors_psk`, zapis szesnastkowy) i `MeshCore/examples/companion_radio/MyMesh.cpp` (`SENSORS_PRIVATE_PSK`, ten sam klucz w Base64).

## Obsługa węzłów

### Ramki na kanale `Sensors`

Czujniki wysyłają ramki tekstowe w postaci `<nazwa>: <typ>#<numer> <klucz>=<wartość> ...`, np.:

```text
TT-01: D#57 T=23.4 H=48.1 P=1012.6
LT-01: ALARM#130 L=91.2 D=8.8 TH=90
LT-01: OK#131 L=86.9
TT-01: BOOT#0 V=1 RST=PWR R=a3f2
```

| Typ | Znaczenie |
| --- | --- |
| `BOOT` | uruchomienie węzła; `RST` to przyczyna restartu (`PWR`, `BRN`, `EXT`, `SW`, `WDT`, `PANIC`, `LOCKUP`) |
| `D` | pomiar, w trybie STREAM co ustawiony interwał |
| `HB` | sygnał życia w trybie ECO |
| `ALARM` | przekroczenie progu, przypomnienie co 5 min |
| `OK` | koniec alarmu; z `E=1` oznacza brak odczytu z czujnika |

Klucze: `T` temperatura [°C], `H` wilgotność [%], `P` ciśnienie [hPa], `D` odległość [cm], `L` poziom [%], `B` napięcie ogniwa [V], `TH` próg alarmu, `E=1` brak odczytu, `TEST=1` alarm testowy. Numer ramki rośnie o 1 i zeruje się po restarcie, więc przeskok numeru oznacza zgubioną ramkę.

### Tryby pracy czujników

| | STREAM | ECO (domyślny) |
| --- | --- | --- |
| Ramka okresowa | `D`, domyślnie co 60 s (15–3600 s) | `HB`, domyślnie co 300 s (15–86 400 s) |
| W trakcie alarmu | ramki `D` wysyłane dalej | ramki `HB` wstrzymane, zastępuje je przypomnienie `ALARM` |
| Zastosowanie | rejestracja pomiarów | zgłaszanie zdarzeń przy małym ruchu w sieci |

Czujniki są odczytywane co 2 s w obu trybach, więc alarmy działają tak samo.

### Polecenia na kanale

Na kanale `Sensors` działają tylko polecenia odczytu. Można podać adresata, np. `LT-01 read`; bez adresata odpowiadają wszystkie czujniki.

| Polecenie | Działanie |
| --- | --- |
| `read` | bieżący pomiar |
| `status` | tryb, próg, interwały |
| `help` | lista poleceń |
| sama nazwa węzła | czy węzeł działa i w jakim jest trybie |

### Polecenia czujników po zalogowaniu

Ustawienia zmienia się po zalogowaniu do czujnika hasłem administratora (Remote Management w aplikacji) albo w konsoli USB (`pio device monitor -b 115200`). Zmiany zapisują się w pamięci węzła.

| Polecenie | Działanie | Zakres |
| --- | --- | --- |
| `set mode eco` / `set mode stream` | tryb pracy | |
| `set int <s>` | interwał ramek `D` w trybie STREAM | 15–3600 s |
| `set hb <s>` | interwał ramek `HB` w trybie ECO | 15–86 400 s |
| `set thresh temp <°C>` | próg temperatury (TT-01, domyślnie 29 °C) | −40–85 °C |
| `set tank <cm>` | odległość czujnika od dna pustego zbiornika (LT-01, domyślnie 100 cm) | 5–400 cm |
| `set thresh level <%>` | próg poziomu (LT-01, domyślnie 90 %) | 5–100 % |
| `set thresh dist <cm>` | próg poziomu podany jako odległość od czujnika (LT-01) | |
| `alert` | alarm testowy | |
| `publish` | natychmiastowe wysłanie ramki `D` | |
| `clear` | skasowanie stanu alarmów | |
| `clock sync` | ustawienie zegara węzła według telefonu | |
| `ver`, `reboot`, `poweroff` | wersja, restart, wyłączenie (włączenie przyciskiem RESET) | |

Alarm włącza się po przekroczeniu progu i wyłącza dopiero po spadku poniżej progu pomniejszonego o histerezę: 1 °C dla temperatury, 3 punkty procentowe dla poziomu. Węzły z ogniwem wysyłają też powiadomienia `Battery is low` (poniżej 3,6 V) i `Battery is critical!` (poniżej 3,4 V).

### Repeater i bramka

Repeater i bramka przyjmują standardowe polecenia MeshCore ([lista](MeshCore/docs/cli_commands.md)). Repeater po zalogowaniu w aplikacji pokazuje statystyki: czas nadawania, liczbę pakietów i poziom szumu. Polecenie `powersaving on` włącza w nim tryb oszczędzania energii, w którym pracował w badaniach.

### Warto wiedzieć

- Węzły nie mają zegara podtrzymywanego baterią. Po każdym restarcie trzeba wysłać `clock sync`; dopóki zegar bramki jest opóźniony względem węzła, logowanie do niego jest odrzucane bez komunikatu.
- Hasło zapisane w pamięci węzła ma pierwszeństwo przed hasłem z `platformio.local.ini`. Zmienia się je poleceniem `password <nowe hasło>`.
- Polecenie wysłane w chwili, gdy czujnik nadaje, może nie dotrzeć. Zmianę ustawień warto potwierdzić poleceniem `status`.
- Wiadomości z bramki odbiera jeden odbiorca: telefon albo program `collector.py`. Wiadomość pobrana przez program nie pojawi się w aplikacji.

## Wersje

- `v1.2-tests` – oprogramowanie użyte w badaniach opisanych w pracy.
