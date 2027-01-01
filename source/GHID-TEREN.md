# GLYPH în teren · 02.01.27.2

## Instalare

Instalează [GLYPH 1.3.2](https://github.com/Mqr1oo/GLYPH/releases/latest) și pornește aplicația cu internet. După descărcarea actualizării, redeschide-o. Verifică versiunea 02.01.27.2 înainte să instalezi firmware-ul prin USB. Dacă apare vechiul ecran de activare, poți folosi direct [instalatorul USB](https://mqr1oo.github.io/GLYPH_/flasher/) de pe calculator.

## Înainte de plecare

- Încarcă GLYPH și telefonul. Verifică în Home dacă radioul răspunde. Procentul bateriei e estimat din tensiune și poate varia la încărcare sau în timpul transmisiei.
- Deschide harta și salvează zona, apoi verifică detaliile fără date mobile sau Wi-Fi. Lasă Bluetooth pornit. Punctele unite în linie dreaptă nu țin cont de râpe, apă sau drumuri.
- În aer liber, verifică poziția și precizia. Apasă **Set base** la mașină sau la refugiu. Reperul rămâne pe telefon până îl ștergi sau îl înlocuiești.
- Pentru un test radio, trimite un mesaj obișnuit unui coleg și cere un răspuns. Evită testarea printr-un SOS real.
- Verifică destinatarii înainte să pornești temporizatorul. În cazul în care nu răspunzi după cele trei minute de avertizare, GLYPH încearcă să emită SOS chiar și fără telefon. Alarma poate ieși din Stealth.

## Busola pe GLYPH

Deschide BUSOLA din meniul principal. A revine la meniu. Nordul este sus pe cadran.

- **GPS COURSE** arată încotro te deplasezi. Mergi drept, în aer liber. Citirea apare de la 2,5 km/h dacă receptorul estimează o eroare de direcție de cel mult 25°. Oprește-te și indicația GPS poate dispărea.
- **MAG / GPS** este disponibilă dacă placa detectează LIS3MDL și accelerometrul. Scoate cablul, ține GLYPH orizontal și departe de metal și magneți. Apasă C și rotește dispozitivul încet, o tură completă în sens orar, în aproximativ 10–15 secunde. Apasă B. Când apare „Walk straight”, mergi drept cu marginea de sus orientată înainte. Apasă din nou B la „Top forward”. Sincronizarea cere o eroare GPS estimată de cel mult 12°. Repetă după repornire.
- Verifică indicația pe un reper cunoscut și după o întoarcere de 90°. Dacă nu corespunde, repetă calibrarea și folosește o sursă independentă pentru orientare. Ecranul e-ink se actualizează cu întârziere.

## Date de la sateliți, fără internet

În Home, apasă cadranul pentru direcția de deplasare și precizie. Altitudinea apare cu poziție 3D și firmware 02.01.27.2. PDOP descrie geometria sateliților folosiți. Un număr mai mic este mai favorabil. Estimarea până la apus folosește poziția și ceasul telefonului, după [metoda NOAA](https://www.gml.noaa.gov/grad/solcalc/solareqns.PDF). Relieful poate scurta lumina disponibilă.

Receptorul [SAM-M8Q](https://www.u-blox.com/en/product/sam-m8q-module) primește date GNSS. GLYPH transmite mesajele prin LoRa terestru. Nu există un serviciu de SOS prin satelit în această versiune.

## Meshtastic

Ambele dispozitive au nevoie de setări radio compatibile, inclusiv regiunea și LongFast. În Messages → Private selectează ID-ul !xxxxxxxx confirmat cu persoana respectivă. Dacă lipsește cheia, cere NodeInfo și retrimite după primire. „Sent on air” confirmă emisia locală. Cere un răspuns pentru confirmarea primirii. Istoricul rămâne pe telefon. Codul QR al unui grup conține cheia comună. Arată-l doar membrilor grupului.

## Urgență

În România și în UE, sună la [112](https://digital-strategy.ec.europa.eu/en/policies/112) dacă poți. SOS radio nu apelează 112. Destinatarii depind de raza radio, setări și nodurile disponibile.

Ține B + C pe GLYPH sau apasă SOS pe telefon și confirmă. GLYPH încearcă să transmită repetat către echipă, grupul configurat și, în modul Public al aparatului, rețeaua publică. Conversația privată selectată pe telefon nu limitează destinatarii SOS. Verifică pe aparat dacă alerta a pornit. Dacă telefonul pierde Bluetooth, verifică GLYPH direct.

Codul QR din SOS arată ultima poziție primită și ora UTC. Verifică vechimea citirii. QR-ul nu transmite nimic la distanță. Fișa medicală de pe e-ink poate fi citită de oricine găsește aparatul.

În Group poți importa un link cu mai multe canale și alege unul. Verifică numele și numărul. În Private verifică ID-ul împreună cu destinatarul. „Sent on air” înseamnă emisie locală, „relayed” retransmisie, iar „radio ACK” confirmare de la un nod. Niciuna nu dovedește citirea mesajului.

## Harta pe aparat, fără telefon

Pentru drumuri, poteci și apă, deschide [convertorul local](https://mqr1oo.github.io/GLYPH_/flasher/map.html), încarcă un GeoJSON cu linii highway sau waterway și pune map.glc la rădăcina microSD înainte de pornire. Limita este 16 KiB. Linia subțire continuă reprezintă un drum, segmentele scurte o potecă, cele lungi un curs de apă. SD indică linii vizibile. Nordul este sus. B schimbă scara. FIT poate arăta întreaga zonă, inclusiv înainte de prima localizare. Dacă ești în afara cadrului, treci la 1KM sau 200M. X cu NO GPS indică o poziție anterioară și vechimea în minute. Nu presupune că o cale este accesibilă doar pentru că apare pe hartă.

Fără hartă pregătită rămân grila, GPS-ul și urmele înregistrate. Ține A+B pentru înregistrare. Pe ecran apar până la 350 de puncte recente, iar cardul păstrează traseul KML. Verifică harta și fișierul înainte de plecare.

## Funcții și idei, fără cumpărături

Opțiunile 2, 3 și 8 se activează separat în Settings → Field tools. Implicit sunt oprite.

1. **Întoarcere pe urme** — pe hartă apasă C, alege KML cu B, apoi C și [ RETURN ] cu B. [ FORWARD ] restabilește sensul. În aplicație folosește Files → Tracks → Backtrack. Verifică întreruperile GPS. Traseul inversat nu calculează ocoliri.
2. **Rezervă de baterie** — Normal trece în Eco după un minut la cel mult 20%, fără încărcare sau SOS. Revino manual în Normal. Estimarea până la 20% se vede la baterie și pe Clock după minimum 30 de minute și 4 puncte procentuale consumate în același mod.
3. **Ultima poziție** — la oprirea controlată din cauza bateriei, coordonatele și ora UTC pot rămâne vizibile oricui dacă există o citire bună după activare. Scoaterea bruscă a bateriei nu permite actualizarea ecranului.
4. **Timp până la apus** — estimarea locală este implementată. Rămâne opțională o marjă reglabilă pentru întoarcere.
5. **Verificare după imobilitate** — accelerometrul poate porni o întrebare locală, cu anulare simplă. Testează întâi alarmele false cu aparatul lăsat în rucsac. Nu declanșa SOS automat doar din imobilitate.
6. **Punct de întâlnire** — distribuie un reper și ora printr-un mesaj privat Meshtastic, cu răspuns scurt de confirmare.
7. **Verificare radio înainte de traseu** — două noduri schimbă un mesaj de probă și raportează ora, semnalul și numărul de retransmisii.
8. **Jurnal de condens** — pe microSD, climate.csv include temperatura, umiditatea, punctul de rouă și bateria la circa 5 minute de funcționare, fără coordonate. Vezi Files → SD card → Trends. Marja ≤2 °C este un indiciu orientativ. Senzorul măsoară aerul din carcasă, nu apa de pe componente.

## Cât ține bateria ta?

Pentru un acumulator de 3.400 mAh, la 100 mA medie ar fi teoretic 34 h până la epuizare sau 27 h până la 20%. Consumul de 100 mA este un exemplu. Nu am măsurat acest firmware pe aparat.

1. Activează jurnalul de mediu, încarcă aparatul și scoate cablul. Notează ora și procentul stabilizat.
2. Folosește harta, înregistrarea și radioul ca într-o ieșire obișnuită. La 20% notează timpul trecut. Evită descărcarea completă pentru acest test.
3. Salvează climate.csv din Files → SD card. Compară coloanele Battery_pct, Mode, V și C. Exclude perioadele cu Charging activ. Dacă jurnalul are pauze, folosește orele notate pentru durata totală.
4. Repetă separat în Eco cu aceeași utilizare. Păstrează marjă pentru frig, transmisii și uzura celulei.

## Idei noi de testat, încă neimplementate

- **Întoarcere la timp** — compară ritmul pe drumul dus cu lumina rămasă și rezerva estimată. Cere confirmare locală când marja devine mică.
- **Ultimul contact radio** — salvează opțional unde și când un coechipier a răspuns. Un răspuns vechi nu garantează semnal în prezent.
- **Probă înainte de plecare** — verifică scrierea pe card, vârsta poziției, starea bateriei și răspunsul unui coleg la un mesaj de test fără SOS.
- **Puncte de retragere** — marcaje manuale pe e-paper pentru adăpost, intersecție sau mașină, cu distanță în linie dreaptă și oră.
- **Confirmare după cădere** — folosește accelerometrul pentru o întrebare locală după impact și imobilitate. Testează alarmele false fără a transmite automat.
