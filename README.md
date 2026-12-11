# Bezprzewodowa sieć czujników LoRa

Sieć czujników LoRa o topologii Mesh oparta na protokole [MeshCore](https://github.com/meshcore-dev/MeshCore) 1.17.1 i modułach Seeed XIAO z układem SX1262. Projekt wykonano w ramach pracy dyplomowej (inżynierskiej).

Węzły:

| Węzeł | Moduł | Rola |
| --- | --- | --- |
| TT-01 | XIAO nRF52840 + Wio-SX1262 | czujnik BME280 (temperatura, wilgotność, ciśnienie) |
| LT-01 | XIAO ESP32-S3 + Wio-SX1262 | czujnik HC-SR04P (poziom cieczy) |
| RP-01 | XIAO ESP32-S3 + Wio-SX1262 | Repeater |
| GW-01 | XIAO ESP32-S3 + Wio-SX1262 | bramka (Companion, BLE i USB) |

## Struktura

| Katalog | Zawartość |
| --- | --- |
| `MeshCore/` | oprogramowanie węzłów: MeshCore 1.17.1 ze zmianami opisanymi w pracy |
| `scripts/collector.py` | program rejestrujący ramki odbierane przez bramkę |
| `data/` | dane pomiarowe z badań, opis w [`data/README.md`](data/README.md) |
| `node_brd/` | schematy ideowe węzłów (KiCad i PDF) |
| `node_case/` | obudowa drukowana 3D: pliki do druku (`print/`) i dokumentacja (`docs/`) |

## Kompilacja

Środowisko PlatformIO. Środowiska węzłów są zdefiniowane w pliku `MeshCore/platformio.local.ini`, który nie jest częścią repozytorium, bo zawiera hasło administratora i kod PIN Bluetooth. Wzór: [`MeshCore/platformio.local.ini.example`](MeshCore/platformio.local.ini.example). Po skopiowaniu go jako `platformio.local.ini` i uzupełnieniu haseł:

```sh
cd MeshCore
pio run -e node2_s3_LT-01 -t upload
```

Środowiska: `node1_nrf52_TT-01`, `node2_s3_LT-01`, `node3_s3_RP-01`, `node4_s3_GW-01`.

## Wersje

- `v1.2-tests` – oprogramowanie użyte w badaniach opisanych w pracy.
