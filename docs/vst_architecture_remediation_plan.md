# MatchGEQ — plan napraw po audycie projektu

Aktualizacja realizacji: **2026-09-08**. Audyt z 2026-09-07 na bazie commita
`97a7a57`, wraz z istniejącymi lokalnymi zmianami.

**Status: etapy 3 (R07, R10, R14) i 4 (R09, R11) zrealizowane w drzewie roboczym.** Etapy 1 i 2
są zapisane odpowiednio w commitach `e628f05` i `12eda8a`. Opisy źródeł błędów
oraz sekcje 1–2 zachowują stan z audytu; aktualne wyniki etapów 3 i 4 opisano poniżej.
Napraw nie wykonywano w ramach samego audytu. Zapisanie planu nie zatwierdza
wyborów zmieniających publiczne API, CMake ani infrastrukturę budowania.

Aktualne ustalenia, priorytety i kryteria odbioru znajdują się przed aneksem
historycznym. Aneks zachowuje poprzedni dokument z 2026-05-17; jego warianty
rozwiązań nie są decyzjami implementacyjnymi. Przy rozbieżności obowiązuje
aktualna część planu.

### Odbiór etapu 3 — 2026-09-08

- **R07:** analiza wymaga pełnego okna 65536 próbek: około 1,49 s przy 44,1 kHz,
  1,37 s przy 48 kHz i 0,68 s przy 96 kHz. Niepełne okna końcowe są pomijane;
  pozostaje dotychczasowy Hann z krokiem N/2. Krótkie/puste dane dają puste widmo,
  pełne okno ciszy zachowuje poziom −200 dB, a nieudany odczyt nie jest widmem.
  Kontroler nie tworzy matchu z tych danych ani z widm NaN/Inf. Każda referencja
  musi być poprawna; nie liczymy po cichu średniej tylko z poprawnych plików.
  GUI pokazuje „Check audio” z objaśnieniem wymagań i blokuje Apply.
- **R10:** zmiana generacji zeruje sugestię; Apply odczytuje wynik i ważność
  wspólnie dla aktualnej generacji. Clear usuwa capture, jego widmo i sugestię,
  zachowując referencje oraz zastosowane gainy. Ponowny LEARN, zmiany listy
  referencji i limitu korekcji unieważniają stare zadania/wyniki. Limit 6/12 dB
  wymaga ponownego Analyze i nie zmienia sam istniejących gainów. Zmiany listy
  i limitu zachowują status Learning; Analyze podczas LEARN jest ignorowane.
  Próbki capture zachowują własny sample rate po ponownym prepare hosta;
  referencje analizowane wcześniej przy innym SR są przeliczane przed matchem.
  Asynchroniczne odświeżenie wykresu odczytuje bieżący status.
- **R14:** GUI pobiera zaakceptowaną listę procesora po operacjach i zmianach
  statusu. Drop ponad pięć plików pokazuje limit; usuwanie, ponowne dodanie,
  zewnętrzne Clear oraz reopen odtwarzają tę samą listę i kolejność.
- **Weryfikacja:** odtworzono regresje przed naprawą (5 scenariuszy procesora/GUI
  oraz brak widma dla krótkiego materiału). Końcowy build Debug VST3 i `ut`
  (pełne `ctest --output-on-failure`) na Windows/MSVC: **103/103 testów**.
  Dodano 14 testów regresji w istniejących targetach analizatora i rzeczywistego
  procesora, w tym test komponentu MatchDrawer z pętlą komunikatów JUCE.
  Przegląd zmian nie wymagał zmian publicznych interfejsów ani CMake.
  Ten etap nie obejmował odsłuchu, DAW, AU/macOS/Linux ani uruchomienia ASan/TSAN.

### Odbiór etapu 4 — 2026-09-08

- **Zatwierdzony kontrakt:** użytkownik zaakceptował parametry, adaptery,
  gesty GUI i dopisanie plików do istniejącego targetu CMake. Szczegóły:
  [stage4_host_state_contract.md](stage4_host_state_contract.md).
- **R11:** 36 natywnych parametrów JUCE; `outputGain` zachowuje ID, indeks 0,
  zakres i default. Dodano 31 pasm, Strength, obie granice i bypass hosta.
  `HostParameterModel` czyta te same wartości co host; wewnętrzny `EqModel`
  jest jedynie cache'em prezentacji. Realtime nie projektuje FIR i nie wywołuje
  GUI; zarządzany worker publikuje filtry. Offline aktualizuje FIR synchronicznie,
  aby wynik nie zależał od harmonogramu workera. Output Gain ma rampę 20 ms.
  Suwaki przekazują gesty begin/end; Reset i Apply zgłaszają pełne edycje.
- **IR:** pozostaje poza automatyzacją. Żądanie podczas playbacku/nieznanego
  transportu czeka; worker stosuje je po zatrzymaniu, również bez GUI.
  Kolejne prepare stosuje żądany rozmiar. Rekonfiguracja synchronizuje DSP,
  opóźnienie dry i latencję hosta. GUI oznacza oczekujący IR gwiazdką.
- **R09:** XML `schemaVersion=1` zapisuje parametry, żądany IR, limit korekcji,
  ścieżki, widma z FFT/sample rate, czas capture i ważną sugestię. Legacy XML
  bez wersji jest migrowany z domyślnym IR 4096. Brakujące pliki nie blokują
  recall ani ponownego Analyze/Apply na zapisanych widmach. Recall odrzuca
  stare zadania i nie wznawia LEARN. Nie zapisuje surowego audio ani stanu okna.
  Preset hosta korzysta z tego samego pełnego formatu. Cały dokument jest
  walidowany przed mutacją; błędne dane nie nadpisują części stanu.
- **GUI:** otwarcie okna nie obcina gainów do limitu 6 dB; skala rozszerza się
  do 12 dB, jeśli wymaga tego zapisany gain. Automatyzacja odświeża edytor,
  a reopen odczytuje aktualne parametry bez zmiany brzmienia.
- **Weryfikacja:** przed naprawą testy odtworzyły utratę IR w recall i obcięcie
  gainów przy otwarciu GUI. Dodano 18 testów rzeczywistego procesora/GUI.
  Końcowy Debug VST3 i pełne CTest na Windows/MSVC: **121/121**, 48,73 s.
  Pokryto kontrakt wszystkich parametrów, automatyzację bez GUI i offline,
  powtarzalność audio, gesty, reopen, wszystkie IR i kolejności prepare/recall,
  brakujące referencje, odrzucanie starych analiz i uszkodzonego stanu.
  Logi lokalne: `build/stage4-before.txt`, `build/stage4-ctest-results.txt`.
  ASan: VST3 i target procesora skompilowane; **41/41 testów procesora/GUI**
  przeszło bez raportów błędów pamięci (48,83 s). Logi:
  `build/stage4-asan-build.txt`, `build/stage4-asan-results.txt`.
- **Granice:** nie wykonano testów w DAW, odsłuchu, AU/macOS/Linux ani TSAN.
  Hostowe UI automatyzacji, zapis sesji konkretnego DAW i jego reakcję na zmianę
  PDC należy sprawdzić w etapie 5. Wyniki automatyczne tego nie zastępują.

### Etap 5 — implementacja i testy automatyczne zakończone

Decyzja użytkownika z 2026-09-28: „zostaw testy w daw nie robmy tego”.
Dalsze próby w DAW i związany z nimi odsłuch wyłączono z bieżącego zadania.
Nie traktujemy tego jako pozytywnego odbioru hostowego ani odsłuchowego.

Kontrakt zmian API i hosta zatwierdzony przez użytkownika:
[stage5_lifecycle_contract.md](stage5_lifecycle_contract.md).

- Naprawiono R13: EqModel i MatchingStatus zwracają uchwyty RAII; wszyscy
  odbiorcy przechowują i odpinają subskrypcje. Test 100 otwarć/zamknięć GUI
  potwierdza powrót liczby subskrypcji do bazowej. Testy obejmują odpinanie
  podczas callbacku, usuwanie siebie/innego odbiorcy i uchwyt żyjący dłużej
  niż wydawca. Callbacki statusu są synchronizowane poza mutexem stanu matchingu.
- Przechodzą testy procesora: odrzucenie wyłączonych głównych busów
  i 30 kombinacji mono/stereo, sample rate
  44,1/48/96 kHz, IR 512–8192, bloków 0/1/17/257/8193/31/0/4096 po rekonfiguracji.
- Matching z rzeczywistym audio i plikiem WAV: identyczny sygnał i różnica
  samego poziomu (współczynnik 0,25) dają korekcję poniżej 0,01 dB w każdym
  paśmie. Znany shelf do 6 dB (mieszanka dry i filtra dolnoprzepustowego
  1200 Hz) daje przeciwny kierunek korekcji: gain przy 250 Hz jest co najmniej
  1 dB niższy niż przy 4 kHz. To syntetyczny test przepływu, nie odsłuch muzyki.
  Wynik: `build/stage5-matching-results.txt`, test przeszedł w 1,33 s.
- Naprawiono odtworzone regresje ogona i resetu. Ogon uwzględnia długość FIR,
  aktywne IR i sample rate; reset opróżnia historię audio, zachowując parametry.
  Testy regresji przechodzą. Logi sprzed naprawy: `build/stage5-before.txt`,
  `build/stage5-reset-before.txt`.
