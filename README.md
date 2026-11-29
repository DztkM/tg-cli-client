# tg cli client

Mini konsolowy klient Telegrama oparty na oficjalnej bibliotece
[TDLib](https://core.telegram.org/tdlib). Przeglądanie listy prywatnych czatów,
czytanie wiadomości w wybranym czacie i wysyłanie nowych wiadomości tekstowych.

## Zależności
- Windows x64, GCC (MinGW-w64, testowane na GCC 16.2 winlibs), CMake 3.28+, Ninja
- TDLib (Boost Software License 1.0) - gotowa kompilacja `tdjson` z pakietu NuGet
  `tdlib.native.win-x64` 1.8.71, pobierana automatycznie przez CMake (z kontrolą SHA256)
- Boost 1.92.0 (JSON, Program_options) - oficjalne archiwum CMake (~100 MB), pobierane
  automatycznie do `third_party/` (z kontrolą SHA256); budowane są tylko potrzebne biblioteki
- Visual C++ Redistributable 2019+ (wymagany przez `tdjson.dll`)

## Budowanie
```powershell
cmake -S . -B build -G Ninja
cmake --build build
.\build\tg_client.exe
```
Lokalne ścieżki (kompilator, plik certyfikatów) można trzymać w `CMakeUserPresets.json`
(nie jest commitowany), wtedy wystarczy `cmake --preset local` i `cmake --build --preset local`.

Jeśli pobieranie kończy się błędem 60 (certyfikat SSL), CMake nie ma pliku certyfikatów:
dodaj `-DCMAKE_TLS_CAINFO=<Git>/mingw64/etc/ssl/certs/ca-bundle.crt`.

## Konfiguracja
Ustaw zmienne środowiskowe `TG_API_ID` i `TG_API_HASH` (z https://my.telegram.org).
Katalog `tdlib-db/` zawiera sesję konta - nie commituj go.
