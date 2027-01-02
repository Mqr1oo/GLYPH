# GLYPH în teren · 02.01.27.5

## Instalare

Instalează [GLYPH 1.3.2](https://github.com/Mqr1oo/GLYPH/releases/latest) și pornește aplicația cu internet. După descărcarea actualizării, redeschide-o. Verifică versiunea 02.01.27.5 înainte să instalezi firmware-ul prin USB. Dacă apare vechiul ecran de activare, poți folosi direct [instalatorul USB](https://mqr1oo.github.io/GLYPH_/flasher/) de pe calculator.

## Teren pe e-paper

Deschide **Teren / Field**. C trece la pagina următoare, A revine în meniu, B execută acțiunea afișată. Verifică rezultatele și în Settings → Safety, când telefonul este conectat.

1. **Check** verifică automat la intrare bateria, poziția GPS, starea radioului și prezența accelerometrului. Pe microSD scrie un octet într-un fișier temporar, îl citește și șterge fișierul. B repetă. „Not tested” nu confirmă funcționarea cardului.
2. **Team test** trimite la B un mesaj RADIO TEST echipei GLYPH, fără coordonate atașate. Așteaptă o confirmare radio. Dacă nu primești una în 60 de secunde, verifică celălalt nod și configurația. Fără SOS de probă.
3. **Radio pin** se activează cu B. Memorează în RAM locul tău la o confirmare de echipă sau directă, când poziția GPS e validă. Un ACK nou fără GPS înlătură marcajul anterior. Se pierde și după 24 h, la repornire sau dezactivare. ACK nu garantează semnal în prezent.
4. **Fall check** se activează cu B. O accelerație măsurată de minimum 18 m/s² urmată de circa 15 secunde de nemișcare poate afișa „Are you OK?”. B închide întrebarea. Funcția experimentală urmărește aparatul cât e treaz. Poate rata o cădere sau reacționa la un rucsac scăpat. Nu trimite automat SOS. Temporizatorul de siguranță funcționează separat.
5. **Return** pornește odată cu înregistrarea A+B. Avertizează o dată când timpul până la apus sau până la rezerva de 20% scade sub timpul de la plecare plus 30 de minute, ori când bateria e deja la rezervă. B confirmă avertizarea. Folosește timpul și poziția GPS, cu orizont plat. Fără date, estimarea respectivă lipsește. Panta, vremea, relieful și ocolirile pot cere întoarcerea mai devreme.
6. **Car, Shelter, Exit** salvează la B câte un reper pe aparat. Pe un reper salvat, apasă B de două ori pentru ștergere. Poți vedea coordonatele, direcția față de nordul geografic, distanța în linie dreaptă și marcajul pe hartă când intră în cadru. Reperele rămân vizibile pe dispozitiv după repornire.

## Aplicație

În Messages, apasă titlul pentru a alege destinatarul. One person deschide contactele private. My team folosește echipa GLYPH. Meshtastic group folosește canalul comun. Public e deschis. Butonul + introduce un răspuns în ciornă. Verifică destinatarul și apasă săgeata pentru a trimite.

În Files găsești separat Tracks și Maps pe telefon, SD card pe aparat și Books pentru transfer. În Settings, Device include firmware-ul, Safety include fișa medicală și instrumentele de teren, iar App include notificările și diagnosticarea în Advanced. Căutarea verifică toate categoriile disponibile.

## Înainte de plecare

- Încarcă GLYPH și telefonul. Verifică în Home dacă radioul răspunde. Procentul bateriei e estimat din tensiune și poate varia la încărcare sau în timpul transmisiei.
- Deschide harta și salvează zona, apoi verifică detaliile fără date mobile sau Wi-Fi. Lasă Bluetooth pornit. Punctele unite în linie dreaptă nu țin cont de râpe, apă sau drumuri.
- În aer liber, verifică poziția și precizia. Apasă **Set base** la mașină sau la refugiu. Reperul rămâne pe telefon până îl ștergi sau îl înlocuiești.
- Pentru un test radio, trimite un mesaj obișnuit unui coleg și cere un răspuns. Evită testarea printr-un SOS real.
- Verifică destinatarii înainte să pornești temporizatorul. În cazul în care nu răspunzi după cele trei minute de avertizare, GLYPH încearcă să emită SOS chiar și fără telefon. Alarma poate ieși din Stealth.

## Busola pe GLYPH

Deschide BUSOLA din meniul principal. A revine la meniu. Nordul este sus pe cadran.

- **GPS COURSE** arată încotro te deplasezi. Mergi drept, în aer liber. Citirea apare de la 2,5 km/h dacă receptorul estimează o eroare de direcție de cel mult 25°. Oprește-te și indicația GPS poate dispărea.
- **MAG / IMU** folosește magnetometrul LIS3MDL și verifică nivelul cu accelerometrul. Fără cablu USB și departe de metal, ține GLYPH orizontal, apasă C și rotește lent aparatul în sens orar o tură completă, în circa 12–15 secunde. B încheie rotirea. Dacă apare „Turn slowly again”, repetă rotația.
- La **ALIGN** alege o singură referință. Dacă știi nordul, îndreaptă marginea de sus spre el și apasă B stând pe loc. Altfel mergi drept cu marginea de sus înainte și apasă C când GPS-ul indică direcția suficient de precis. Referința greșită decalează toate citirile. „Saved” confirmă salvarea calibrării.
- Ține Busola deschisă pe aparat pentru a vedea direcția GLYPH și pe telefon. „No LIS3MDL” sau „No IMU” înseamnă că senzorul respectiv nu a fost detectat. Dacă aparatul este înclinat, la încărcare sau în câmp magnetic perturbat, poate afișa direcția de deplasare GPS ori nicio valoare.
- Verifică indicația pe un reper cunoscut și după o întoarcere de 90°. Dacă nu corespunde, repetă calibrarea și folosește o sursă independentă pentru orientare. Ecranul e-ink se actualizează cu întârziere.

## Date de la sateliți, fără internet

În Home, apasă cadranul pentru direcția de deplasare și precizie. Altitudinea apare cu poziție 3D și firmware 02.01.27.5. PDOP descrie geometria sateliților folosiți. Un număr mai mic este mai favorabil. Estimarea până la apus folosește poziția și ceasul telefonului, după [metoda NOAA](https://www.gml.noaa.gov/grad/solcalc/solareqns.PDF). Relieful poate scurta lumina disponibilă.

Receptorul [SAM-M8Q](https://www.u-blox.com/en/product/sam-m8q-module) primește date GNSS. GLYPH transmite mesajele prin LoRa terestru. Nu există un serviciu de SOS prin satelit în această versiune.

## Meshtastic

Ambele dispozitive au nevoie de setări radio compatibile, inclusiv regiunea și LongFast. În Messages apasă titlul, alege One person și selectează ID-ul !xxxxxxxx confirmat cu persoana respectivă. Dacă lipsește cheia, cere NodeInfo și retrimite după primire. „Sent on air” confirmă emisia locală. Cere un răspuns pentru confirmarea primirii. Istoricul rămâne pe telefon. Codul QR al unui grup conține cheia comună. Arată-l doar membrilor grupului.

## Urgență

În România și în UE, sună la [112](https://digital-strategy.ec.europa.eu/en/policies/112) dacă poți. SOS radio nu apelează 112. Destinatarii depind de raza radio, setări și nodurile disponibile.

Ține B + C pe GLYPH sau apasă SOS pe telefon și confirmă. GLYPH încearcă să transmită repetat către echipă, grupul configurat și, în modul Public al aparatului, rețeaua publică. Conversația privată selectată pe telefon nu limitează destinatarii SOS. Verifică pe aparat dacă alerta a pornit. Dacă telefonul pierde Bluetooth, verifică GLYPH direct.

Codul QR din SOS arată ultima poziție primită și ora UTC. Verifică vechimea citirii. QR-ul nu transmite nimic la distanță. Fișa medicală de pe e-ink poate fi citită de oricine găsește aparatul.

În Meshtastic group poți importa un link cu mai multe canale și alege unul. Verifică numele și numărul. În Private verifică ID-ul împreună cu destinatarul. „Sent on air” înseamnă emisie locală, „relayed” retransmisie, iar „radio ACK” confirmare de la un nod. Niciuna nu dovedește citirea mesajului.

## Fișa medicală pe e-paper

Completează Settings → Safety → Medical card și apasă Save on GLYPH. Activează Show in standby doar dacă accepți că oricine poate citi fișa. Poți comuta și pe aparat din fișa medicală cu C, apoi B pentru confirmare sau A pentru anulare. Verifică dacă meniul indică IDLE ON.

Standby apare după aproximativ patru minute de inactivitate. Deconectează telefonul, oprește înregistrarea și lasă aparatul nemișcat pentru probă. Aplicația conectată poate menține aparatul treaz. În standby fișa activată înlocuiește ecranul de repaus, inclusiv pagina unei cărți. Oprirea controlată din cauza bateriei afișează automat fișa salvată. Scoaterea bruscă a bateriei nu permite actualizarea ecranului.

## Europa pe microSD

1. Descarcă [GLYPH-Europe.zip](https://github.com/Mqr1oo/GLYPH/releases/download/field-02.01.27.4/GLYPH-Europe.zip) din Files → Maps, înainte de plecare. Pregătește circa 1 GB liberi pe un card FAT32.
2. Extrage folderul **GLYPH** direct în rădăcina cardului. De exemplu, pentru România trebuie să existe /GLYPH/N40E020.GLA. Cele 66 de fișiere GLA și cele 3 fișiere GLP sunt independente de map.glc și de hărțile salvate pe telefon.
3. Pornește aparatul cu cardul introdus, obține poziție GPS și deschide harta. B schimbă scara. Folosește **5KM** sau **20KM**. EU indică date încărcate, NO SD indică lipsa cardului, NO EU indică o zonă indisponibilă sau necitită. În timpul transferurilor citirea poate fi suspendată.
4. Pentru harta politică apasă B după 20KM. **EUROPE** arată continentul și codurile de țară chiar și fără GPS. **POLITICAL** afișează țări, frontiere și orașe importante. **CITIES** afișează localități și delimitări regionale punctate. Ultimele două vederi se centrează pe poziția GPS sau pe centrul unui traseu KML european. Inelul marchează poziția doar la o citire GPS activă. Apasă B din nou pentru 5KM.
5. Pentru străzi descarcă [GLYPH-Romania.zip](https://github.com/Mqr1oo/GLYPH/releases/download/field-02.01.27.4/GLYPH-Romania.zip) și adaugă fișierele GLR în același folder GLYPH. La **200M** și **1KM** vezi drumurile principale mai groase, străzile subțiri și potecile sau pistele cu linie întreruptă. Fără nume de străzi. La **5KM** și **20KM** rămân doar drumurile principale. Accesul și starea drumurilor nu sunt verificate.
6. Curbele au pasul de bază de 50 m la 5KM și 200 m la 20KM. Cele principale sunt continue. Pe pante abrupte unele linii intermediare sunt omise. Frontierele au liniuțe lungi, delimitările regionale liniuțe scurte. La 200M relieful european e omis, fiind prea grosier. Poate fi afișat relieful unui traseu trimis din aplicație.
7. **W** marchează un punct raportat ca apă de băut. **H** indică o cabană montană sau un refugiu. Datele nu confirmă calitatea apei, existența sursei sau accesul. Simbolurile apropiate pot fi omise pentru lizibilitate.

Relieful [GEBCO 2025 prin GMT](https://www.generic-mapping-tools.org/remote-datasets/earth-gebco.html) are o grilă de 15 secunde de arc, aproximativ 460 m nord-sud. Date orientative pentru uscat, fără utilizare maritimă. Liniile sunt generalizate din [Natural Earth](https://www.naturalearthdata.com/). Punctele provin din [© OpenStreetMap contributors](https://www.openstreetmap.org/copyright), ODbL 1.0, extras din 2 ianuarie 2027. Zona extrasă se extinde dincolo de Europa, între 30°V și 75°E, de la 30°N la 85°N pentru puncte. Nu este o hartă completă a potecilor.

## Harta pe aparat, fără telefon

Pentru drumuri, poteci și apă, deschide [convertorul local](https://mqr1oo.github.io/GLYPH_/flasher/map.html), încarcă un GeoJSON cu linii highway sau waterway și pune map.glc la rădăcina microSD înainte de pornire. Limita este 16 KiB. Linia subțire continuă reprezintă un drum, segmentele scurte o potecă, cele lungi un curs de apă. SD indică linii vizibile. Nordul este sus. B schimbă scara. FIT poate arăta întreaga zonă, inclusiv înainte de prima localizare. Dacă ești în afara cadrului, treci la 1KM sau 200M. X cu NO GPS indică o poziție anterioară și vechimea în minute. Nu presupune că o cale este accesibilă doar pentru că apare pe hartă.

Fără hartă pregătită rămân grila, GPS-ul și urmele înregistrate. Ține A+B pentru înregistrare. Pe ecran apar până la 350 de puncte recente, iar cardul păstrează traseul KML. Verifică harta și fișierul înainte de plecare.

## Funcții și idei, fără cumpărături

Opțiunile 2, 3 și 8 se activează separat în Settings → Safety → Field tools. Implicit sunt oprite.

1. **Întoarcere pe urme** — pe hartă apasă C, alege KML cu B, apoi C și [ RETURN ] cu B. [ FORWARD ] restabilește sensul. În aplicație folosește Files → Tracks → Backtrack. Verifică întreruperile GPS. Traseul inversat nu calculează ocoliri.
2. **Rezervă de baterie** — Normal trece în Eco după un minut la cel mult 20%, fără încărcare sau SOS. Revino manual în Normal. Estimarea până la 20% se vede la baterie și pe Clock după minimum 30 de minute și 4 puncte procentuale consumate în același mod.
3. **Ultima poziție** — la oprirea controlată din cauza bateriei, coordonatele și ora UTC pot rămâne vizibile oricui dacă există o citire bună după activare. Scoaterea bruscă a bateriei nu permite actualizarea ecranului.
4. **Timp până la apus** — estimarea locală este implementată. Rămâne opțională o marjă reglabilă pentru întoarcere.
5. **Verificare după imobilitate** — accelerometrul poate porni o întrebare locală, cu anulare simplă. Testează întâi alarmele false cu aparatul lăsat în rucsac. Nu declanșa SOS automat doar din imobilitate.
6. **Punct de întâlnire** — distribuie un reper și ora printr-un mesaj privat Meshtastic, cu răspuns scurt de confirmare.
7. **Verificare radio înainte de traseu** — două noduri schimbă un mesaj de probă și raportează ora, semnalul și numărul de retransmisii.
8. **Jurnal de condens** — pe microSD, climate.csv include temperatura, umiditatea, punctul de rouă și bateria la circa 5 minute de funcționare, fără coordonate. Vezi Files → SD card → Trends. Marja ≤2 °C este un indiciu orientativ. Senzorul măsoară aerul din carcasă, nu apa de pe componente.

## Cinci instrumente pentru teren

1. **Ultimul contact radio**. Pe GLYPH, Field / Teren, apasă C de două ori pentru RADIO PIN, apoi B pentru ON. După o confirmare radio cu GPS valid, deschide Settings > Safety > Last ACK on map. Reperul arată poziția ta la confirmare. Nu indică unde este colegul sau dacă mai ai acoperire. Dispare la oprire, la dezactivare sau după 24 h. Telefonul elimină reperul la deconectare.
2. **Control automat al hărții**. Încarcă traseul KML pe aparat. Field > CHECK verifică celulele GLA parcurse de traseul din memoria aparatului. B repetă testul. Dacă vezi un nume de fișier, recopiază-l din GLYPH-Europe.zip. Testul verifică citirea datelor, nu exactitatea terenului, străzile GLR, zonele laterale sau secțiunile lipsă din KML.
3. **Marjă pentru retur**. Pornește înregistrarea la plecare. Field > RETURN și Settings > Safety afișează minutele estimate până la 20% minus durata deja înregistrată minus 30 min. O valoare negativă indică un deficit. Estimarea presupune consum și timp similare la retur. Necesită minimum 30 minute și o scădere de 4 puncte procentuale.
4. **Mesaj bilingv**. Alege destinatarul în Messages. SOS > RO / EN message, alege situația și numărul de persoane, apoi verifică mesajul și destinatarul. Ora UTC vine de la telefon. LAST indică o poziție veche. Trimite manual din Messages. Pe canalul public coordonatele devin publice. Este un mesaj unic, independent de alerta repetată.
5. **Exercițiu**. SOS > Practice folosește coordonate fictive pe telefon. Urmează pașii până la Stop simulation. Nu apăsa B+C pe aparat. Comenzile fizice și temporizatoarele reale rămân active.

## Cât ține bateria ta?

Pentru un acumulator de 3.400 mAh, la 100 mA medie ar fi teoretic 34 h până la epuizare sau 27 h până la 20%. Consumul de 100 mA este un exemplu. Nu am măsurat acest firmware pe aparat.

1. Activează jurnalul de mediu, încarcă aparatul și scoate cablul. Notează ora și procentul stabilizat.
2. Folosește harta, înregistrarea și radioul ca într-o ieșire obișnuită. La 20% notează timpul trecut. Evită descărcarea completă pentru acest test.
3. Salvează climate.csv din Files → SD card. Compară coloanele Battery_pct, Mode, V și C. Exclude perioadele cu Charging activ. Dacă jurnalul are pauze, folosește orele notate pentru durata totală.
4. Repetă separat în Eco cu aceeași utilizare. Păstrează marjă pentru frig, transmisii și uzura celulei.