- Pełny pierwszy przebieg ujawnił wyścig stopCapture/write w AudioCapture.
  Uporządkowano protokół przyjmowania writerów za pomocą seq_cst.
  Dwa testy stop/prepare powtórzone po 5000 razy przeszły bez błędów
  (`build/stage5-capture-race-after.txt`).
- Odbiór automatyczny 2026-09-11: kompilacja Debug VST3 i Standalone oraz
  **133/133 CTest PASS**, 73,26 s (`build/stage5-ctest-final.txt`).
- ASan: skompilowano VST3 oraz testy procesora, eq_core i audio_capture;
  **82/82 testy PASS** (80 testów w 132,14 s oraz 2 testy obwiedni w 0,10 s).
  Logi: `build/stage5-asan-results.txt`, `build/stage5-asan-envelope-results.txt`.
  TSAN, AU i inne systemy nie zostały zweryfikowane w tym środowisku Windows.
- Pomiar Release, 48 kHz / 256 próbek, 128 bloków z automatyzacją:
  dla czterech instancji p99 wyniosło 1713,7 / 2735,2 / 4393,0 us
  przy IR 512 / 4096 / 8192; budżet bloku 5333,33 us.
  To krótki pomiar syntetyczny, bez kosztu pozostałego projektu DAW
  (`build/stage5-timing-release.txt`), a nie gwarancja pracy realtime.
- Po początkowym braku połączenia uruchomiono Live 12.3.6 i załadowano VST3
  z build-release (ścieżka potwierdzona w modułach procesu). Sprawdzono zmianę
  parametrów z hosta i aktualizację GUI po ponownym otwarciu; host pokazał
  latencję 4096 próbek przy 44,1 kHz. To wyłącznie częściowa próba integracji.
  Playback, PDC w równoległych torach, render, save/load i odsłuch nie mają
  pełnego odbioru; dalsze próby odwołano zgodnie z powyższą decyzją użytkownika.
- Po późniejszej próbie użytkownika odnotowano defekt: PDC w torze równoległym
  działa przy aktywnym EQ oraz przy wyłączeniu urządzenia w Live, ale nie działa
  przy włączeniu przycisku „Bypass” w GUI MatchGEQ. Kod wcześniej zwracał
  parametr „Bypass EQ” także jako specjalny `AudioProcessor::getBypassParameter`,
  choć ten bypass zostawia Output Gain i ma inne znaczenie niż bypass całego
  urządzenia. Poprawka usuwa specjalne mapowanie JUCE, pozostawiając parametr
  `bypass` wśród 36 zwykłych parametrów hosta. To wymaga ponownej weryfikacji
  w Live; testy automatyczne procesora same nie potwierdzają PDC hosta.
  Debug VST3 i Release VST3 oraz cel testów procesora kompilują się po zmianie;
  testów nie uruchomiono zgodnie z decyzją użytkownika o zakończeniu prób DAW.

## 1. Cel produktu i ocena stanu

MatchGEQ to 31-pasmowy korektor stereo z dopasowaniem średniej charakterystyki
tonalnej do nagrań referencyjnych. Pasma ISO obejmują 20 Hz–20 kHz. Produkt
ma formaty VST3, AU i Standalone; audyt uruchomieniowy wykonano na Windows.

Docelowy przepływ użytkownika:

1. Dodanie maksymalnie pięciu referencji WAV/AIFF/FLAC.
2. LEARN: przechwycenie do 30 sekund wejściowego audio przed EQ.
3. Analiza referencji i capture: FFT, normalizacja poziomu medianą widma,
   różnica ref–target, wygładzanie, ważenie i mapowanie na 31 pasm.
4. Apply Match: zastosowanie sugerowanych gainów do modelu EQ.
5. Ręczne poprawki, Strength, wybór zakresu częstotliwości i Output Gain.
6. Porównanie przez bypass oraz zapis/odtworzenie projektu w DAW.

Dopasowanie dotyczy barwy uśrednionej w czasie, nie dynamiki, przestrzeni ani
całości brzmienia. Capture i referencje są obecnie analizowane po sumowaniu
L/R do mono. Przy interpretacji wyników trzeba uwzględnić, że taki pomiar
nie reprezentuje osobno energii kanałów ani składowej Side.

Aktualny tor audio:

```text
Host -> capture przed EQ -> FftEq lub bezpośredni bypass -> Output Gain -> Host
GUI -> EqModel -> efektywne gainy (pasma * Strength * obwiednia zakresu) -> FftEq
Referencje/capture -> analiza offline -> MatchingEngine -> sugerowane gainy -> Apply
```

`FftEq` interpoluje gainy w skali logarytmicznej częstotliwości, wyznacza
odpowiedź minimum-phase i wykonuje overlap-add. Kontrolka „IR” zmienia rozmiar
bloku wewnętrznego i latencję. Biblioteki `ir_engine` i `convolver` są budowane
i testowane, ale nie są używane w aktualnym torze wtyczki. Obsługa wizualizacji
realtime istnieje w GUI jako opcjonalny interfejs, lecz wrapper nie przekazuje
jej źródła danych.

**Ocena:** podstawowy pomysł działa i podział na biblioteki warto zachować.
Projekt pozostaje prototypem z błędami DSP, ryzykami crashów hosta i niepełnym
recall. Zielone testy jednostkowe nie są jeszcze potwierdzeniem poprawności
gotowej wtyczki.

## 2. Dowody z audytu i granice weryfikacji

- `ninja MatchGEQ_VST3 eq_core_ut audio_capture_ut spectrum_analyzer_ut
  file_loader_ut matching_engine_ut fft_eq_ut ir_engine_ut convolver_ut`:
  sukces; istniejący build był aktualny (`no work to do`).
- `ctest --output-on-failure`: **67/67 testów przeszło**.
- Dodatkowy program diagnostyczny skompilowano i uruchomiono z rzeczywistymi
  bibliotekami projektu oraz `PluginProcessor`, bez zmian kodu produktu.
- Nie wykonano odsłuchu, testów w DAW, walidacji AU/macOS/Linux ani pomiarów
  sanitizatorami. Ryzyka współbieżności i lifetime stwierdzono na podstawie kodu;
  nie należy przedstawiać ich jako crashów odtworzonych podczas tego audytu.

Lokalne artefakty pomocnicze:
[ReviewProbe.cpp](../build/review/ReviewProbe.cpp),
[results.txt](../build/review/results.txt),
[compile.rsp](../build/review/compile.rsp).
Są w ignorowanym katalogu `build`, mogą zniknąć po jego wyczyszczeniu i nie
stanowią trwałej części zestawu testów. Poniżej utrwalono najważniejsze wyniki.

### Płaski EQ: zgodność z wejściem po kompensacji latencji

Sinusoida 440 Hz, amplituda 1, 44,1 kHz, 65536 próbek, wszystkie gainy 0 dB.
Wartości błędu oznaczają maksymalną bezwzględną różnicę próbek, nie dB.

| IR / blok wewnętrzny | Blok hosta | Maksymalny błąd |
|---:|---:|---:|
| 512 | 128 | 4,76837e-7 |
| 512 | 257 | 4,76837e-7 |
| 512 | 1024 | 4,76837e-7 |
| 512 | 2048 | **1,70584** |
| 512 | 16384 | **1,89945** |
| 4096 | 128 | 4,76837e-7 |
| 4096 | 257 | 4,76837e-7 |
| 4096 | 1024 | 4,76837e-7 |
| 4096 | 2048 | 4,76837e-7 |
| 4096 | 16384 | **1,89945** |

### Pozostałe próby

| Próba | Wynik |
|---|---|
| Impuls w pozycji 0 vs impuls przesunięty o B−1; gainy 100/125/160/200 Hz: +12/−12/+12/−12 dB; host 128, 44,1 kHz | Po wyrównaniu wyniki różnią się: maksymalny błąd 0,00253458 dla B=512 i 0,000269343 dla B=4096. Stosunek energii błędu do energii odpowiedzi: −27,73 i −45,37 dB. |
| Pusty capture lub 44100 próbek ciszy; FFT analizy 65536 | Wszystkie biny 0 dB; pełne okno ciszy daje −200 dB. |
| Jednosekundowa sinusoida 1 kHz przy 44,1 kHz | Minimum i maksimum widma: 0 dB — brak rzeczywistej analizy. |
| 20 Hz ustawione na +12 dB, IR=512, 44,1 kHz | Wynik identyczny jak dla płaskiego EQ; maksymalna różnica próbek 0. |
| Impuls przez rzeczywisty procesor | Active: szczyt w próbce 4096; bypass: w próbce 0; zgłoszona latencja w obu przypadkach 4096. |
| Save/load rzeczywistego procesora | IR 512 wraca jako 4096; kontrolny gain pasma 1 kHz pozostaje 5 dB. |
| Parametry hosta | Jeden parametr: Output Gain. |
| Layout 5.1 wejście/wyjście | `checkBusesLayoutSupported` zwraca true, choć FftEq obsługuje maksymalnie dwa kanały. |
| Syntetyczny match szerokiego podbicia na deterministycznym szumie | RMS korekcji po 31 pasmach przed zastosowaniem: 1,97356 dB; RMS pozostałej korekcji po zastosowaniu: 0,0441323 dB. |

