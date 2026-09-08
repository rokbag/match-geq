# Etap 4 — kontrakt parametrów hosta i zapisu stanu

Data: 2026-09-08. Status: **kontrakt zatwierdzony przez użytkownika („tak”)**.
Zakres: R09 i R11 z `vst_architecture_remediation_plan.md`.
Implementacja zakończona w drzewie roboczym: Debug VST3, 121/121 CTest,
VST3 ASan i 41/41 testów procesora z ASan. DAW/odsłuch pozostają do etapu 5.

## Parametry widoczne w DAW

36 parametrów, ze stabilnymi identyfikatorami. Istniejący `outputGain`
zachowuje ID, pozycję 0, zakres, jednostkę i wartość domyślną.

| ID | Znaczenie | Zakres | Domyślna wartość | Prezentacja |
|---|---|---|---|---|
| `outputGain` | Poziom wyjścia | −12…+12, krok 0,1 | 0 | dB |
| `band0` … `band30` | Gain 31 pasm ISO, w dotychczasowej kolejności | −12…+12, krok 0,1 | 0 | dB; nazwa parametru zawiera częstotliwość |
| `strength` | Siła korekcji | 0…1 | 1 | 0…100% |
| `freqLowBand` | Dolna granica zakresu | 0…30, ciągle | 0 | częstotliwość w Hz, logarytmicznie pomiędzy pasmami ISO |
| `freqHighBand` | Górna granica zakresu | 0…30, ciągle | 30 | częstotliwość w Hz, logarytmicznie pomiędzy pasmami ISO |
| `bypass` | Bypass EQ | false/true | false | Off/On |

`band0` … `band30` odpowiadają kolejno: 20, 25, 31,5, 40, 50, 63, 80,
100, 125, 160, 200, 250, 315, 400, 500, 630, 800, 1000, 1250, 1600,
2000, 2500, 3150, 4000, 5000, 6300, 8000, 10000, 12500, 16000 i 20000 Hz.

Parametry granic pozostają niezależne. Przy skrzyżowaniu zachowujemy obecną
semantykę obwiedni: efektywna górna granica jest co najmniej dolną; automatyzacja
jednego parametru nie zapisuje drugiego. Bypass GUI i bypass udostępniony hostowi
sterują tą samą wartością. Output Gain pozostaje aktywny podczas bypassu.

Limit sugestii 6/12 dB i rozmiar IR nie są automatyzowalnymi parametrami.
Przełączenie skali 6/12 dB nie może zmieniać zapisanych gainów przy otwieraniu GUI.

## Jedno źródło stanu i wykonanie

- Wartości parametrów hosta są źródłem prawdy. Adapter dotychczasowego `IEqModel`
  odczytuje te same wartości; GUI zapisuje je z powiadomieniami i gestami hosta.
- Interfejs modelu ma obsługę początku/końca gestu edycji. Przeciąganie
  suwaków ma jeden gest; wpisanie wartości, Reset i Apply Match to pełne gesty.
  Hostowe odczyty/automatyzacja nie zależą od otwartego edytora.
- Callback audio odczytuje parametry bez blokad i wywołań GUI. Projektowanie FIR
  pozostaje poza wątkiem realtime; gotowe filtry są publikowane i przełączane
  płynnie. Render offline musi zastosować aktualne parametry deterministycznie,
  niezależnie od tempa pracy GUI lub workera.
- Output Gain ma rampę poziomu 20 ms. Pozostają przejścia filtrów i bypassu
  z etapu 2. Parametry początkowe/odtworzone są gotowe przed pierwszym blokiem.
- IR: 512/1024/2048/4096/8192, domyślnie 4096. Zmiana konfiguracji odbywa się
  poza callbackiem audio z wyłącznością dostępu do DSP. Podczas playbacku
  żądanie z GUI czeka na bezpieczną rekonfigurację po zatrzymaniu lub prepare;
  bez informacji o transporcie najpóźniej na kolejne prepare. Recall hosta
  synchronizuje konfigurację, bufor dry i raportowaną latencję bez udziału GUI.
  Zapis przechowuje żądany IR; podczas oczekiwania GUI oznacza go gwiazdką,
  a host nadal otrzymuje latencję aktywnego IR. Po zatrzymaniu zmianę stosuje
  zarządzany worker, także przy zamkniętym edytorze.

## Zapis i migracja

- Wersjonowany XML `MatchGEQ`, `schemaVersion=1`. Odczyt starego XML bez wersji;
  nieobecny dawniej IR przyjmuje 4096. Nie zmieniamy znaczenia dawnych pól.
- Pełny stan zawiera 36 parametrów, IR, limit sugestii, ścieżki referencji
  w kolejności, widma referencji i capture wraz z metadanymi, czas capture
  oraz aktualną sugestię i jej ważność. Nie zapisujemy surowych próbek audio.
- Przywrócone widma wystarczają do ponownego matchingu bez czytania plików.
  Brak referencji na dysku nie blokuje odtworzenia brzmienia ani zapisanego
  wyniku. Zmiana listy/Clear/LEARN dalej unieważnia odpowiednie dane.
- Aktywnego zadania i stanu Learning/Analyzing nie wznawiamy z XML. Recall
  unieważnia wcześniejsze zadania i publikuje spójny stan z zapisanych danych.
- Stan brzmienia obejmuje parametry i IR. Stan workflow obejmuje analizę,
  referencje oraz limit. Rozmiar okna, otwarcie szuflady i hover są lokalną
  prezentacją. Obecny plugin nie ma osobnego formatu presetów: preset hosta
  korzysta z tego samego pełnego stanu; nie tworzymy nowej funkcji eksportu.
- Dane są walidowane przed zastosowaniem: wersja, rozmiary, skończone liczby,
  zakresy, zgodne metadane widm. Niepoprawny dokument nie może częściowo
  nadpisać działającego stanu ani spowodować alokacji bez ograniczeń.

## Weryfikacja i kryteria odbioru

1. Enumeracja wszystkich 36 ID, kolejności, nazw/jednostek, zakresów i defaultów;
   zachowana kompatybilność `outputGain` i migracja starego XML.
2. Automatyzacja wszystkich grup parametrów przez rzeczywisty procesor bez GUI,
   także w offline renderze; mierzalna zmiana audio, stabilna latencja i brak
   nieciągłości wynikającej ze skokowego Output Gain.
3. Gesty z GUI oraz Reset/Apply; odczyt parametrów po automatyzacji i reopen.
   Otwarcie GUI nie modyfikuje parametrów brzmienia.
4. Round-trip wszystkich IR i parametrów, przed/po prepare, zgodność wyniku audio
   i rzeczywistej/zgłoszonej latencji; recall bez GUI i przy brakujących plikach.
5. Recall widm i aktualnej sugestii; ponowny Analyze i Apply bez plików;
   stary worker nie przywraca stanu sprzed recall.
6. Błędne/ucięte XML, nieznana wersja, NaN/Inf, niepoprawne IR i widma;
   odrzucenie bez crasha i częściowej zmiany stanu.
7. Kompilacja VST3, odpowiednie targety jednostkowe, pełne CTest i dostępne
   testy ASan. Wyniki DAW/odsłuchu są raportowane oddzielnie.

Zatwierdzenie dotyczy powyższego kontraktu hosta, koniecznych adapterów/gestów
w interfejsach C++ oraz ewentualnego dopisania ich plików do istniejących
targetów CMake. Nie obejmuje zmian ID istniejącego parametru ani nowego systemu
budowania lub zależności.
