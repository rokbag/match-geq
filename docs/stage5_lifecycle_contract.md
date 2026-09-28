# Etap 5 — lifecycle GUI i odbiór końcowy

Aktualizacja zakresu 2026-09-28: użytkownik polecił „zostaw testy w daw
nie robmy tego”. Dalsza walidacja w DAW i związany z nią odsłuch są wyłączone
z bieżącego zadania. Zachowujemy wyniki kompilacji i testów automatycznych;
pominiętych prób nie oznaczamy jako zaliczonych. Poniżej pozostaje pierwotny
kontrakt jako opis docelowej walidacji produktu.

Data: 2026-09-09. Status: zatwierdzony przez użytkownika („zatwierdzam i nie pytaj więcej”).
Zakres pochodzi z etapu 5 i sekcji 5–6 aktualnego planu napraw.

## R13 — subskrypcje

- Rejestracja callbacków `IEqModel` i `IMatchingStatus` zwraca przenoszalny,
  niekopiowalny uchwyt `Subscription`. Jego zniszczenie lub `disconnect()`
  odpina callback. Uchwyt udostępnia ID potrzebne do istniejącego wykluczania
  nadawcy przy edycji pasma. Odbiorca musi zachować uchwyt.
- Migracja obejmuje EqModel, HostParameterModel, MatchingStatus, callbacki
  procesora, wszystkich odbiorców GUI i testy. Nowe nagłówki trafiają do
  istniejącej biblioteki eq_core, bez nowej zależności ani osobnej biblioteki.
- Model i prezentacja GUI: rejestracja, edycja oraz odpinanie na wątku
  komunikatów/kontrolnym. Automatyzacja hosta nadal zapisuje natywne parametry
  i nie wykonuje callbacków GUI na wątku audio.
- Status: publikacja może pochodzić z workera analizy. Odpinanie musi
  synchronizować się z trwającym callbackiem i uniemożliwiać rozpoczęcie
  kolejnych wywołań po powrocie z disconnect. Nie wykonujemy obcego callbacku
  pod mutexem stanu matchingu. Odpinanie własnej subskrypcji jest dozwolone.
- Callbacki statusu przekazują pracę GUI do kolejki komunikatów. Odpięcie
  blokuje nowe zadania; wcześniej wysłane zadania zachowują kontrolę lifetime
  komponentu. Uchwyt może bezpiecznie przeżyć wydawcę.
- Odbiór: 100 cykli otwarcia/zamknięcia edytora, powrót liczby subskrypcji
  do bazowych callbacków procesora, brak wywołań dla zamkniętych odbiorców,
  publikacja równoległa z odpinaniem, ASan i testy wielu instancji.

## R12 i ogon filtra

- Obsługiwane są dokładnie równe główne wejście/wyjście mono lub stereo.
  Brak dodatkowych busów/sidechainu. Puste, nierówne i surround są odrzucane.
- Testy obejmą zmianę mono/stereo, prepare/release, zmianę sample rate,
  bloki 0/1/niepodzielne/zmienne/większe niż prepare i brak przesłuchu kanałów.
- Hostowe `reset()` opróżnia historię DSP i dry delay, zachowując parametry,
  IR i dane matchingu. Poprzedni dźwięk nie może wrócić po resecie.
- Zamiast obecnego zera host otrzyma konserwatywny czas opróżnienia FIR:
  `(65536 - 1 + aktywny IR) / sampleRate` sekund. Obejmuje pozostałą odpowiedź
  filtra i opóźnienie buforowania; nie skraca się przy bypassie ani płaskim EQ.
  Przed pierwszym prepare używany będzie jawny nominalny sample rate 44100 Hz.
  Test impulsowy sprawdzi brak istotnego sygnału poza zgłoszonym ogonem.
- Zestaw 36 parametrów, ich ID, zakresy i schemat stanu z etapu 4 pozostają
  podstawą testów kompatybilności.

## Walidacja końcowa i dokumentacja

- Przegląd luk w macierzy testów z planu, regresje rzeczywistego procesora,
  matching identycznego materiału/różnicy poziomu/znanej korekcji, stress,
  pomiary czasu callbacku i dostępne sanitizatory.
- Kompilacja VST3 i Standalone, pełne CTest, testy dostępnego hosta: playback,
  PDC równoległych torów, bypass, automatyzacja, offline render, save/load,
  zmiana bufora, reopen i usunięcie instancji podczas analizy.
- Odsłuch materiałów po wyrównaniu czasu/poziomu: transienty, bas, skrajne
  korekcje, przejścia i stereo. Wymaga rzeczywistego odsłuchu i zapisania
  wyniku; same pomiary nie zamykają tej pozycji.
- Aktualizacja architecture.html oraz planu: rzeczywisty tor, wątki, IR/PDC,
  LEARN, mono/stereo, recall i rzeczywiste weighting. Biblioteki ir_engine
  i convolver pozostają oddzielnymi implementacjami testowymi poza torem
  pluginu; nie są usuwane w ramach tego etapu.
- Każda pozycja otrzyma dowód albo jawny status otwarty. Brak DAW, odsłuchu
  lub platformy nie zostanie zapisany jako pozytywny wynik testu.

Zatwierdzenie dotyczy zmian interfejsów subskrypcji, niezbędnych nagłówków
w istniejącym CMake oraz powyższego raportowania ogona. Nie upoważnia do
push ani nadpisywania istniejących projektów muzycznych.
