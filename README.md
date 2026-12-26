# Projekt Botnet

## Glowny zamysl

Celem projektu jest stworzenie serwera botnet zarzadzajacego klientami-zombie. Serwer ma rozdzielac zadania miedzy polaczonych klientow i obslugiwac dwa tryby pracy: skanowanie sieci oraz atak na wskazany adres IP. Klienci maja skanowac przydzielony zakres sieci i wykonywac atak na docelowy adres IP. Serwer-ofiara ma udostepniac prosta usluge (np. pobieranie pliku lub zapisanie wiadomosci). Wszystkie komponenty zostana napisane w C++.

## Uwaga 
Projekt jest tworzony w ramach zajec z sieci komputerowych i ma jedynie cel dydaktyczny oraz bedzie uruchamiany tylko w odosobnionym srodowisku. 

## Komponenty

### Serwer botnetu 

- Oczekuje na polaczenia od klientow.
- Tworzy osobny watek dla kazdego polaczonego klienta, a po jego rozlaczeniu obsluguje poprawne zakonczenie watku.
- Dzieli skanowanie podsieci rownomiernie pomiedzy dostepnych klientow.
- W zaleznosci od wyboru operatora zleca klientom-zombie skanowanie podsieci lub atak ddos na wskazany adres IP.
- W trybie skanowania odbiera raporty od klientow (adresy IP, opcjonalnie takze numery portow) i zapisuje je do pliku.
- Moze dodatkowo sortowac/porzadkowac zapisane adresy IP w pliku.
- Jesli w trakcie skanowania klient sie rozlaczy, serwer powinien ponownie rozdzielic jego zakres miedzy pozostalych dostepnych klientow.

### Klient-zombie

- Laczy sie z serwerem botnetu.
- Oczekuje na polecenie: skanowanie lub atak.
- W trybie skanowania probuje nawiazac polaczenie ze wszystkimi adresami w przydzielonej podsieci na wskazanych portach (na potrzeby projektu wystarczy jeden port, np. 80 lub 8080, zaleznie od portu serwera-ofiary), z uzyciem gniazda nieblokujacego i poll().
- Obsluguje sygnal przerwania biezacego zadania wyslany przez serwer botnetu.
- Po zakonczeniu skanowania przydzielonego zakresu zglasza wykonanie zadania serwerowi i czeka na kolejne polecenia.
- Po udanym polaczeniu w trakcie skanowania wysyla do serwera komunikat z adresem IP oraz numerem portu.
- W trybie ataku ddos w petli wywoluje usluge serwera-ofiary (do doprecyzowania; np. ciagle pobieranie wskazanego pliku — szczegoly kiedys).

### Serwer-ofiara

- Udostepnia prosta usluge po HTTP (np. pobieranie pliku).
- W razie potrzeby przepustowosc lub limity serwera zostana ograniczone, aby test przeciazenia byl mierzalny.
- Szczegoly implementacji do ustalenia.