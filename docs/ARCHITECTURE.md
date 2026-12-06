# Architektura TTGO Speaker

## Cel i aktualny zakres

Docelowo urządzenie ma nagrywać głos mikrofonem INMP441 na ESP32 TTGO T-Display,
wysyłać nagranie do istniejącego API i prezentować wynik. Model oraz porównanie
wzorców mówców pozostają na serwerze.

**Obecna implementacja: etap 4, generator PCM16 i budowanie nagłówka WAV.**
Istnieje jedno własne zadanie przechwytywania audio. Dane są przygotowywane
blokami, zliczane i sumowane lokalnie. Osobny moduł buduje 44-bajtowy nagłówek
WAV; inicjalizacja sprawdza jego przygotowanie dla konfiguracji sesji. Obsługa
mikrofonu, kolejka audio, zapis pliku, sieć oraz LCD należą do kolejnych etapów.

## Podział odpowiedzialności

| Część | Odpowiedzialność |
| --- | --- |
| [main](../main/ttgo-speaker.c) | Start aplikacji, inicjalizacja komponentu, jedno żądanie diagnostycznej sesji i obsługa błędów jego API |
| [audio_capture](../components/audio_capture/audio_capture.c) | Konfiguracja audio, jej walidacja, utworzenie zadania, generator i przygotowanie kolejnych bloków |
| [audio_format](../components/audio_format/wav_header.c) | Budowanie nagłówka WAV do bufora; standardowe C bez zależności od sprzętu, FreeRTOS i plików |
| FreeRTOS w ESP-IDF | Uruchamianie i planowanie zadań oraz blokujące oczekiwanie na powiadomienia |

[Publiczny nagłówek](../components/audio_capture/include/audio_capture.h)
udostępnia tylko `audio_capture_init()` i `audio_capture_request()`, zwracające
`esp_err_t`. Uchwyt zadania, konfiguracja i funkcje pomocnicze są prywatne dla
komponentu. Dzięki temu kod aplikacji zleca operację bez znajomości szczegółów
generatora i wywołań FreeRTOS.

Inicjalizacja jest wywoływana raz podczas startu. Po jej sukcesie zadanie już
istnieje, ale czeka na żądanie. Powrót z funkcji żądania oznacza przekazanie
powiadomienia, a nie ukończenie sesji. Powiadomienia nie tworzą kolejki zleceń:
przy `pdTRUE` oczekujące powiadomienia są pobierane razem i zerowane. Obecna
aplikacja wysyła jedno żądanie; reguły obsługi żądań podczas zajętości powstaną
przy sterowaniu sesją.

## Przebieg sesji i przepływ danych

```mermaid
flowchart TD
    Main["app_main()"] --> Init["audio_capture_init()<br/>walidacja i przygotowanie nagłówka WAV"]
    Init -->|"xTaskCreate"| Wait["audio_capture_task<br/>oczekiwanie na powiadomienie"]
    Init -->|"ESP_OK"| Request["audio_capture_request()"]
    Request -.->|"xTaskNotifyGive"| Wait
    Wait -->|"odebrane żądanie"| Generator["Generator próbek PCM16"]
    Generator -->|"bieżący blok"| Consume["Zliczanie bloków i próbek<br/>sumowanie wartości PCM"]
    Consume --> Done{"Przygotowano 80 000 próbek?"}
    Done -->|"nie"| Generator
    Done -->|"tak"| Log["Log podsumowania sesji"]
    Log --> Wait
```

Zadanie oczekuje w `ulTaskNotifyTake(pdTRUE, portMAX_DELAY)`. Gdy nie ma
powiadomienia, pozostaje w stanie Blocked i nie odpytuje flagi w pętli.
Powiadomienie wysłane przed rozpoczęciem oczekiwania również jest zapamiętane.
Sukces utworzenia zadania nie oznacza, że dotarło ono już do oczekiwania.
Kolejność logów z różnych zadań po utworzeniu zadania przechwytywania zależy od
planowania FreeRTOS; instrukcje w pojedynczym zadaniu zachowują kolejność.

Generator utrzymuje ciągłość przebiegu między blokami przez numer pierwszej
próbki. Ostatni blok ma długość ograniczoną do brakującej liczby próbek.
Po sesji liczniki są resetowane przy obsłudze następnego żądania.

## Format audio i obliczenia

| Wielkość | Obecne założenie / obliczenie |
| --- | --- |
| Częstotliwość próbkowania | 16 000 Hz |
| Kanały | Jeden, mono |
| Format próbki w buforze | Signed PCM16, `int16_t`, 2 B |
| Docelowa liczba próbek | 80 000 |
| Reprezentowany czas audio | `80 000 / 16 000 = 5 s` |
| Maksymalny blok | `1024 × 2 = 2048 B`, reprezentuje `64 ms` audio |
| Pełna sesja | `80 000 × 2 = 160 000 B` danych PCM |
| Podział na bloki | `78 × 1024 + 128 = 80 000`, razem 79 bloków |
| Sygnał diagnostyczny | Przebieg piłokształtny, okres 64 próbek, `16 000 / 64 = 250 Hz` |

Generator nie jest taktowany zegarem mikrofonu: przygotowanie danych
reprezentujących 5 s audio może trwać krócej niż 5 s czasu ściennego.
Całe 160 000 B nie jest przechowywane jednocześnie; zadanie ponownie wykorzystuje
jeden bufor bloku. Jest to rozmiar samego PCM, bez nagłówka WAV.

