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

## Wersje

- `v1.2-tests` – oprogramowanie użyte w badaniach opisanych w pracy.