Ostatnia próba pokazuje, że zasadniczy przepływ matchingu działa dla prostego
materiału. Miarę pozostałej korekcji wyznacza ten sam silnik matchingu; nie jest
to niezależna ocena jakości ani zamiennik testów na muzyce i odsłuchu.

## 3. Rejestr napraw

P1: bezpieczeństwo instancji/hosta lub zasadnicza poprawność audio.
P2: poprawność funkcji, recall, integracja z hostem i lifecycle GUI.
Numery linii wskazują stan z dnia audytu; po zmianach należy szukać podanych metod.

### R01 — P1: zarządzanie lifetime zadań analizy

**Źródło:** `plugin/MatchGEQ/PluginProcessor.cpp:44,194,221`.
`analyzeCapture` i `analyzeReferences` uruchamiają detached threads z `[this]`.
Usunięcie instancji może pozostawić pracę na zniszczonym procesorze.
Ponowne uruchomienie analizy może nadpisać nowszy wynik starszym.

- [ ] Zastąpić detached threads zarządzanym workerem lub kolejką zadań.
- [ ] Ustalić anulowanie i zakończenie pracy przed zniszczeniem jej zależności.
- [ ] Przekazywać stabilne dane wejściowe; capture nie może być nadpisywany,
      a lista referencji zmieniana podczas odczytu przez zadanie.
- [ ] Publikować wyniki w kontrolowanym miejscu; identyfikować generację danych
      i odrzucać wyniki dla nieaktualnego capture, referencji lub konfiguracji.
- [ ] Obsłużyć błędy zadania bez nieobsłużonego wyjątku kończącego proces hosta.

**Odbiór:** start analizy -> usunięcie procesora jest bezpieczne; kilka żądań
stosuje wyłącznie aktualny wynik; zamknięcie GUI nie przerywa poprawnej pracy
instancji. Brak `.detach()` na ścieżce analizy.

### R02 — P1: bezpieczny capture dla zmiennego rozmiaru bloku

**Źródło:** `plugin/MatchGEQ/PluginProcessor.cpp:50,80,84`.
`monoMixBuffer_` jest rozmiarowany raz, a zapisywany do aktualnej długości
bufora hosta. Większy blok podczas LEARN może zapisać poza pamięcią.

- [ ] Przetwarzać capture porcjami mieszczącymi się w buforze albo usunąć
      zależność scratch buffera od długości callbacku.
- [ ] Nie powiększać wektora w `processBlock` i nie zakładać, że stały zapas
      sam w sobie rozwiązuje problem dowolnego bloku hosta.
- [ ] Obsłużyć zerowy blok oraz kanały zgodnie z polityką z R12.

**Odbiór:** `prepareToPlay(...,64)` i capture z blokami 0,1,64,128,256,4096
oraz większymi działa bez wyjścia poza bufor; liczba i wartości przechwyconych
próbek są poprawne. Test także pod ASan, jeśli dostępny.

### R03 — P1: nadpisywanie kolejki wyjściowej FFT

**Źródło:** `eq/fft_eq/src/FftEq.cpp:206,228,244`.
Cały blok hosta jest przetwarzany przed odebraniem wyjścia. Kolejka o rozmiarze
3B może nadpisać nieodebrane próbki. Błąd odtworzono również przy płaskim EQ.

- [ ] Przeplatać przyjmowanie wejścia i odbieranie wyjścia w ograniczonych porcjach.
- [ ] Utrzymywać jawny warunek pojemności kolejki, bez alokacji na audio thread.
- [ ] Zachować rzeczywistą latencję niezależną od porcjowania danych przez hosta.

**Odbiór:** cała macierz rozmiarów z sekcji 2 rekonstruuje płaski sygnał
po latencji z błędem maksymalnym <=1e-5. Dodać niepodzielne, zmienne w czasie
i większe bloki oraz konfiguracje mono/stereo.

### R04 — P1: aliasing czasowy w overlap-add

**Źródło:** `eq/fft_eq/src/FftEq.cpp:149,196`.
Minimum-phase nie gwarantuje dostatecznie krótkiej odpowiedzi impulsowej.
Przy bloku B i FFT 2B metoda wymaga filtra długości najwyżej B+1. Obecny kod
nie zapewnia tego ograniczenia; wynik zależy od pozycji impulsu w bloku.

- [ ] Zaprojektować poprawne filtrowanie: jawnie ograniczona odpowiedź FIR
      z odpowiednim FFT albo prawidłowa konwolucja partycjonowana.
- [ ] Zweryfikować jednocześnie błąd charakterystyki amplitudowej wynikający
      z ograniczania długości filtra; samo ucięcie odpowiedzi nie wystarcza.
- [ ] Zachować spójność obu kanałów przy zmianie filtra oraz ciągłość audio.
- [ ] Przenieść kosztowne projektowanie filtra poza callback, jeśli pomiary
      wykazują przekraczanie budżetu realtime; publikować gotowy stan bez blokad.

**Odbiór:** test przesuwania impulsu, także przez granicę bloku, daje po
wyrównaniu identyczną odpowiedź z błędem <=1e-5 dla impulsu amplitudy 1.
Porównać przetwarzanie blokowe z niezależną konwolucją liniową tego samego FIR.
Sprawdzić sweep/szum/sinusoidy, skrajne gainy, wszystkie rozmiary IR i kilka
sample rates. Testy trzasków muszą uwzględniać ruch parametrów, nie tylko stan stały.

### R05 — P1: spójna latencja active/bypass

**Źródło:** `plugin/MatchGEQ/PluginProcessor.cpp:91`.
Bypass przepuszcza wejście bez latencji, mimo raportowania 4096 próbek,
i zatrzymuje aktualizację buforów FFT. Przy powrocie może wyjść zaległe audio.
Procesor nie nadpisuje też domyślnej obsługi `processBlockBypassed` JUCE.

- [ ] Zapewnić opóźniony dry path lub inną strategię zachowującą tę samą latencję.
- [ ] Utrzymywać aktualny stan potrzebny do powrotu z bypassu.
- [ ] Zapewnić płynne przełączanie i spójną obsługę bypassu GUI oraz hosta.
- [ ] Ustalić i opisać, czy Output Gain działa podczas bypassu; aktualne GUI
      nazywa funkcję „Bypass EQ”, a gain pozostaje aktywny.

**Odbiór:** impulsy active-flat/bypass mają identyczną pozycję dla każdego IR;
przełączanie podczas playbacku nie odtwarza starego audio ani nie powoduje klików.
Zweryfikować PDC w torze równoległym oraz render offline.

### R06 — P1: synchronizacja stanu między wątkami

**Źródło:** `PluginProcessor.hpp:98`, `PluginProcessor.cpp:87,225`,
`eq/eq_core/include/eq_core/EqModel.hpp`.
Audio, GUI i workery współdzielą zwykłe pola oraz kontenery bez pełnego protokołu
synchronizacji. Dotyczy to bypassu, statusu, czasu capture, widm, listy referencji
i rejestrów callbacków. Atomiki w dwóch klasach nie zabezpieczają całego przepływu.

- [ ] Spisać właściciela i dozwolony wątek zapisu każdego rodzaju stanu.
- [ ] Rozdzielić stan hosta/projektu, DSP i prezentacji statusu.
- [ ] Audio ma korzystać z atomików lub spójnego snapshotu, bez locków i wywołań GUI.
- [ ] Zabezpieczyć publikację wyniku analizy i przekazanie capture do workera.
- [ ] Sprawdzić także protokół `pendingGains_`/`gainsDirty_`: publikacja nie może
      zgubić ostatniej zmiany ani mieszać niezamierzenie generacji gainów.

**Odbiór:** równoległe capture/analyze/clear/reopen/zmiany parametrów są bezpieczne;
ostatnie ustawienie trafia do DSP. Uruchomić testy współbieżności i TSAN na
obsługiwanej platformie; wynik bez NaN/Inf nie jest dowodem braku data race.

### R07 — P2: krótkie, puste i ciche materiały do analizy

**Źródło:** `eq/spectrum_analyzer/src/SpectrumAnalyzer.cpp:30,57,59`.
Materiał krótszy niż FFT=65536 nie tworzy żadnej ramki, lecz zwracane widmo
zawiera zera dB i jest traktowane jako ważne. Przy 44,1 kHz próg to około 1,49 s.

- [x] Wybrać jawną politykę: minimalny czas z komunikatem albo analiza krótkiego
      materiału z odpowiednim oknem/zero-paddingiem i określoną rozdzielczością.
- [x] Odróżniać ciszę, brak danych, błąd odczytu i poprawne widmo.
- [x] Nie generować gotowej korekcji z nieważnych lub niewystarczających danych.
- [x] Określić zachowanie dla końcówki nagrania krótszej od kolejnego okna FFT.

**Odbiór:** puste dane i cisza nie tworzą pozornego matchu; jednosekundowa
sinusoida daje poprawną analizę albo czytelny stan niewystarczającego capture.
Przetestować długości 0,1,N−1,N,N+1 i różne sample rates.

### R08 — P2: skuteczność najniższych pasm przy małym IR

**Źródło:** `eq/fft_eq/src/FftEq.cpp:86`.
Przy IR=512 FFT ma 1024 punkty, czyli około 43 Hz/bin przy 44,1 kHz.
Suwak 20 Hz nie zmienia żadnego bina odpowiedzi i nie wpływa na audio.

