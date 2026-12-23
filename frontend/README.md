# Sferni RPM • početak rada

Za detaljan vodič dvaput klikni **VODIC.html**. Radi bez interneta. Uz poglavlja možeš otvoriti izvorni kod s brojevima redaka.

## Kako pokrenuti na Windowsima

1. Raspakiraj cijelu mapu. U VS Codeu otvori mapu ball-rpm. Ako već imaš Maxovu granu micro, dodana je samo mapa frontend. Staru verziju frontenda sačuvaj zasebno. Zaustavi stari poslužitelj tipkama Ctrl+C.
2. Za simulaciju, CSV i ESP32 dvaput klikni **POKRENI.bat**. Za WT901 koji držiš u ruci koristi **IMU-Windows.bat**. Pokreni samo jedan od njih. Potreban je Python 3.10+ za Windows. Za IMU treba Bleak. Ako nedostaje, pokretač ga instalira u .imu-env uz pristup internetu.
3. Kod WT901 odspoji senzor od mobitela i pločice. Upiši samo redni broj uređaja i Enter. Pričekaj otvaranje preglednika, klikni Snimaj i prati brojač uzoraka. Terminal ostaje otvoren. Za potpuno odspajanje prvo završi zapis, zatim u terminalu Ctrl+C.
4. Adresa je http://127.0.0.1:8787/ u Chromeu ili Edgeu. HTML učitava module i podatke preko HTTP-a. Otvori ga kroz pokretač. Python naredbe iz frontend/ su `python local_server.py` ili `python imu_windows.py`.
5. Uredi public/index.html, public/style.css ili module u public/js/. Spremi pa osvježi preglednik. Nema npm instalacije ni builda. Nakon izmjene Pythona ponovno pokreni odgovarajući program.

## Ako sutra koristite Maxovu pločicu

Izvorni server.py iz korijena ostaje zaseban TCP poslužitelj na portu 5000. Ako ga Max već pokreće, za praćenje je dovoljan POKRENI.bat. Pod Postavke uređaja odaberi ESP32 · USB, vrati se na Novo mjerenje i odaberi Spoji i snimaj. Oslobodi port konzole zatvaranjem drugih serijskih monitora.

**Prvo provjeri s isključenim napajanjem motora.** Otvaranje serijskog porta može resetirati pločicu. Maxov program može sam pokrenuti motore. Završi zapis samo prekida praćenje. Prije rada osigurajte fizički način zaustavljanja pogona.

Cilj u obrascu vrijedi za simulaciju. Firmware sam zadaje 0,05 g. Provjeri jesu li paketi senzora 55 61 jer grana micro čita samo taj oblik. Za izravnu laptop vezu podržan je i 55 67.

## Što sadrži mapa

- public/ sadrži aplikaciju, lokalni Three.js 0.170.0 s licencom, model i snimku.
- local_server.py poslužuje samo web resurse i podatke lokalnom pregledniku.
- imu_windows.py spaja se na WT901 i objavljuje podatke kroz local_server.py.
- export.py obnavlja public/data/simulation.json iz Maxovih datoteka. Pokreni `python -B export.py` samo ako mijenjaš izvorne parametre ili putanje.
- tests/ služi provjerama. Za njih trebaju Playwright i Chromium. Iz frontend/ pokreni `python -m pip install playwright`, zatim `python -m playwright install chromium` i `python -B tests/check.py` dok je port 8787 slobodan. Testovi koriste sintetičke uređaje.
- VODIC.html je objašnjenje stanja koda u ovom paketu. Uređuješ datoteke unutar public/, ne isječke u vodiču.

Povijest je na istom profilu preglednika i adresi. Kopiju važnih mjerenja spremi kao CSV. Prethodna mjerenja s file:// ili drugih portova imaju zasebnu pohranu.

Izvor je micro na 59b9780ba4f89edb22251b240e917ba973c6fa93. Izvorni firmware sadrži mrežne postavke u main/wifi.c. Prije javnog dijeljenja cijele mape provjeri te podatke. Za prijenos samo svojih promjena dovoljan je frontend/.
