# Budowa węzłów

Opis dotyczy czterech węzłów: GW-01 (bramka), RP-01 (Repeater), LT-01 (poziom cieczy), TT-01 (temperatura). Wszystkie mają taki sam korpus, różnią się czujnikiem i dolną płytą.

## 1. Części

**Elektronika**

| Część                                         | Sztuk                                                                |
| ------------------------------------------------ | -------------------------------------------------------------------- |
| XIAO ESP32-S3 z modułem Wio-SX1262              | 3 (GW-01, RP-01, LT-01)                                              |
| XIAO nRF52840 z modułem Wio-SX1262              | 1 (TT-01)                                                            |
| Czujnik HC-SR04P (wersja na 3,3 V)               | 1 (LT-01)                                                            |
| Czujnik BME280                                   | 1 (TT-01)                                                            |
| Antena 868 MHz ze złączem SMA                  | 4                                                                    |
| Przewód u.FL – gniazdo SMA, 100 mm             | 4                                                                    |
| Ogniwo 18650 z koszykiem                         | 4 (w TT-01 zamiast niego można użyć powerbanka z przewodem USB-C) |
| Rezystor 220 kΩ                                 | 6 (po 2 na węzeł z ESP32-S3)                                       |
| Kondensator 100 nF                               | 3 (po 1 na węzeł z ESP32-S3)                                       |
| Płytka uniwersalna przycięta do 44 × 50 mm    | 4                                                                    |
| Gniazdo goldpin żeńskie 1 × 7, raster 2,54 mm | 8                                                                    |
| Piny goldpin męskie                             | 16 (mostek ogniwa 4 × 2, przyłącze czujnika 2 × 4)               |
| Przewód Dupont żeńsko-żeński                | 12 (4 mostki ogniwa, 8 do czujników)                                 |

**Obudowa:** 16 wkładek wtapianych M3, 16 śrub M3 × 8–10, do osłony BME280 dodatkowo 2 śruby M3 × 8 z nakrętkami.

## 2. Połączenia

Schematy ideowe: [`node_brd/pdf/`](../../node_brd/pdf/) (źródła KiCad w [`node_brd/kicad/`](../../node_brd/kicad/)). Poniższe tabele zawierają te same połączenia.

Moduł wpina się w dwie listwy gniazd przylutowane na środku płytki, przy jej dolnej krawędzi, złączem USB-C w dół: wtyk USB musi być dostępny od dołu obudowy. Pozostałe elementy można rozmieścić dowolnie w wolnej części płytki.

Ogniwo dołącza się przez mostek: dwa piny goldpin zwierane przewodem Dupont (JP1 na schematach), dzięki czemu ogniwo można odłączyć bez lutowania. Czujnik dołącza się przewodami Dupont do czterech pinów goldpin przylutowanych do płytki (J2 na schematach).

### Obwód ogniwa: GW-01, RP-01 i LT-01

| Od           | Do                     | Uwagi                                                          |
| ------------ | ---------------------- | -------------------------------------------------------------- |
| + ogniwa     | pierwszy pin mostka    |                                                                |
| drugi pin mostka | R1 i pole BAT+ modułu | pole BAT+ jest na spodzie XIAO, łączy się cienkim przewodem |
| R1 (220 kΩ) | R2, C1 i pin D0        | środek dzielnika napięcia                                    |
| R2 (220 kΩ) | GND                    |                                                                |
| C1 (100 nF)  | GND                    | równolegle do R2                                              |
| − ogniwa    | pin GND                |                                                                |

### Czujnik: LT-01 (HC-SR04P)

| HC-SR04P | Moduł |
| -------- | ------ |
| VCC      | 3V3    |
| GND      | GND    |
| Trig     | D1     |
| Echo     | D2     |

Czujnik zasila się napięciem 3,3 V, bez dzielnika na linii Echo.

### Czujnik: TT-01 (BME280)

| BME280 | Moduł |
| ------ | ------ |
| SDA    | D7     |
| VCC    | 3V3    |
| GND    | GND    |
| SCL    | D6     |

Magistrala I2C jest na D6 i D7, bo domyślne D4 i D5 zajmuje moduł Wio-SX1262.

### Ogniwo: TT-01

TT-01 może pracować z ogniwa 18650 tak jak pozostałe węzły. XIAO nRF52840 ma wbudowany obwód pomiaru napięcia ogniwa, więc dzielnik R1, R2 i C1 nie jest potrzebny:

| Od         | Do                | Uwagi                                   |
| ---------- | ----------------- | --------------------------------------- |
| + ogniwa   | pierwszy pin mostka | mostek jak w pozostałych węzłach |
| drugi pin mostka | pole BAT+ modułu | cienki przewód do pola na spodzie XIAO |
| − ogniwa  | pin GND           |                                         |

W oprogramowaniu należy wtedy w środowisku `node1_nrf52_TT-01` pliku `MeshCore/platformio.local.ini` usunąć `SENSOR_NO_BATTERY` i odkomentować `SENSOR_BATTERY_ALERTS`: węzeł zacznie przesyłać napięcie ogniwa i zgłaszać jego niski stan.

W egzemplarzu z pracy przy montażu uszkodzono pole BAT+, dlatego TT-01 był zasilany z powerbanka przez złącze USB-C modułu. Ogniwa nie wolno dołączać zamiast tego do pinów 5V ani 3V3: pierwszy jest połączony z napięciem USB, a napięcie pełnego ogniwa (4,2 V) na drugim przekracza dopuszczalne zasilanie nRF52840. Złącze J3 ze schematu służyło tylko do pomiaru prądu z zasilacza laboratoryjnego i nie jest potrzebne.

## 3. Montaż

1. Przylutować gniazda modułu, a potem pozostałe elementy i połączenia według tabel.
2. Sprawdzić płytkę multimetrem.
3. Przylutować cienki przewód do pola BAT+ na spodzie modułu XIAO, a jego drugi koniec do drugiego pinu mostka (w GW-01, RP-01 i LT-01 jest tam też R1). Krok pomija się w TT-01 zasilanym z powerbanka.
4. Wtopić 4 wkładki M3 w słupki korpusu i przykręcić gniazdo SMA do górnej ścianki.
5. Wpiąć moduł w gniazda, złączem USB-C w dół, podłączyć wtyk u.FL do Wio-SX1262 i przykręcić antenę.
6. Wpiąć przewody czujnika w piny goldpin według tabeli.
7. Wgrać i ustawić oprogramowanie według rozdziału [Uruchomienie sieci](../../README.md#uruchomienie-sieci).
8. Włożyć ogniwo przy zdjętym mostku. Między przewodami + i − ogniwa na płytce powinno być od 3,6 do 4,2 V. Dopiero po sprawdzeniu założyć mostek.
9. Wsunąć koszyk i płytkę do korpusu, zamocować czujnik w płycie dolnej, założyć uszczelkę i przykręcić płytę 4 śrubami.

## 4. Pliki do druku 3D

| Plik                                                 | Sztuk | Materiał |
| ---------------------------------------------------- | ----- | --------- |
| `body.stl`                                         | 4     | PETG      |
| `plate_gateway_usb.stl` (GW-01)                    | 1     | PETG      |
| `plate_blank.stl` (RP-01)                          | 1     | PETG      |
| `plate_hcsr04.stl` (LT-01)                         | 1     | PETG      |
| `plate_bme280.stl` i `bme280_shield.stl` (TT-01) | po 1  | PETG      |
| `gasket_tpu.stl`                                   | 4     | TPU       |

Modele do edycji: `NodeCase_print.f3d` i `NodeCase_print.step`.