- [ ] Ustalić wymagania dokładności wszystkich 31 pasm dla trybów jakości.
- [ ] Dobrać konstrukcję filtra i dostępne tryby do tych wymagań.
- [ ] Jeśli tryb świadomie ogranicza pasma, komunikować to w GUI; nie pokazywać
      pełnej skuteczności korekcji, której DSP nie wykonuje.

**Odbiór:** pomiar każdej częstotliwości środkowej dla 512/1024/2048/4096/8192
i 44,1/48/96 kHz. Ustalić tolerancje charakterystyki przed implementacją;
żaden dostępny suwak nie może bez informacji pozostawać całkowicie nieskuteczny.

### R09 — P2: kompletny i wersjonowany zapis stanu

**Źródło:** `plugin/MatchGEQ/PluginProcessor.cpp:113,127`.
IR nie jest serializowany; próba odtworzyła 512 jako 4096. Nie wracają również
referencje, widma i ostatni match. Brakuje wersji schematu.

- [x] Zapisywać wszystkie ustawienia wpływające na brzmienie i latencję, w tym IR.
- [x] Dodać wersję schematu oraz odczyt dotychczasowego XML bez wersji.
- [x] Ustalić politykę recall referencji, widm i sugestii: preferowane zachowanie
      pozwala wrócić do pracy bez obowiązkowej ponownej analizy plików.
- [x] Rozróżnić pełny stan projektu, preset i ustawienia wyłącznie prezentacyjne.
- [x] Odtwarzanie nie może zależeć od istnienia GUI; brak referencji na dysku
      nie może uniemożliwiać odtworzenia zapisanej korekcji.

**Odbiór:** save/load przy różnych kolejnościach względem `prepareToPlay`
zachowuje parametry, rzeczywistą latencję i wynik audio. Test legacy XML,
brakujących plików, niepoprawnych danych oraz recall bez otwierania edytora.

### R10 — P2: unieważnianie matchu i poprawne Clear

**Źródło:** `plugin/MatchGEQ/PluginProcessor.cpp:146,183,282,292`.
Clear nie usuwa `capturedSpectrum_` ani ostatniej korekcji. Dodanie referencji
nie unieważnia wcześniej policzonego widma. Apply bezwarunkowo stosuje wynik.

- [x] Powiązać ważność analizy i sugestii z konkretnymi danymi oraz konfiguracją.
- [x] Clear usuwa capture/widmo/sugestię i unieważnia zadania dla starych danych.
- [x] Dodanie, usunięcie i wyczyszczenie referencji aktualizuje ważność matchu,
      status oraz wykres; wynik workerów nie może przywrócić starego stanu.
- [x] Apply jest możliwe wyłącznie dla aktualnego, poprawnego wyniku; ograniczenie
      ma obowiązywać w kontrolerze, a nie tylko przez disabled button.
- [x] Rozdzielić sugestię od już zastosowanych gainów: Clear nie powinno
      przypadkowo resetować brzmienia; do tego istnieje Reset EQ.
- [x] Ustalić wpływ zmiany limitu 6/12 dB na sugestię i obecne gainy.

**Odbiór:** capture -> Clear -> analiza referencji nie korzysta ze starego targetu;
match -> zmiana listy referencji nie pozwala zastosować starej sugestii.
Sprawdzić również Clear podczas analizy i ponowny LEARN.

### R11 — P2: parametry i automatyzacja hosta

**Źródło:** `plugin/MatchGEQ/PluginProcessor.cpp:21`.
Host widzi tylko Output Gain; 31 pasm, Strength, zakres i bypass są prywatnym
stanem modelu. Nie można ich automatyzować w standardowy sposób z DAW.

- [x] Przed implementacją zatwierdzić stabilne ID, zakresy i jednostki parametrów.
- [x] Zapewnić jedną jednostkę prawdy; APVTS lub równoważny mechanizm oraz
      attachments/adapter modelu bez dublowania niesynchronizowanego stanu.
- [x] Rozdzielić automatyzowalne parametry od trybu jakości/IR, którego zmiana
      rekonfiguruje DSP i latencję; określić bezpieczny moment takiej zmiany.
- [x] Obsłużyć gesty automatyzacji i płynne zmiany gainów, także Output Gain.

**Odbiór:** host enumeruje uzgodniony zestaw parametrów; automatyzacja działa
bez GUI i w renderze offline; defaulty, ID, zakresy i migracja są testowane.

### R12 — P2: jawne layouty kanałów

**Źródło:** `PluginProcessor.hpp` — brak override `isBusesLayoutSupported`;
`eq/fft_eq/include/fft_eq/FftEq.hpp:19` — maksymalnie dwa kanały.
Rzeczywisty procesor akceptuje konfigurację 5.1.

- [ ] Uzgodnić zakres: rekomendowane mono i stereo z równą liczbą kanałów wejścia
      i wyjścia; inne layouty odrzucać, dopóki nie mają pełnej implementacji.
- [ ] Dodać walidację layoutu i poprawne czyszczenie kanałów wyjściowych bez wejścia.
- [ ] Sprawdzić prepare/release/reset oraz rekonfigurację kanałów przez hosta.

**Odbiór:** mono/stereo przetwarzane poprawnie; 5.1, puste i niesymetryczne
konfiguracje odrzucone zgodnie z uzgodnionym kontraktem, bez nieprawidłowych odczytów.

### R13 — P2: odpinanie callbacków GUI

**Źródło:** `eq/eq_core/src/EqModel.cpp:130` oraz
`plugin/MatchGEQ/PluginProcessor.hpp:79`.
Rejestry pozwalają dodawać callbacki, ale ich nie usuwają. SafePointer chroni
część odwołań do zniszczonych komponentów, lecz martwe subskrypcje nadal
zajmują pamięć i kolejkują pracę przy zmianach stanu.

- [x] Dodać odpinanie subskrypcji z jawnym lifetime, preferowane RAII.
- [x] Wpiąć ten mechanizm w EqModel, MatchingStatus i wszystkich odbiorców GUI.
- [x] Zdefiniować wątki rejestracji, odpinania i wywoływania callbacków.

**Odbiór:** po 100 otwarciach/zamknięciach edytora liczba subskrypcji wraca
do poziomu bazowego procesora; zmiany modelu nie kolejkują pracy dla zamkniętych GUI.

### R14 — P2: jedna lista referencji i limit pięciu plików

**Źródło:** `eq/gui/src/panels/MatchDrawer.cpp:395` oraz
`plugin/MatchGEQ/PluginProcessor.cpp:146`.
Procesor odrzuca pliki ponad limit, lecz GUI bezwarunkowo dodaje ich nazwy.
Po dalszych operacjach lista i indeksy usuwania mogą rozjechać się z danymi analizy.

- [x] GUI ma prezentować listę zaakceptowaną przez procesor, bez niezależnej
      optymistycznej kopii niespójnej z wynikiem operacji.
- [x] Obsłużyć przekroczenie limitu i wynik dodawania plików.
- [x] Po zmianie listy unieważniać analizę zgodnie z R10.

**Odbiór:** drop 6+ plików, usunięcie jednego, ponowne dodanie i ponowne otwarcie
GUI zawsze pokazują dokładnie pliki używane do analizy, w tej samej kolejności.

## 4. Kolejność realizacji

Każdy etap kończy się przeglądem diffu, kompilacją i odpowiednimi testami.
Nie odkładać testów regresji do ostatniego etapu i nie tworzyć dodatkowych
bibliotek/abstrakcji, dopóki ich potrzeba nie wynika z konkretnej naprawy.

| Etap | Zakres | Warunek zakończenia |
|---|---|---|
| 1. Stabilność pamięci i lifetime | R01, R02, R03, R06; podstawowa walidacja R12 | Brak niezabezpieczonych zadań, zapisów poza bufor i nadpisywania kolejki; jawny podział stanu między wątkami. |
| 2. Poprawność audio | R04, R05, R08 | Filtracja niezależna od pozycji w bloku, prawidłowa charakterystyka uzgodnionych pasm i stabilna latencja bypassu. |
| 3. Poprawność workflow matchingu | R07, R10, R14 | Ważność danych i wyników jest kontrolowana; krótkie/puste materiały i zmiany referencji nie generują fałszywego matchu. |
| 4. Kontrakt hosta i recall | R11, R09 | Zatwierdzone parametry, automatyzacja i wersjonowany zapis odtwarzają brzmienie bez udziału GUI. |
| 5. Lifecycle GUI i walidacja końcowa | R13, pełne R12, scenariusze hostowe | Reopen jest stabilny, layouty jednoznaczne, testy hostowe i odsłuch zakończone. |

R09 i R11 wymagają wspólnego projektu danych przed implementacją, aby nie
tworzyć dwóch różnych modeli parametrów i formatu stanu. R08 zależy od wyboru
metody filtracji w R04. R10 korzysta z identyfikacji generacji z R01.

## 5. Strategia testów i kryterium gotowości

Istniejące testy pozostają bazą, ale wymagają uzupełnienia. Test
`ArbitraryBufferSizes` porównuje tylko 512/1024/2048 przy domyślnym IR=4096.
Testy określane jako integracyjne odtwarzają fragmenty setupu zamiast uruchamiać
rzeczywisty `PluginProcessor`. Progi wykrywania klików nie wykrywają wszystkich
błędów filtrowania, a brak NaN/Inf nie dowodzi poprawnej synchronizacji.

