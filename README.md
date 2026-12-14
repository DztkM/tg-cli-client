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
- stb_image 2.34 (public domain) - dekodowanie JPEG podglądów zdjęć, jeden nagłówek pobierany
  automatycznie do `third_party/` (przypięty commit, z kontrolą SHA256)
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
tg_client [--config PLIK] [--db-dir KATALOG] [--test-dc] [--chats-page-lines N]
          [--history-page-lines N] [--history-overlap N] [--help]
```
- `--config` - plik konfiguracyjny (domyślnie `tg_client.ini` w bieżącym katalogu; gdy go nie ma, obowiązują wartości domyślne);
- `--db-dir` - katalog bazy TDLib (domyślnie `tdlib-db`), tam zostaje zapisane logowanie;
- `--test-dc` - serwery testowe Telegrama;
- `--chats-page-lines` - wysokość strony `/chats` w wierszach konsoli (domyślnie 30, co najmniej 5);
- `--history-page-lines` - wysokość strony czatu w wierszach konsoli (domyślnie 30, co najmniej 6);
- `--history-overlap` - ile wiadomości z poprzedniej strony powtórzyć na starszej (domyślnie 1);
- `--help` - opcje i lista komend.

Wszystkie opcje poza `--help` i `--config` można zapisać w pliku konfiguracyjnym jako `nazwa=wartość`;
opcja podana w wierszu poleceń ma pierwszeństwo przed plikiem:
```ini
chats-page-lines=25
history-page-lines=50
history-overlap=2
```

Wysokość strony to cały ekran od pierwszego wiersza do wiersza z komendą, więc najlepiej ustawić ją na liczbę
wierszy okna konsoli (domyślne 30 pasuje do zwykłego okna Windows). Strona wygląda tak:
```
--- Tytuł czatu ---                 1 wiersz (na stronie /chats go nie ma)
wiadomości / czaty                  history-page-lines - 5 / chats-page-lines - 4 wiersze,
(puste wiersze)                     brakujące wiersze są uzupełniane pustymi
(podpowiedź lub numer strony)       1 wiersz, pusty, gdy nie ma podpowiedzi
(komunikat)                         1 wiersz na komunikaty i błędy, np. (these are the newest messages)
                                    1 pusty wiersz
> wpisywana komenda                 1 wiersz
```
Dzięki temu wiersz z komendą zawsze jest w tym samym miejscu. Nowy komunikat zastępuje poprzedni,
a znika po następnej komendzie lub strzałce.

Strona czatu jest liczona w wierszach konsoli, a nie w wiadomościach: wiadomość zajmuje tyle wierszy, ile
linii ma jej tekst (program sam zawija go do szerokości okna minus jedna kolumna), a podgląd zdjęcia dodaje
wszystkie swoje wiersze (do 20). Wiadomość, która nie mieści się w reszcie strony, ale zmieściłaby się na
pustej, przechodzi w całości na starszą stronę. Wiadomość wyższa niż cała strona (długi tekst; zdjęcie przy
`history-page-lines` poniżej 26) jest dzielona: jej ostatnie wiersze wypełniają resztę strony, a starsza
strona zaczyna się od wiersza, na którym ją przecięto - tak jak w przeglądarce tekstu.
Nowa wiadomość na najnowszej stronie wczytuje ją od nowa, a najstarsze wiadomości, które się już nie mieszczą,
przechodzą na starszą stronę.
Powtórzone wiadomości (`history-overlap`) to najstarsze wiadomości bieżącej strony, pokazane na dole starszej.
Zajmują najwyżej połowę strony, więc zdjęcie na granicy stron zwykle nie jest powtarzane, a każda strona
pokazuje przynajmniej jedną nową wiadomość. Na granicy, na której przecięto długą wiadomość, nic nie jest
powtarzane.

Przy pierwszym uruchomieniu program prosi o numer telefonu, kod z Telegrama i ewentualnie hasło 2FA.
Następne uruchomienia logują się same. Rejestracja nowego konta nie jest obsługiwana.

Komendy po zalogowaniu:

| Komenda | Działanie |
|---|---|
| `/chats [P]` | lista prywatnych czatów (z liczbą nieprzeczytanych), strona P (`chats-page-lines` czatów), domyślnie pierwsza; strzałki w lewo / w prawo zmieniają stronę |
| `/open N` | otwiera czat numer N z `/chats` (numeracja ciągła przez wszystkie strony) i pokazuje ostatnie wiadomości (jedną stronę) |
| `/older` lub strzałka w górę | starsze wiadomości otwartego czatu (następna strona) |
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

Naklejka jest pokazywana jako tekst z jej emoji i nazwą zestawu: `[sticker 😂 · Funny Cats]`. Nazwę zestawu
program pobiera raz (`getStickerSet`) i pamięta do końca działania; zanim przyjdzie, naklejka wygląda tak:
`[sticker 😂]`, a po jej nadejściu strona jest rysowana od nowa. Emoji wyświetla się poprawnie w Windows Terminal,
w zwykłej konsoli Windows może być widoczne jako kwadrat.

Pod zdjęciem (a także wideo czy dokumentem z miniaturą) program rysuje mały podgląd z kolorowych
znaków `▀`: kolor tekstu to górny piksel komórki, kolor tła - dolny. Podgląd powstaje z `minithumbnail`,
którą TDLib przysyła razem z wiadomością (JPEG ok. 40 px), więc nic nie jest pobierane i obraz jest rozmyty.
Podgląd mieści się w 40×20 komórkach (`Settings::preview_columns`, `preview_rows`), czyli 40×40 pikseli -
tyle, ile ma `minithumbnail`; większy podgląd jest powiększany interpolacją dwuliniową.
Miniatura to JPEG o rozmiarze kilkuset bajtów, więc widać na niej bloki kompresji 8×8 - dlatego, jak oficjalne
klienty, program ją rozmywa (filtr Gaussa, σ = 1 piksel, `Settings::preview_blur`). Gdy wyjście jest przekierowane, podgląd nie jest rysowany.

## Budowa programu
- `main.cpp` - opcje wiersza poleceń i pliku konfiguracyjnego (Boost.Program_options) i klucze API;
- `App` - główna pętla: logowanie, komendy, wypisywanie;
- `TdClient` - komunikacja z `tdjson`: wątek `td_receive`, żądania z callbackami dopasowanymi po `@extra`;
- `EventQueue` - kolejka zdarzeń między wątkami (TDLib, konsola) a wątkiem głównym;
- `Console` - czytanie linii z konsoli w UTF-8 (`ReadConsoleW`), żeby działały polskie znaki;
- `ChatList` - czaty i użytkownicy z aktualizacji TDLib, posortowana lista prywatnych czatów;
- `Commands` - parsowanie komend;
- `Pages` - podział na strony: zawijanie tekstu do wierszy konsoli, układ strony (które wiadomości i które ich wiersze) i ile wiadomości powtórzyć;
- `Thumbnail` - base64, dekodowanie JPEG (stb_image) i rysowanie obrazu znakami `▀` w 24-bitowych kolorach.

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