## Nagłówek WAV

[wav_header_build()](../components/audio_format/include/wav_header.h) otrzymuje
bufor wyjściowy, jego pojemność, częstotliwość i liczbę próbek. Obsługuje
RIFF/WAVE z jednym kanałem signed PCM16 little-endian. Zapisuje dokładnie 44 B,
nie alokuje pamięci i nie zapisuje pliku. Standardowe typy C oraz wynik `bool`
pozwalają używać tego samego kodu na ESP32 i w testach na komputerze.

Układ pliku dla tego wariantu:

```text
[RIFF/WAVE: 12 B][fmt: 24 B][nagłówek data: 8 B][PCM: 2 × N B]
|------------------ nagłówek: 44 B ------------------|
```

Najważniejsze pola dla pięciosekundowego nagrania:

| Pole / wielkość | Wartość lub obliczenie |
| --- | --- |
| Format | Linear PCM, identyfikator 1 |
| Kanały / bity próbki | 1 / 16 |
| `BlockAlign`, pełna ramka audio | `1 × 16 / 8 = 2 B` |
| `ByteRate` | `16 000 × 2 = 32 000 B/s` |
| Rozmiar danych `data` | `80 000 × 2 = 160 000 B` |
| Rozmiar RIFF | `36 + 160 000 = 160 036 B`, czyli rozmiar pliku minus 8 B |
| Rozmiar całego pliku | `44 + 160 000 = 160 044 B` |

Pola liczbowe są zapisywane jawnie jako bajty little-endian, niezależnie od
układu struktur i kolejności bajtów komputera. Przykładowo 16 000 to
`0x00003E80`, a zapis czterobajtowy w nagłówku to `80 3E 00 00`.

Funkcja odrzuca brak lub zbyt mały bufor, zerową częstotliwość i wartości
powodujące przepełnienie 32-bitowych pól `ByteRate` lub rozmiaru RIFF. Przy
błędzie zwraca `false` i pozostawia bufor bez zmian. Pusty nagłówek dla zera
próbek jest dozwolony jako poprawny opis formatu, np. do późniejszej rezerwacji
nagłówka; gotowe nagranie przeznaczone do wysłania będzie wymagało danych audio.

Obecnie nagłówek jest przygotowywany w lokalnym buforze podczas inicjalizacji
przechwytywania i nie jest zachowywany po jej zakończeniu. Przy implementacji
zapisu WAV nagłówek będzie tworzony i finalizowany na podstawie rzeczywistej
liczby zapisanych próbek.

Opis pól formatu: [RIFF](https://learn.microsoft.com/en-us/windows/win32/xaudio2/resource-interchange-file-format--riff-)
i [WAVEFORMATEX](https://learn.microsoft.com/en-us/windows/win32/api/mmeapi/ns-mmeapi-waveformatex).

## Pamięć i wykonanie

- Zadanie przechwytywania ma priorytet 2 i początkowo zarezerwowany stos 8192 B.
  Nie jest przypięte do konkretnego rdzenia.
- Bufor PCM zajmuje 2048 B **wewnątrz tego stosu**. Nie doliczamy go ponownie
  jako osobnej alokacji do zarezerwowanych 8192 B. Pozostałe potrzeby stosu,
  struktury FreeRTOS i zadania systemowe także zużywają pamięć.
- Statyczna, stała konfiguracja pozostaje dostępna po zakończeniu `app_main()`.
  Uchwyt zadania również pozostaje wewnątrz komponentu.
- Rozmiar stosu jest założeniem do późniejszego pomiaru na płytce.

## Błędy i sprawdzenie działania

Komponent zwraca kody błędów do aplikacji: niepoprawne parametry konfiguracji,
brak pamięci na zadanie lub niepoprawną kolejność wywołań. Inicjalizacja odrzuca
ponowne utworzenie istniejącego zadania, a żądanie sesji wymaga wcześniejszej
inicjalizacji. Obie funkcje publiczne są wywoływane z kontekstu zadania;
inicjalizację wykonuje jeden kod startowy.

Oczekiwany log podsumowania dla obecnej konfiguracji:

```text
Capture complete: 80000 samples, 79 blocks, sample sum=-10240000
```

Są to wartości wyliczone z generatora. Nagłówek WAV sprawdzamy w
[testach hostowych](../tests/host/wav_header_test.c), budowanych jako osobny
[projekt CMake](../tests/host/CMakeLists.txt). Ten sam kod formatu jest
kompilowany kompilatorem komputera do wykonania testów oraz kompilatorem
Xtensa podczas budowania firmware.

Testy porównują wszystkie 44 bajty nagłówka z niezależnym wzorcem dla 5 s audio,
sprawdzają puste i krótkie nagrania, granice bufora i 32-bitowych pól oraz
niezmienność bufora po błędzie. Nie zależą od ustawienia `assert`/`NDEBUG`.
W etapie 4 przeszło 5/5 grup testów hostowych oraz kompilacja firmware dla ESP32.
Test wykonania firmware na płytce jest zaplanowany w punkcie 9. Pomiary z
urządzenia będą opisywane oddzielnie od założeń i obliczeń.