- [ ] Utrwalić istotne próby diagnostyczne jako testy regresji w repozytorium.
- [ ] Dodać harness rzeczywistego procesora: prepare/process/state/bypass/layout.
- [ ] Macierz DSP: IR 512–8192, SR 44,1/48/96 kHz, mono/stereo, bloki 0/1,
      niepodzielne, zmienne oraz znacznie większe od deklaracji prepare.
- [ ] Niezależny wzorzec konwolucji liniowej i pomiary charakterystyki amplitudowej.
- [ ] Match na identycznym materiale, różnicy samego poziomu, znanej korekcji,
      ciszy, krótkim materiale oraz zróżnicowanych nagraniach muzycznych.
- [ ] Stress lifetime/status: analyze/clear/relearn/remove/reopen/destroy,
      także wiele instancji i zmiana sample rate.
- [ ] Round-trip i legacy state, parametry hosta i automatyzacja bez edytora.
- [ ] ASan/TSAN na dostępnych platformach; nie mylić samej konfiguracji flag
      sanitizatorów z faktycznym wykonaniem testów.
- [ ] Pomiary czasu callbacku przy zmianach gainów/IR i wielu instancjach.
- [ ] Sprawdzić raportowanie ogona filtra (`getTailLengthSeconds` obecnie 0)
      i zachowanie końca renderu; ustalić poprawny kontrakt po zmianie DSP.
- [ ] Manualnie w DAW: playback, PDC w torach równoległych, bypass, automatyzacja,
      offline render, save/load, buffer size, reopen GUI, usunięcie podczas analizy.
- [ ] Odsłuch z wyrównaniem poziomu i czasu: transienty, bas, skrajne korekcje,
      płynność zmian i materiał stereo o różnej korelacji kanałów.

Uruchamiać przede wszystkim odpowiednie targety jednostkowe oraz
`ninja MatchGEQ_VST3`; przy naprawach integracyjnych i końcowym odbiorze także
pełne `ctest --output-on-failure`. AU i pozostałe systemy wymagają osobnej
weryfikacji na właściwych platformach.

**Projekt można uznać za gotowy do niezawodnej pracy dopiero po zamknięciu
R01–R14, spełnieniu uzgodnionych tolerancji DSP, odtworzeniu stanu bez zmiany
brzmienia oraz zakończeniu testów hostowych i odsłuchu.** Każde odstępstwo
od docelowej funkcjonalności musi być jawną decyzją produktową, a nie
nieujawnionym ograniczeniem DSP lub GUI.

## 6. Dokumentacja do aktualizacji po naprawach

- [ ] Uaktualnić `docs/architecture.html` do rzeczywistego toru i modelu wątków.
- [ ] Opisać znaczenie IR/trybu jakości, latencję, zakres obsługiwanych pasm,
      długość LEARN, mono/stereo oraz politykę recall.
- [ ] Rozstrzygnąć przyszłą rolę `ir_engine` i `convolver` po wyborze metody DSP;
      nie usuwać ich w ramach przypadkowych porządków obok napraw.
- [ ] Opisać weighting zgodnie z implementacją: obecne proste tłumienie skrajów
      pasma nie jest pełnym modelem krzywych jednakowej głośności Fletchera–Munsona.
- [ ] Zachować wyniki regresji, środowisko pomiaru i status każdego zadania.

