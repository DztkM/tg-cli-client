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
- GoogleTest 1.17.0 (do testów jednostkowych) - pobierany automatycznie do `third_party/`
  (z kontrolą SHA256), gdy `TG_BUILD_TESTS=ON` (domyślnie)
- Visual C++ Redistributable 2019+ (wymagany przez `tdjson.dll`)

## Budowanie
```powershell
cmake -S . -B build -G Ninja
cmake --build build
.\build\tg_client.exe
```
Uruchomienie testów jednostkowych:
```powershell
ctest --test-dir build --output-on-failure
```
Aby zbudować projekt bez testów (i bez pobierania GoogleTest), dodaj `-DTG_BUILD_TESTS=OFF`
do pierwszego polecenia `cmake`.
Lokalne ścieżki (kompilator, plik certyfikatów) można trzymać w `CMakeUserPresets.json`
(nie jest commitowany), wtedy wystarczy `cmake --preset local` i `cmake --build --preset local`.

Jeśli pobieranie kończy się błędem 60 (certyfikat SSL), CMake nie ma pliku certyfikatów:
dodaj `-DCMAKE_TLS_CAINFO=<Git>/mingw64/etc/ssl/certs/ca-bundle.crt`.

## Konfiguracja
Program potrzebuje kluczy aplikacji `api_id` i `api_hash` z https://my.telegram.org (API development tools).
Bierze je ze zmiennych środowiskowych `TG_API_ID` i `TG_API_HASH`, a jeśli ich nie ma - z pliku
`<db-dir>/api.json`. Przy pierwszym uruchomieniu bez nich pyta o klucze i zapisuje je do tego pliku.

Katalog `tdlib-db/` zawiera sesję konta i `api.json` - nie commituj go.

## Użycie
```
tg_client [--db-dir KATALOG] [--test-dc] [--help]
```
- `--db-dir` - katalog bazy TDLib (domyślnie `tdlib-db`), tam zostaje zapisane logowanie;
- `--test-dc` - serwery testowe Telegrama;
- `--help` - opcje i lista komend.

Przy pierwszym uruchomieniu program prosi o numer telefonu, kod z Telegrama i ewentualnie hasło 2FA.
Następne uruchomienia logują się same. Rejestracja nowego konta nie jest obsługiwana.

Komendy po zalogowaniu:

| Komenda | Działanie |
|---|---|
| `/chats [P]` | lista prywatnych czatów (z liczbą nieprzeczytanych), strona P po 20 czatów, domyślnie pierwsza; strzałki w lewo / w prawo zmieniają stronę |
| `/open N` | otwiera czat numer N z `/chats` (numeracja ciągła przez wszystkie strony) i pokazuje 20 ostatnich wiadomości |
| `/older` lub strzałka w górę | 20 starszych wiadomości otwartego czatu |
| `/newer` lub strzałka w dół | powrót do nowszych wiadomości |
| dowolny tekst bez `/` | wysyła wiadomość do otwartego czatu |
| `/help` | lista komend |
| `/logout` | wylogowanie i wyjście |
| `/quit` | wyjście, logowanie zostaje zapisane |

Strzałki działają na pustej linii (w trakcie pisania mają zwykłe znaczenie - historię konsoli)
i tylko w prawdziwej konsoli; w oknie Run w CLion trzeba włączyć "Emulate terminal in the output console".
Po każdej komendzie ekran jest czyszczony, a wpisany tekst wiadomości znika - zostaje tylko wysłana wiadomość.

Nowe wiadomości w otwartym czacie pojawiają się od razu i są oznaczane jako przeczytane;
o wiadomości w innym prywatnym czacie program informuje jedną linią.

## Budowa programu
- `main.cpp` - opcje wiersza poleceń (Boost.Program_options) i klucze API;
- `App` - główna pętla: logowanie, komendy, wypisywanie;
- `TdClient` - komunikacja z `tdjson`: wątek `td_receive`, żądania z callbackami dopasowanymi po `@extra`;
- `EventQueue` - kolejka zdarzeń między wątkami (TDLib, konsola) a wątkiem głównym;
- `Console` - czytanie linii z konsoli w UTF-8 (`ReadConsoleW`), żeby działały polskie znaki;
- `ChatList` - czaty i użytkownicy z aktualizacji TDLib, posortowana lista prywatnych czatów;
- `Commands` - parsowanie komend.

Cała logika działa w wątku głównym, pozostałe wątki tylko wkładają zdarzenia do kolejki.
Użyte elementy C++20/23: `std::variant` + `std::visit`, domyślny `operator<=>`, ranges (`std::views`,
`std::ranges::to`), concept w `TdClient::send`, `std::expected`, `std::jthread`,
`std::move_only_function`, `std::chrono` (`zoned_time`, `sys_seconds`).

## Plany rozwoju
- wysyłanie i pobieranie załączników (zdjęcia, pliki);
- wsparcie dla Linux i macOS.

## Użycie AI
Przy projekcie korzystałem z Claude Code (Opus) do integracji z TDLib, refaktoryzacji,
pisania testów oraz części kodu. Cały wygenerowany kod został przeze mnie przejrzany,
zweryfikowany i poprawiony.
