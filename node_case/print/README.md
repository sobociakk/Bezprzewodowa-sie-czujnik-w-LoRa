# NodeCase – pliki do druku (wersja B, wąska)

Korpus 68 × 65 × 84 mm (głębokość z listwami na opaski z tyłu), wnętrze 46 × 54 × 81 mm.
Montaż: 2 opaski zaciskowe (do 5 mm szerokości) przez tunele w tylnych listwach – u góry i u dołu –
dookoła słupa, rury lub gałęzi. Obudowa zawsze pionowo: antena do góry.

Wszystkie pliki STL są w milimetrach, już obrócone do pozycji druku (część leży na stole, z = 0).
Żadna część nie wymaga podpór. Model źródłowy: `NodeCase_print.f3d` (Autodesk Fusion) i `NodeCase_print.step`.

## Części i ilości (4 węzły: HC-SR04P, BME280, repeater, gateway)

| Plik | Szt. | Materiał | Uwagi |
| --- | --- | --- | --- |
| `body.stl` | 4 | PETG | górna ścianka (SMA) na stole |
| `plate_hcsr04.stl` | 1 | PETG | otwory na przetworniki od strony stołu |
| `plate_bme280.stl` | 1 | PETG | |
| `bme280_shield.stl` | 1 | PETG | uszami na stole |
| `plate_gateway_usb.stl` | 1 | PETG | gateway (w pomieszczeniu): szczelina 15 × 9 mm na wtyk USB-C, w osi gniazda XIAO ESP32S3 |
| `plate_blank.stl` | 1 | PETG | repeater na baterii (ładowanie w pomieszczeniu po zdjęciu płyty) |
| `gasket_tpu.stl` | 4 | TPU 95A | albo sznur silikonowy Ø2 mm w rowku |

`NodeCase_print.f3d` / `.step` – te same części w jednym pliku.

## Ustawienia druku (PETG)

- warstwa 0,2 mm, dysza 0,4 mm
- **4 obrysy (ścianki)**, 5 warstw góra / dół – szczelność
- wypełnienie 25–30 % (gyroid), bez podpór
- uszczelka TPU: 100 % wypełnienia, ok. 20 mm/s

Na próbę przed pełnym drukiem: otwór pod wkładkę M3 (4,0 mm) i płyta HC-SR04P (zatrzask, otwory).
Żebra na płytach dolnych (1,6 mm) wchodzą w szczeliny prowadnic korpusu – jeśli wchodzą ciasno,
przetrzyj je papierem ściernym.

## Do kupienia (na 4 węzły)

- 16 × wkładka wtapiana M3 (otwór 4,0 mm) + 16 × śruba M3 × 8–10
- 2 × śruba M3 × 8 + 2 × nakrętka M3 (osłona BME280)
- 4 × gniazdo SMA przepustowe z przewodem u.FL (100 mm)
- 4 × płytka uniwersalna 5 × 7 cm, **przycięta do 44 × 50 mm** (grubość 1,6 mm)
- 8 × listwa żeńskich gniazd goldpin 1 × 7, raster 2,54 mm, wysokość 8,5 mm (moduły wpinane w płytkę)
- gateway: przewód USB-C (wtyk z osłoną maks. ok. 12,5 × 7 mm) + zasilacz 5 V
- klej na gorąco
- 8 × opaska zaciskowa, szerokość 3,6–4,8 mm (najlepiej czarne, odporne na UV), długość wg obwodu słupa

## Montaż

1. Wtop wkładki M3 w 4 słupki korpusu (lutownica ok. 220 °C).
2. Wkręć SMA w górną ściankę, wepnij u.FL do modułu SX1262 (nadmiar przewodu zwiń przed płytką).
3. Wsuń koszyk 18650 w kanał przy lewej tylnej ściance.
4. Na płytce uniwersalnej przylutuj 2 listwy żeńskich gniazd goldpin (na środku, przy dolnej krawędzi)
   i wepnij w nie moduł: XIAO ESP32S3 (z Wio-SX1262 na złączu B2B) albo nakładkę Wio-SX1262 for XIAO
   z wpiętym od góry XIAO nRF52840; złącze USB-C w dół. Wsuń płytkę od dołu w prowadnice.
   Szczelina w płycie gatewaya jest ustawiona pod moduł wpięty w gniazda 8,5 mm.
5. HC-SR04P: zatrzaśnij w płycie; piny wychodzą w lewo, w stronę wolnego miejsca przed
   koszykiem – lepiej przylutować przewody albo zagiąć piny niż używać wtyków Dupont.
6. Załóż uszczelkę w rowek płyty i przykręć płytę 4 śrubami – żebra płyty wchodzą
   w prowadnice i podpierają płytkę od dołu.
7. Gateway: przewód USB-C wsuwa się od dołu przez szczelinę w płycie prosto w gniazdo XIAO
   (ok. 31 mm od zewnętrznej powierzchni płyty) – zasilanie, ładowanie i firmware bez otwierania.
   Szczelina nie jest uszczelniona: gateway tylko w pomieszczeniu.

Węzły z czujnikami i repeater: ładowanie i wgrywanie firmware'u w pomieszczeniu, po zdjęciu płyty
(gniazdo USB-C XIAO jest wtedy dostępne od dołu).