Podstawy kontraktów użytych podczas audytu:
[JUCE AudioProcessor](https://docs.juce.com/master/classjuce_1_1AudioProcessor.html),
[Julius O. Smith — warunki overlap-add](https://www.dsprelated.com/freebooks/sasp/Summary_Overlap_Add_FFT_Processing.html).
Projekt używa JUCE 8.0.12; przy implementacji należy weryfikować zachowanie
również w lokalnych źródłach tej wersji.

---

# Aneks historyczny — plan architektury z 2026-05-17

Poniższa treść została zachowana z poprzedniej wersji dokumentu. Stanowi
materiał referencyjny, nie osobny obowiązujący backlog. Aktualne zadania,
dowody i kolejność realizacji są opisane powyżej.

Data audytu: 2026-05-17

Zakres: analiza naruszen zasad architektury VST/JUCE z dokumentu
`internal VST/JUCE architecture notes` w aktualnym kodzie
projektu `graphic-eq`.

Ten dokument jest planem naprawczym, nie opisem wykonanych zmian.

## Streszczenie

Architektura projektu ma dobry kierunek: DSP jest w osobnych bibliotekach
(`fft_eq`, `audio_capture`, `spectrum_analyzer`, `matching_engine`), GUI nie jest
zaleznoscia DSP, a duza analiza plikow jest przeniesiona poza `processBlock`.

Nie jest jednak w 100% zgodna z zasadami bezpiecznej architektury VST. Najwieksze
ryzyka dotycza:

1. obslugi zmiennego rozmiaru bloku w `processBlock`,
2. bypassu przy pluginie z latencja,
3. watkow detached trzymajacych `this`,
4. wspoldzielonego stanu bez jawnej synchronizacji,
5. braku host parameters dla wiekszosci wartosci brzmieniowych,
6. niepelnego i niewersjonowanego stanu projektu,
7. callbackow GUI bez odpinania,
8. braku jawnej polityki layoutow kanalow.

## Docelowa architektura VST dla tego projektu

Zasada nadrzedna: plugin jest komponentem realtime zarzadzanym przez hosta, a nie
samodzielna aplikacja desktopowa. Host moze przetwarzac audio bez GUI, niszczyc i
tworzyc GUI wiele razy, renderowac offline, zmieniac block size, sample rate,
layout kanalow, automatyzowac parametry i niszczyc instancje w momencie, ktory nie
pasuje do zalozen kodu.

Docelowy przeplyw:

```text
Host / DAW
  -> PluginProcessor
       -> Host Parameters / Project State / GUI State
       -> ParameterSnapshot
       -> DSP Engine
       -> Metering / Analysis Transport
  -> PluginEditor
       -> widgets
       -> attachments / commands
       -> visualisation only
```

Poprawne kierunki zaleznosci:

```text
GUI -> parameters/commands -> processor state -> DSP
DSP -> atomics/FIFO/snapshots -> GUI
```

Kierunki niedopuszczalne:

```text
GUI -> DSP directly
DSP -> GUI directly
audio thread -> locks / allocation / I/O / GUI calls
```

W praktyce dla MatchGEQ oznacza to:

- `PluginProcessor` jest wlascicielem stanu instancji i adapterem hosta.
- GUI moze trzymac tylko stan efemeryczny, np. hover albo animacje.
- Wszystko, co ma wplyw na brzmienie, recall projektu, latency albo workflow
  uzytkownika, musi byc w stanie procesora lub w host parameters.
- DSP dostaje jawny snapshot albo wartosci atomowe, nie czyta GUI.
- `processBlock` nie moze zakladac stalego block size ani konkretnej liczby
  kanalow.
- Plugin z latencja musi utrzymywac spojne PDC rowniez przy bypassie.
- Background jobs musza miec jawny lifetime, anulowanie i bezpieczne przekazanie
  wynikow do message thread/procesora.
- Stan projektu musi miec wersje schematu i migracje.

## 1. Capture buffer zaklada staly block size

Priorytet: P1 - mozliwy out-of-bounds w audio callbacku.

### Skad problem wynika

W `prepareToPlay` bufor pomocniczy jest resize'owany do `samplesPerBlock`:

- `plugin/MatchGEQ/PluginProcessor.cpp:50`

W `processBlock` kod uzywa aktualnego `buffer.getNumSamples()` i zapisuje
`monoMixBuffer_[i]` do tego rozmiaru:

- `plugin/MatchGEQ/PluginProcessor.cpp:74`
- `plugin/MatchGEQ/PluginProcessor.cpp:80`
- `plugin/MatchGEQ/PluginProcessor.cpp:84`

Host nie gwarantuje, ze kazdy blok bedzie mniejszy lub rowny wartosci przekazanej
do `prepareToPlay`. Rozmiar bloku moze byc mniejszy, wiekszy albo zerowy,
szczegolnie przy offline renderze, loop points, zmianie bufora lub nietypowym
schedulingu hosta.

### Dlaczego to problem

To narusza zasady:

- `prepareToPlay` przygotowuje zasoby, `processBlock` ich uzywa.
- Nie zakladaj stalego rozmiaru bloku.
- Audio thread jest swiety: brak niekontrolowanych operacji i brak ryzyka
  niezdefiniowanego zachowania.

### Co moze powodowac

- zapis poza koncem `monoMixBuffer_`,
- crash hosta,
- losowe uszkodzenie pamieci,
- bledy wystepujace tylko w konkretnym DAW albo tylko przy offline renderze,
- trzaski lub niepoprawny capture.

### Docelowe rozwiazanie

`processBlock` musi byc odporny na aktualny rozmiar bloku.

Minimalna naprawa:

- w `prepareToPlay` zaalokowac bufor na deklarowany rozmiar,
- w `processBlock` przed zapisem sprawdzic `numSamples`,
- jesli `numSamples > monoMixBuffer_.size()`, zastosowac bezpieczna strategie:
  albo powiekszyc bufor poza audio thread przy kolejnej rekonfiguracji, albo
  uzyc stalego scratch buffera z zapasem, albo ominac `monoMixBuffer_` i pozwolic
  `AudioCapture` przyjac dwa kanaly/mono mix bez zewnetrznego bufora.

Preferowana architektura:

- przeniesc miksowanie capture do `audio_capture` jako metoda:

```cpp
void AudioCapture::writeMonoFromInterleavedOrStereo(const juce::AudioBuffer<float>& buffer);
```

albo:

```cpp
void AudioCapture::writeSamples(std::span<const float> monoSamples);
```

- zapewnic, ze `AudioCapture` nigdy nie wymaga scratch buffera o host block size,
- dodac test z blokiem wiekszym niz `samplesPerBlock` z `prepareToPlay`.

### Kroki naprawy

1. Dodac test reprodukujacy: `prepareToPlay(..., 64)`, potem `processBlock` z
   buforem 128/256 sampli podczas capture.
2. Zmienic capture path tak, aby nie indeksowal `monoMixBuffer_` poza rozmiarem.
3. Dodac obsluge `numSamples == 0`.
4. Uruchomic test jednostkowy/cel pluginu.

### Weryfikacja

- Test jednostkowy nie crashuje i sprawdza poprawny captured duration.
- `ninja MatchGEQ`
- odpowiedni test audio capture/plugin harness, jezeli zostanie dodany.

## 2. Bypass omija tor z latencja

Priorytet: P1 - niespojna latencja, popsute PDC i A/B.

### Skad problem wynika

Plugin raportuje latencje FFT:

- `plugin/MatchGEQ/PluginProcessor.cpp:51`
- `eq/fft_eq/include/fft_eq/FftEq.hpp:21`

Ale przy bypassie omija `fftEq_.process(buffer)`:

- `plugin/MatchGEQ/PluginProcessor.cpp:91`

To oznacza, ze stan aktywny ma opoznienie `fftEq_.latencySamples()`, a bypass
puszcza sygnal bez tej samej zwloki.

### Dlaczego to problem

Bypass jest czescia architektury audio, nie tylko przyciskiem w GUI. Jezeli plugin
wprowadza latencje, host kompensuje ja przez PDC na podstawie `setLatencySamples`.
Jesli bypass fizycznie omija opozniony tor, host nadal mysli, ze plugin ma
latencje, ale sygnal jest juz w innym miejscu czasowym.

To narusza zasady:

- Bypass jest czescia architektury audio.
- Latencja musi byc jawnie raportowana.
- Dry/wet/bypass wymaga kompensacji opoznienia.

### Co moze powodowac

- przesuniecie fazy przy bypassie,
- comb filtering w torach rownoleglych,
- nieuczciwe A/B,
- klik lub skok przy przelaczaniu,
- inny timing w renderze offline i playbacku,
- wrazenie, ze EQ zmienia transienty inaczej niz powinien.

### Docelowe rozwiazanie

Bypass musi utrzymywac ta sama latencje co tor aktywny albo jawnie zglosic zmiane
latencji w sposob obslugiwany przez hosta. Druga opcja jest ryzykowna przy
automatyzacji bypassu, wiec preferowana jest stala latencja.

Opcje:

1. **Bypass przez neutralny DSP path**  
   Zawsze przepuszczac sygnal przez `fftEq_.process(buffer)`, ale dla bypassu
   ustawic filtr na 0 dB i ewentualnie ominac zmiany gainow. Latencja pozostaje
   stala.

2. **Dedicated latency delay line**  
   Przy bypassie przetwarzac sygnal przez delay line o dlugosci
   `fftEq_.latencySamples()`. To jest czytelne, ale wymaga dodatkowego modulu,
   prepare/reset i testow.

3. **Crossfade active/bypass**  
   Dla unikniecia klikow bypass powinien miec krotki crossfade lub smoothing
   wartosci efektywnej, niezaleznie od tego, czy bypass jest parametrem hosta czy
   stanem wewnetrznym.

Preferowana sciezka dla MatchGEQ:

- dodac `BypassProcessor` lub `LatencyCompensatedBypass` w warstwie audio,
- docelowo zrobic bypass host parameter,
- zachowac stala raportowana latencje niezaleznie od bypassu,
- testowac impuls: aktywny flat EQ i bypass maja ten sam sample offset.

### Kroki naprawy

1. Dodac test impulsowy porownujacy offset dla flat EQ active vs bypass.
2. Wybrac strategie: neutralny `fftEq_` albo osobny delay line.
3. Dodac smoothing/crossfade bypassu.
4. Upewnic sie, ze `setLatencySamples` nie zmienia sie przy klikaniu bypass.
5. Zweryfikowac A/B i offline render.

### Weryfikacja

- Test impulsowy: bypass i active flat maja identyczna latencje.
- Brak klikow przy automatyzowanym bypassie.
- `ninja fft_eq_ut`
- `ninja MatchGEQ`

## 3. Detached threads przechwytuja `this`

Priorytet: P1 - mozliwy use-after-free i data race.

### Skad problem wynika

`analyzeCapture()` i `analyzeReferences()` tworza watki:

- `plugin/MatchGEQ/PluginProcessor.cpp:194`
- `plugin/MatchGEQ/PluginProcessor.cpp:221`

Oba watki przechwytuja `[this]` i koncza sie `.detach()`:

- `plugin/MatchGEQ/PluginProcessor.cpp:214`
- `plugin/MatchGEQ/PluginProcessor.cpp:279`

Watki mutuja pola procesora:

- `capturedSpectrum_`,
- `refSpectrum_`,
- `lastCorrection_`,
- `matchingStatus_`.

### Dlaczego to problem

Host moze zniszczyc `AudioProcessor`, gdy detached thread nadal dziala. Watek
wtedy ma wiszacy wskaznik do procesora. Dodatkowo kilka analiz moze pracowac
rownolegle i nadpisywac te same pola bez synchronizacji.

To narusza zasady:

- Obsluga bledow nie moze niszczyc hosta.
- Plugin musi dzialac przy wielokrotnym tworzeniu/niszczeniu GUI i instancji.
- Loading/analysis poza audio thread jest poprawne, ale wymaga strategii
  lifetime i bezpiecznej podmiany wynikow.

### Co moze powodowac

- crash przy zamknieciu projektu podczas analizy,
- crash przy usunieciu instancji pluginu,
- losowe wyniki matchingu, gdy uzytkownik odpali analize kilka razy,
- callback GUI po zniszczeniu edytora,
- uszkodzenie pamieci i trudne do reprodukcji bledy host-specific.

### Docelowe rozwiazanie

Zastapic detached threads zarzadzanym systemem jobow.

Opcje:

1. `juce::ThreadPoolJob` / `juce::ThreadPool` w procesorze.
2. Wlasny `AnalysisWorker` z `std::jthread`, `stop_token` i join w destruktorze.
3. Kolejka request/result: worker liczy na kopiach danych, wynik trafia do
   procesora przez message thread lub lock-free/locked handoff poza audio thread.

Preferowana architektura:

```text
PluginProcessor
  owns AnalysisService
    request: immutable copy of files/audio/config
    worker: std::jthread / ThreadPool
    result: AnalysisResult
  applies result on message thread or controlled non-audio thread
```

Zasady:

- worker nie przechwytuje surowego `this`,
- request zawiera kopie danych potrzebnych do analizy,
- destruktor procesora zatrzymuje/joinuje worker,
- kazdy request ma `generationId`, aby stary wynik nie nadpisal nowszego,
- status `Analyzing/Ready/Error` aktualizowany jest w jednym, kontrolowanym
  miejscu.

### Kroki naprawy

1. Dodac typy `AnalysisRequest`, `AnalysisResult`, `AnalysisService`.
2. Przeniesc kod z lambd detached do `AnalysisService`.
3. W procesorze trzymac tylko aktywny job/generation id.
4. W destruktorze anulowac i joinowac job.
5. Wynik stosowac przez `juce::MessageManager::callAsync` albo dedykowany
   handoff, ale z kontrola lifetime.
6. Dodac test/manualny scenariusz: start analysis -> destroy processor.

### Weryfikacja

- Brak detached threads w `PluginProcessor`.
- Destruktor czeka na zakonczenie lub anuluje job.
- Start kilku analiz z rzedu nie aplikuje starych wynikow.
- `ninja MatchGEQ`

## 4. Wspoldzielony stan bez thread-safety

Priorytet: P1/P2 - data race miedzy audio, GUI i worker threads.

### Skad problem wynika

`processBlock` czyta i zapisuje stan, ktory moze byc mutowany z GUI lub workerow:

- `matchingStatus_.setCapturedDuration(...)` w audio callbacku:
  `plugin/MatchGEQ/PluginProcessor.cpp:87`
- `eqModel_.isBypassed()` w audio callbacku:
  `plugin/MatchGEQ/PluginProcessor.cpp:91`
- `EqModel` przechowuje zwykle `float`, `bool` i `std::vector` callbackow:
  `eq/eq_core/include/eq_core/EqModel.hpp:43`
- `MatchingStatus` przechowuje stan, wektory i callbacki:
  `plugin/MatchGEQ/PluginProcessor.hpp:65`

GUI i worker threads rowniez czytaja/mutuja te same obiekty.

### Dlaczego to problem

C++ data race to undefined behavior. Nawet jesli w praktyce "dziala", host i
optymalizator nie daja gwarancji. Audio thread ma dodatkowy wymog: nie powinien
brac lockow ani wykonywac operacji, ktore moga blokowac message thread.

To narusza zasady:

- Audio thread jest swiety.
- Kazdy parametr musi miec jedna jednostke prawdy.
- DSP powinno dostawac snapshot parametrow.
- DSP -> GUI przez atomics/FIFO/snapshots, nie przez wspolne mutowalne obiekty.

### Co moze powodowac

- losowe crashe,
- GUI pokazuje inny stan niz DSP,
- status capture przeskakuje lub nie odswieza sie,
- trudne do reprodukcji bledy tylko w release,
- ryzyko priority inversion, jesli pozniej zostanie dodany lock w zlym miejscu.

### Docelowe rozwiazanie

Rozdzielic stan na trzy kategorie:

1. **Host/project state**  
   Parametry i wartosci zapisywane w projekcie. Mutowane poza audio thread,
   czytane przez snapshot/atomics.

2. **Realtime DSP state**  
   Tylko dane potrzebne audio callbackowi. Czytane bez lockow, najlepiej przez
   atomics albo gotowy snapshot publikowany atomowo.

3. **GUI/status state**  
   Dane do widoku, aktualizowane przez message thread albo przez bezpieczny
   transport z audio/worker thread.

Przyklad:

```cpp
struct ParameterSnapshot
{
    std::array<float, eq_core::kNumBands> bandGainsDb;
    float strength;
    float freqLowBand;
    float freqHighBand;
    bool bypassed;
    float outputGainDb;
};
```

Audio thread uzywa `ParameterSnapshot` albo atomikow. GUI nie dotyka bezposrednio
stanu audio. Worker nie mutuje procesora bez kontrolowanego handoffu.

### Kroki naprawy

1. Zidentyfikowac, ktore pola `EqModel` sa host/project state, a ktore GUI-only.
2. Dodac `ParameterSnapshot` i centralny punkt publikacji snapshotu.
3. Usunac czytanie zwyklych `float/bool` z audio callbacku, jesli moga byc
   mutowane z innych watkow.
4. Zmienic captured duration na atomic albo metering/status transport, np.
   `std::atomic<float> capturedDurationSeconds`.
5. Uporzadkowac `MatchingStatus`: aktualizacja na message thread albo chroniona
   poza audio callbackiem.
6. Dodac testy thread-safety tam, gdzie to realne, plus TSAN na platformach, gdzie
   bedzie dostepny.

### Weryfikacja

- `processBlock` czyta tylko atomics/snapshoty/realtime-safe obiekty.
- Brak mutacji `std::vector`/callback list z audio thread.
- GUI aktualizuje sie z message thread.
- `ninja eq_core_ut`
- `ninja fft_eq_ut`

## 5. Wartosci brzmieniowe nie sa host parameters

Priorytet: P2 - automatyzacja i publiczne API pluginu sa niepelne.

### Skad problem wynika

Aktualnie tylko `outputGain` jest parametrem hosta:

- `plugin/MatchGEQ/PluginProcessor.cpp:21`

Pozostale wartosci brzmieniowe sa ustawiane przez GUI na `EqModel`:

- band gains: `eq/gui/src/panels/EqPanel.cpp:20`
- strength: `eq/gui/src/MatchGEQEditor.cpp:53`
- freq range: `eq/gui/src/MatchGEQEditor.cpp:56`
- bypass: `eq/gui/src/panels/ControlBar.cpp:36`
- IR size: `plugin/MatchGEQ/PluginEditorWrapper.cpp:11`

### Dlaczego to problem

Host automatyzuje parametry, nie slidery i nie prywatny model GUI. Jezeli band
gain, strength, range, bypass albo IR size maja wplyw na brzmienie i maja dzialac
bez GUI, powinny byc parametrami hosta albo jednoznacznie wynikac ze stanu
projektu, ktory procesor stosuje bez udzialu GUI.

To narusza zasady:

- Parametry hosta sa publicznym API plugina.
- Automatyzacja hosta musi dzialac bez GUI.
- Kazdy parametr musi miec jedna jednostke prawdy.

### Co moze powodowac

- host nie moze automatyzowac 31 bandow EQ,
- MIDI learn/control surface nie widzi parametrow,
- offline render z automatyzacja nie odtworzy ruchow GUI,
- stan GUI i DSP moze sie rozjechac,
- pozniejsze dodanie parametrow moze zlamac kompatybilnosc, jesli ID nie beda
  zaprojektowane teraz.

### Docelowe rozwiazanie

Przejsc na jawny layout parametrow, najlepiej `AudioProcessorValueTreeState`
albo spojny zestaw `AudioProcessorParameter` z centralnymi ID.

Proponowana struktura:

```text
eq/parameters/
  ParameterIds.hpp
  ParameterLayout.hpp/.cpp
  ParameterSnapshot.hpp
  ParameterMapping.hpp/.cpp
```

Parametry do decyzji:

- `band00GainDb` ... `band30GainDb`,
- `strength`,
- `freqLowBand`,
- `freqHighBand`,
- `bypass`,
- `outputGainDb`,
- `irSize` albo `quality/latencyMode`.

Wazna decyzja architektoniczna: `irSize` zmienia latencje i realokuje FFT, wiec
nie powinien byc zwyklym szybko automatyzowanym parametrem audio-rate. Moze byc:

- parametrem hosta z ograniczeniem zmiany poza audio callbackiem,
- project state/quality mode z bezpieczna kolejka rekonfiguracji,
- albo GUI setting zapisany w projekcie, ale nie automatyzowalny.

### Kroki naprawy

1. Zamrozic nazwy i ID parametrow przed publicznym wydaniem.
2. Dodac `ParameterIds` i `ParameterLayout`.
3. Przeniesc `outputGain` do tej samej infrastruktury co reszte parametrow.
4. Zrobic `EqModel` widokiem/adapterem lub wyeliminowac duplikacje stanu:
   `APVTS/base state -> snapshot -> FftEq`.
5. GUI podlaczyc przez attachments/commands, nie przez prywatne kopie stanu.
6. Dodac test mappingu parametrow i defaultow.

### Weryfikacja

- Host widzi wszystkie docelowo automatyzowalne parametry.
- Zmiana parametru hosta bez GUI zmienia DSP.
- Zamkniecie GUI nie zmienia automatyzacji.
- Test: parameter defaults, ranges, IDs.
- `ninja MatchGEQ`

## 6. Stan projektu jest niepelny i bez wersjonowania

Priorytet: P2 - recall i migracje sa kruche.

### Skad problem wynika

`getStateInformation` zapisuje XML bez `stateVersion`:

- `plugin/MatchGEQ/PluginProcessor.cpp:113`

Zapisywane sa band gains, strength, freq range, bypass, outputGain i
`displayRangeDb`:

- `plugin/MatchGEQ/PluginProcessor.cpp:117`
- `plugin/MatchGEQ/PluginProcessor.cpp:123`

`setStateInformation` laduje te pola bez migracji:

- `plugin/MatchGEQ/PluginProcessor.cpp:127`

Nie jest zapisywany `irSize_`, mimo ze zmienia latencje i zachowanie DSP:

- `plugin/MatchGEQ/PluginProcessor.hpp:128`

Nie ma tez jawnej decyzji, czy `referenceFiles_`, `refSpectrum_`,
`capturedSpectrum_`, `lastCorrection_` sa czescia project state, preset state czy
stanem tymczasowym.

### Dlaczego to problem

Host traktuje stan pluginu jako czesc projektu. Projekt po otwarciu powinien
brzmiec i zachowywac sie tak samo. Bez wersji schematu kazda pozniejsza zmiana
formatu stanu bedzie zestawem przypadkowych `if`-ow albo zlamie stare projekty.

To narusza zasady:

- Stan zapisany w projekcie musi byc kompletny.
- Stan musi miec wersjonowanie i migracje.
- Preset nie jest tym samym co pelny stan instancji.
- Feature flags i tryby jakosci musza byc czescia stanu.

### Co moze powodowac

- projekt po otwarciu ma inny IR size/latencje,
- display range albo match settings nie wracaja zgodnie z oczekiwaniem,
- stare projekty przestaja ladowac sie poprawnie po dodaniu parametrow,
- brak kompatybilnosci presetow,
- trudne do naprawy regresje po publicznym wydaniu.

### Docelowe rozwiazanie

Wydzielic warstwe stanu:

```text
eq/state/
  PluginState.hpp/.cpp
  StateSerialization.hpp/.cpp
  StateMigration.hpp/.cpp
  PresetState.hpp/.cpp
  GuiState.hpp/.cpp
```

Minimalny schema:

```text
stateVersion = 1
parameters = host parameter values or APVTS state
quality.irSize = 4096
gui.displayRangeDb = 6/12
match.referenceFiles = policy-dependent
match.lastCorrection = policy-dependent
```

Decyzje wymagane:

- Czy reference file paths maja byc zapisane w projekcie? Jesli tak, trzeba
  obsluzyc brak pliku na innym komputerze.
- Czy ref/captured spectrum maja byc zapisane, aby projekt nie wymagal ponownej
  analizy?
- Czy display range jest GUI state czy czesc workflow matchingu?
- Czy IR size jest quality mode per project, per preset czy global preference?

### Kroki naprawy

1. Dodac `stateVersion = 1` do aktualnego XML lub przejsc na APVTS `ValueTree`.
2. Dodac `irSize`.
3. Spisac polityke dla reference/captured/match state.
4. Dodac `StateMigration` nawet jesli na razie ma tylko `v1 -> current`.
5. Dodac testy round-trip state: save -> load -> porownaj parametry i latency.
6. Dodac test ladowania starego stanu bez `stateVersion`.

### Weryfikacja

- Round-trip state odtwarza brzmienie i latencje.
- Stary stan bez wersji laduje sie jako legacy v0/v1.
- Brak plikow referencyjnych nie crashuje pluginu.
- `ninja MatchGEQ`

## 7. Callbacki GUI nie maja lifecycle management

Priorytet: P2 - wycieki callbackow i koszt po wielokrotnym otwieraniu GUI.

### Skad problem wynika

`EqModel` pozwala rejestrowac callbacki, ale nie ma metody usuwania subskrypcji:

- `eq/eq_core/include/eq_core/IEqModel.hpp:42`
- `eq/eq_core/include/eq_core/EqModel.hpp:49`

GUI rejestruje callbacki przy konstrukcji:

- `eq/gui/src/MatchGEQEditor.cpp:93`
- `eq/gui/src/panels/EqPanel.cpp:25`
- `eq/gui/src/panels/ControlBar.cpp:43`

`MatchingStatus::onStatusChanged` rowniez tylko dodaje callback:

- `plugin/MatchGEQ/PluginProcessor.hpp:79`

Kod uzywa `SafePointer`, wiec zmniejsza ryzyko wywolania zniszczonego komponentu,
ale callback nadal zostaje w wektorze.

### Dlaczego to problem

Host moze tworzyc i niszczyc edytor wiele razy dla jednej instancji procesora.
Kazde otwarcie GUI dodaje kolejne callbacki. Po kilkunastu otwarciach kazda
zmiana parametru moze iterowac po wielu martwych subskrypcjach.

To narusza zasady:

- GUI jest tymczasowym widokiem.
- GUI nie moze zostawiac trwalego smiecia w stanie procesora.
- Wielokrotne tworzenie GUI jest domyslnym scenariuszem hosta.

### Co moze powodowac

- rosnacy koszt zmian parametrow,
- coraz wiecej `callAsync`,
- trudne do debugowania opoznienia GUI,
- potencjalne wywolania callbackow w nieoczekiwanej kolejnosci,
- wycieki funkcji/lambd przechwytujacych stan.

### Docelowe rozwiazanie

Subskrypcja musi byc RAII.

Opcje:

1. `CallbackSubscription` zwracany z `register...`, ktory odpina sie w
   destruktorze.
2. Jawne `unregisterCallback(SubscriberId)` dla kazdego typu callbacku.
3. `juce::ListenerList` z `addListener/removeListener`, jesli pasuje do stylu.

Preferowana opcja:

```cpp
class CallbackSubscription
{
public:
    CallbackSubscription(CallbackRegistry& registry, SubscriberId id);
    ~CallbackSubscription();
    CallbackSubscription(CallbackSubscription&&) noexcept;
    CallbackSubscription& operator=(CallbackSubscription&&) noexcept;
};
```

GUI trzyma subskrypcje jako pola i automatycznie odpina je w destruktorze.

### Kroki naprawy

1. Dodac mechanizm unregister/RAII do `IEqModel`.
2. Analogicznie poprawic `IMatchingStatus`.
3. Zmienic GUI, aby trzymalo subscription handles.
4. Dodac test: create editor callbacks -> destroy -> callback count wraca do zera
   albo wywolanie modelu nie odpala martwych subskrypcji.

### Weryfikacja

- Wielokrotne otwieranie/zamykanie GUI nie zwieksza liczby aktywnych callbackow.
- Zmiana parametru po zamknieciu GUI nie kolejkuje martwych `callAsync`.
- `ninja eq_core_ut`
- `ninja MatchGEQ`

## 8. Layout kanalow nie jest jawnie kontrolowany

Priorytet: P2 - host compatibility i mono/stereo edge cases.

### Skad problem wynika

Procesor deklaruje stereo input/output:

- `plugin/MatchGEQ/PluginProcessor.cpp:17`

Nie znaleziono implementacji `isBusesLayoutSupported`. `FftEq` przetwarza
maksymalnie dwa kanaly:

- `eq/fft_eq/include/fft_eq/FftEq.hpp:18`

`processBlock` capture path obsluguje `>= 2` albo zaklada kanal 0:

- `plugin/MatchGEQ/PluginProcessor.cpp:75`
- `plugin/MatchGEQ/PluginProcessor.cpp:84`

### Dlaczego to problem

Host moze probowac mono, stereo, konfiguracji z roznymi liczba kanalow albo
format-specific layoutow. Plugin powinien jawnie powiedziec, co wspiera, i
wyczyscic nieuzywane kanaly wyjsciowe.

To narusza zasady:

- Nie zakladaj konkretnej liczby kanalow.
- Plugin powinien jawnie obslugiwac layouty, ktore deklaruje.

### Co moze powodowac

- plugin nie pojawia sie w czesci konfiguracji hosta,
- crash przy nietypowym layoutcie,
- smieci na dodatkowych kanalach wyjsciowych,
- brak jasnej decyzji, czy mono jest wspierane.

### Docelowe rozwiazanie

Zaimplementowac `isBusesLayoutSupported`.

Decyzja dla MatchGEQ:

- albo tylko stereo,
- albo mono i stereo.

Jesli wspieramy mono:

- `FftEq` juz obsluguje `min(numChannels, 2)`, ale trzeba przetestowac mono,
- capture path musi bezpiecznie obsluzyc 1 kanal,
- output cleanup musi czyscic kanaly wyjsciowe bez wejscia.

Jesli wspieramy tylko stereo:

- `isBusesLayoutSupported` powinno odrzucic mono/surround,
- dokumentacja pluginu powinna to jasno mowic.

### Kroki naprawy

1. Podjac decyzje: mono+stereo czy tylko stereo.
2. Dodac `isBusesLayoutSupported`.
3. W `processBlock` dodac defensive cleanup kanalow wyjsciowych.
4. Dodac test/harness dla mono i stereo.

### Weryfikacja

- Host akceptuje tylko zadeklarowane layouty.
- Mono/stereo zachowuja sie przewidywalnie.
- Brak odczytu z nieistniejacego kanalu.
- `ninja MatchGEQ`

## Proponowana kolejnosc prac

### Etap 1 - stabilnosc realtime i crash safety

1. Naprawic `monoMixBuffer_` i zmienny block size.
2. Naprawic bypass przy latencji.
3. Usunac detached threads i dodac zarzadzany analysis worker.
4. Uporzadkowac najgrozniejsze data races na sciezce audio/status.

Cel: plugin nie crashuje hosta i nie lamie PDC.

### Etap 2 - publiczne API i recall

1. Zaprojektowac `ParameterIds`.
2. Przeniesc wartosci brzmieniowe do host parameters/APVTS albo jednoznacznie
   udokumentowanego project state.
3. Dodac `ParameterSnapshot`.
4. Dodac wersjonowany `PluginState`.
5. Dodac round-trip tests.

Cel: automatyzacja, presety i projekty sa stabilne.

### Etap 3 - GUI lifecycle i host compatibility

1. Dodac RAII subscriptions.
2. Dodac `isBusesLayoutSupported`.
3. Sprawdzic reopen GUI, save/load, offline render, bypass automation.

Cel: zachowanie jest poprawne przy typowych i nietypowych zachowaniach hosta.

## Minimalny zestaw testow po naprawach

Automatyczne:

- block-size stress: bloki 0, 1, 64, 128, 4096, wieksze niz `prepareToPlay`,
- impulse latency active vs bypass,
- state round-trip z `irSize`, bypass, output gain, band gains, strength,
- legacy state load bez `stateVersion`,
- parameter mapping/defaults/ranges,
- multi-open GUI callback lifecycle,
- mono/stereo layout checks,
- analysis worker cancellation.

Manualne w hostach:

- otwieranie/zamykanie GUI podczas playbacku,
- start analizy i natychmiastowe usuniecie instancji,
- save/load projektu,
- offline render,
- automatyzacja output gain/bypass/band gain,
- zmiana buffer size,
- wiele instancji pluginu,
- mono/stereo track, zalezne od decyzji layoutowej.

## Kryterium zakonczenia

Architektura moze zostac uznana za zgodna z zasadami VST/JUCE dopiero gdy:

- `processBlock` nie zaklada stalego block size ani stalego layoutu kanalow,
- audio thread nie czyta/mutuje niesynchronizowanego stanu wspoldzielonego,
- bypass zachowuje stala, poprawnie raportowana latencje,
- worker threads maja jawny lifetime i anulowanie,
- parametry brzmieniowe maja stabilne ID albo jawnie udokumentowana polityke
  project state,
- stan projektu jest wersjonowany i kompletny,
- GUI moze byc tworzone i niszczone wielokrotnie bez pozostawiania subskrypcji,
- zmiany przechodza przez build i celowane testy.
