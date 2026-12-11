# Dane pomiarowe

Pomiary sieci czujników LoRa (MeshCore v1.17.1) wykonane 2026-12-08...10 w budynku. Bramka GW-01 w pokoju na 5. piętrze. Firmware wszystkich węzłów: tag `v1.2-tests` (commit 675ead3). Parametry radia: 869,462 MHz, BW 62,5 kHz, SF8, CR 4/5, 22 dBm (w S3: 2 dBm).

Węzły: LT-01 (HC-SR04P, ESP32-S3, ogniwo 18650), TT-01 (BME280, XIAO nRF52840, powerbank), RP-01 (repeater, ESP32-S3, ogniwo), GW-01 (companion, USB laptopa).

## Katalogi

| Katalog      | Zawartość                                                                                                                                                                              |
| ------------ | ---------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------- |
| `logs/`    | Surowe logi z bramki (`scripts/collector.py`) i zapisy poleceń wysłanych do węzłów                                                                                                |
| `results/` | Tabele zbiorcze: `measurements.csv` (wszystkie pomiary), `s2_points.csv` (punkty S2), `energy.csv` (prąd i czas pracy)                                                            |
| `current/` | Przebiegi prądu z oscyloskopu (Rigol DS1102Z-E, bocznik 1 Ω): `fw_a/` przed optymalizacją, `fw_b/` po. W repozytorium tylko wykresy PNG; surowe próbki CSV (ok. 250 MB) u autora |

## Scenariusze i pliki

| ID | Scenariusz                                                                                                                    | Pliki w `logs/`                                                                                |
| -- | ----------------------------------------------------------------------------------------------------------------------------- | ------------------------------------------------------------------------------------------------ |
| S0 | Pomiar wstępny (2026-11-10, inna częstotliwość)                                                                           | `s0_preliminary_869618.csv`                                                                    |
| S1 | Pomiar odniesienia, pokój, 20 min                                                                                            | `s1_baseline*`                                                                                 |
| S2 | Profil pionowy: 0, 2, 4 i 6 stropów                                                                                          | `s2_floors*`, punkty w `results/s2_points.csv`                                               |
| S3 | Retransmisja przez repeater (piwnica, RP-01 wyłączony i włączony) oraz odtwarzanie trasy alarmu (S3.2 w `s3_rp_on.csv`) | `s3_rp_off*`, `s3_rp_on*`, `s3_routes_before.txt`, `s3_routes_after.txt`, `s3_return*` |
| S4 | Opóźnienie alarmu, 5 alarmów                                                                                               | `s4_alarm*`                                                                                    |
| S5 | Praca ciągła 8,6 h                                                                                                          | `s5_longterm*`, `s5_setup.txt`, `s5_rp_status_start.txt`, `s5_rp_status_end.txt`         |
| S6 | Tryb ECO, 30 min                                                                                                              | `s6_eco*`                                                                                      |
| A1 | Funkcje: restart, alarm, adresowanie, zdalna konfiguracja, brak echa, alarm temperatury TT-01                                 | `a1_functions*`, `a1_no_echo*`, `a1_tt_alarm*`                                             |
| A2 | Dokładność HC-SR04P wobec taśmy                                                                                           | `a2_hcsr04.txt`                                                                                |

Przyrostki: `.csv` to ramki czujników, `_rx.csv` to każda odebrana kopia pakietu (bezpośrednio i przez repeater), `_console.txt` to wyjście konsoli loggera, `_summary.txt` to podsumowanie po zatrzymaniu, `_gw.txt` i pliki `.txt` bez przyrostka to polecenia do węzłów i odpowiedzi.

Nazwy plików zmieniono po pomiarach (2026-12-10). Wewnątrz `_console.txt` i `_summary.txt` mogą występować dawne nazwy i ścieżki.

## Kolumny

`<scenariusz>.csv`, jeden wiersz na ramkę:

| Kolumna                                 | Znaczenie                                                                                                                    |
| --------------------------------------- | ---------------------------------------------------------------------------------------------------------------------------- |
| `pc_time`                             | czas laptopa przy odbiorze (czas odniesienia; zegary węzłów nie mają RTC)                                                |
| `node`, `sender_key`                | nazwa węzła i prefiks jego klucza publicznego                                                                              |
| `type`, `seq`, `session`          | typ ramki (`D` pomiar, `HB` heartbeat, `ALARM`, `OK`, `BOOT`…), numer kolejny, numer sesji (rośnie po restarcie) |
| `hops`, `path_hash_size`            | liczba skoków (0 bezpośrednio, 1 przez RP-01)                                                                              |
| `snr_db`, `rssi_dbm`                | jakość odbioru w bramce (`snr=0` i brak RSSI, gdy telefon był połączony przez BLE)                                    |
| `sender_ts`                           | znacznik czasu z zegara węzła                                                                                              |
| `T`, `H`, `P`                     | TT-01: temperatura [°C], wilgotność [%], ciśnienie [hPa]                                                                 |
| `D`, `L`, `B`                     | LT-01: odległość [cm], poziom [%], napięcie ogniwa [V]                                                                   |
| `TH`, `V`, `E`, `TEST`, `RST` | próg alarmu, wersja ramki, brak echa / błąd czujnika, alarm testowy, przyczyna restartu                                   |
| `duplicate`, `gap`                  | kopia już odebranej ramki; liczba brakujących numerów przed ramką                                                        |
| `payload_id`, `raw`                 | identyfikator pakietu, treść ramki                                                                                         |

`<scenariusz>_rx.csv`: `pc_time`, `snr_db`, `rssi_dbm`, `route` (flood/direct), `payload_type`, `hops`, `path` (skróty repeaterów), `payload_id`, `copy` (numer kopii tego samego pakietu).

PDR liczony z ciągłości `seq` w obrębie sesji: ramki utracone po ostatniej odebranej nie są liczone.

## Przebiegi prądu

`current/<fw>/<węzeł>_<tryb>_<ujęcie>.png`: `tx_<n>` pojedynczy impuls nadawania (100 ms/dz.), `cycle`/`cycle60s` okno 60 s, `zoom_<podstawa>` zbliżenie, `fine` skala 10 mV/dz. TT-01 w `fw_b/`: pliki bez `_B_` to firmware zbudowany przed zmianami dla nRF52 (zachowuje się jak A). Wartości liczbowe w `results/energy.csv`; próbki CSV mają kolumny `t_s, v_V, i_mA` (bez korekty zera oscyloskopu).
