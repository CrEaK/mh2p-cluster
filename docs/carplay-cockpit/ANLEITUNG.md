# CarPlay im Virtual Cockpit – Testversion

Mit diesem Paket zeigt das Virtual Cockpit die CarPlay-Karte (Google Maps oder Apple Karten) an
der Stelle der Audi-Karte, und seit Beta 6 CarPlay-Anrufe im Telefon-Reiter des Cockpits. Entwickelt und getestet in einem A6 C8; Tester melden es auch in
weiteren A6, einem S6, einem Q8, einem Q3 und einem e-tron als funktionierend. **Alles auf
eigene Gefahr.**

## Voraussetzungen

- **MMI-Softwareversion prüfen:** im MMI unter *Einstellungen → Systeminformationen → Version*
  (oder ähnlich). Dort muss `MH2p_…_P2711` oder `MH2p_…_P2873` stehen. Bei anderen Versionen
  bitte erst melden. CarPlay läuft dort zwar weiter, aber im Cockpit kommt nichts an.
- **CarPlay** funktioniert schon, kabellos oder per Kabel. Der Mod geht mit beidem.
- **SD-Karte** (oder USB-Stick, falls dein Auto ModKit-Updates vom Stick annimmt), FAT32
  formatiert.
- **Liegt bei:** LawPauls Mod *NavCompassIgnore* (Ordner `Mods/NavCompassIgnore`,
  https://github.com/LawPaul/MH2p_NavCompassIgnore). Ohne ihn schaltet das Cockpit auf den
  Kompass, sobald in CarPlay eine Navigation startet, dann ist keine Karte zu sehen. Wer ihn
  schon hat, bekommt ihn durch den Stand auf der Karte ersetzt, der dem MMI das Ende von Siri
  nicht mehr verschweigt.

## Installieren

1. Den **Inhalt** der Zip-Datei direkt auf die leere Karte entpacken. Danach liegen auf der
   obersten Ebene die Ordner `Data`, `Logs`, `Meta`, `Mods`.
   **Am Mac:** macOS legt beim Kopieren versteckte Dateien mit `._` am Anfang auf die Karte, und
   das MMI lehnt die Karte dann ab (Meldung, die Update-Daten seien nicht kompatibel). Nach dem
   Kopieren im Terminal mit `find /Volumes/<Name der Karte> -name '._*' -delete` löschen und die
   Karte auswerfen, ohne sie noch einmal im Finder zu öffnen.
2. Zündung an (am besten Motor laufen lassen), Karte einstecken. Das MMI startet neu und
   installiert. Am Ende meldet es, dass es jetzt normal neu startet, und der Bildschirm wird
   schwarz. Dann die Karte herausziehen. Das MMI startet danach normal.
3. **Die Karte danach nicht löschen oder überschreiben.** Auf ihr liegen die Sicherungen
   (`Mods/ClusterIntegration/Update/Backup`), die zum Deinstallieren gebraucht werden.

Alles ist ohne jede Einstellung an: die CarPlay-Karte und, bei der Software `P2711` und
`P2873`, der nächste Abbiegehinweis des Handys in Audis Kasten und im Head-up-Display, die
Abbiege-Animation, CarPlay-Anrufe im Cockpit und CarPlay neben den Parksensoren. Wer etwas abschalten oder ändern will: siehe *Einstellungen*.

## Auf eine neue Version aktualisieren

Nicht vorher deinstallieren. Den Inhalt der neuen Zip-Datei auf **dieselbe** Karte entpacken und
vorhandene Dateien ersetzen lassen; den Ordner `Mods/ClusterIntegration/Update/Backup` dabei nicht
löschen (die Zip-Datei enthält keinen, er bleibt also stehen). Dann die Karte wie beim
Installieren einstecken. Der Installer erkennt, was schon installiert ist, und ersetzt nur, was
sich geändert hat. Deine eigene `settings.txt` bleibt, wie sie ist.

## Benutzen

- iPhone verbinden, in CarPlay Google Maps oder Apple Karten öffnen.
- Im Cockpit die Kartenansicht wählen, also dort, wo sonst die Audi-Karte ist. Nach ein paar
  Sekunden erscheint die CarPlay-Karte.
- Lenkrad-Rädchen zoomt die Karte (Google Maps und Apple Karten; Waze reagiert nicht darauf).
  Beide Cockpit-Ansichten (große Karte / große Tachos) gehen.
- Nach dem Verbinden startet die Karte mit dem Zoom des iPhones, und beide Ansichten teilen
  sich den Zoom, den du einstellst (neu in Beta 8). Bis Beta 7 hat sich der Mod den Zoom
  gemerkt und nachgestellt, das lag oft daneben. Mit `zoom_restore=1` in der `settings.txt`
  bekommst du das zurück, mit einem eigenen Zoom für jede Ansicht.
- Die Cockpit-Layouts *Classic*, *Dynamic* und *Performance* (S- und RS-Modelle) werden
  automatisch erkannt; etwa eine Sekunde nach einem Layoutwechsel passt die Karte dazu.
- Die Cockpit-Karte wechselt zusammen mit CarPlay auf dem MMI zwischen Tag und Nacht.
- Das iPhone wird um sein Tempolimit-Schild auf der Cockpit-Karte gebeten. Ein Tester sieht
  es mit Apple Karten bei laufender Route, neben der Abbiegekarte; Google Maps zeigte keins. Ob
  ein Schild erscheint, entscheidet die App.
- Die CarPlay-Karte bleibt im Cockpit, auch wenn das MMI etwas anderes zeigt, zum Beispiel
  Radio, Rückfahrkamera oder die Audi-Navigation.
- **Umschalten im Cockpit:** Im Cockpit-Menü *Navigation* steht die Zeile **Smartphone
  Cockpit** mit den Schaltern des Mods, siehe nächster Abschnitt.
- Die Zoomanzeige der Audi-Karte unten (Lupe, „400 m“), das Verkehrslogo links unten („TMC“)
  und das Logo der Satellitenkarte („Google“) sind ausgeblendet, solange die CarPlay-Karte
  läuft. Höhe, Straße und Kompass bleiben stehen.
- **Android Auto (per Kabel):** Google Maps erscheint ebenfalls im Cockpit, über die volle
  Breite: Pfeil in der Mitte, Abbiegekarte oben, Ankunftszeile unten, in beiden Ansichten frei
  neben den Rundinstrumenten. Das Rädchen zoomt dort nicht; Google Maps zoomt selbst. Android
  Auto ist weniger getestet als CarPlay; Rückmeldungen sind willkommen.
- **Android Auto folgt der Cockpit-Ansicht** (neu in Beta 7): Die große Karte, die Ansicht mit
  den großen Instrumenten und das kleine Fenster der Performance-Ansicht bekommen je ein eigenes
  Layout. Auf einem OPPO-Handy ist Android Auto dabei nach ein paar Ansichtswechseln auf beiden
  Bildschirmen eingefroren. Passiert dir das, trag `aa_view_insets=0` in die `settings.txt` ein:
  Dann behält die Karte ein Layout für beide Ansichten, wie in Beta 6.

## Das Menü „Smartphone Cockpit“ (neu in Beta 7)

Im Cockpit-Menü *Navigation* steht an zweiter Stelle, unter „Karte“, die Zeile **Smartphone
Cockpit**. Sie ist immer da, auch ohne Handy, und öffnet eine Liste mit allem, was der Mod
während der Fahrt schalten kann. In Beta 6 waren das zwei Zeilen mit Häkchen im Navi-Menü
selbst (*Smartphone Map* und *Turn Box on Map*). Bei deutschem MMI sind die Zeilen deutsch,
bei chinesischem chinesisch (neu in Beta 8), sonst englisch. Was nicht installiert ist, hat keine Zeile.

| Zeile | Was sie macht |
|---|---|
| **Smartphone-Karte** | Häkchen an: die Karte vom Handy im Cockpit. Häkchen aus: die Audi-Karte. |
| **Routeninfos auf Karte** | Wer die nächste Abbiegung zeigt, einer der vier Punkte unten. |
| **Zielflagge** | Audis Bild mit der Flagge kurz vor dem Ziel; gilt ab der nächsten Ankunft. |
| **Abbiege-Animation** | Die Kreuzung mit dem Pfeil kurz vor einer Abbiegung. |
| **Abbiege-Animation ab** (neu in Beta 8) | Der kleinste Abstand, ab dem sie kommt: 300, 500, 800 oder 1000 m. Bei höherem Tempo kommt sie früher. |
| **Parkkamera auto** | Die Kamera öffnet sich von selbst, wenn die Parksensoren beim langsamen Fahren kommen (CarPlay). Aus, bis du sie einschaltest. |

Die vier Punkte unter **Routeninfos auf Karte**:

| Punkt | Auf der Karte vom Handy | Auf den anderen Cockpit-Reitern |
|---|---|---|
| **Nur Handy** (so ist es ohne Einstellung) | die Abbiegekarte des Handys | Audis Kasten |
| **Handy und Audi** | Audis Kasten und CarPlays Abbiegekarte oben in der Mitte | Audis Kasten |
| **Nur Audi** | Audis Kasten; CarPlay lässt Abbiegekarte und Ankunftszeile weg | Audis Kasten |
| **Audi-Hinweis überall aus** | die Abbiegekarte des Handys | nichts |

- Jede Zeile schaltet auf der laufenden Verbindung um und bleibt über Neustarts und Updates
  erhalten. Einmal benutzt, gilt sie statt der Zeile in der `settings.txt`, bis du sie im
  Cockpit zurückschaltest.
- Das Menü schaltet aus und wieder an, was installiert ist. Um einen Teil ganz aus dem Auto
  zu nehmen, ist die `settings.txt` da (siehe unten).
- Direkt nach dem Verbinden kann CarPlays Abbiegekarte etwa eine Sekunde zu sehen sein.
- Bei Android Auto nimmt *Nur Audi* auch Googles Abbiegekarte von der Cockpit-Karte
  (`aa_arrival`, ohne Einstellung an). Das wird beim Verbinden des Handys festgelegt: Stellst du
  während der Fahrt um, wechselt die Abbiegekarte erst beim nächsten Verbinden. Mit `aa_arrival=0`
  in der `settings.txt` bleibt sie stehen, *Nur Audi* und *Handy und Audi* sehen dann gleich aus.
- Bei Android Auto bleibt mit *Nur Audi* Googles Ankunftszeile unten auf der Karte, die Karte
  bekommt die Fläche der Ansicht. `aa_arrival_line=0` in der `settings.txt` schiebt die Zeile
  unter das Cockpit; mit Route sitzt das Auto dann ganz unten.
- In der Ansicht mit den großen Rundinstrumenten zeigt eine Zeile etwa 19 Zeichen. „Smartphone
  Cockpit“ ist dort abgeschnitten, die Zeilen darunter passen.
- `cockpit_menu=0` in der `settings.txt` nimmt das Untermenü weg; dann stehen wieder die zwei
  Zeilen mit Häkchen aus Beta 6 im Navi-Menü.
- Auf Geräten der Regionen Japan, China, Korea und Taiwan sitzt das Untermenü an der Stelle von
  Audis Untermenü für den Autozoom, das diese Geräte nicht zeigen; Audis eigenes Menü für
  Warnungen bleibt. Ausprobiert in einem A6 C8 mit der Asien-Software P2873.
- Ausprobiert mit CarPlay in einem A6 C8 mit P2711 und einem S6 C8 mit P2873, mit Android Auto
  in einem Auto mit P2873.

## Anrufe im Cockpit (neu in Beta 6)

Für die Software `P2711` und `P2873`, dort ohne jede Einstellung an. Statt Audis Hinweis „Ihr
iPhone befindet sich im Apple CarPlay Modus“ funktioniert der Telefon-Reiter des Cockpits mit
CarPlay weitgehend wie mit einem Bluetooth-Telefon:

- Ein CarPlay-Anruf steht im Telefon-Reiter mit Name, Status und Dauer, ausgehend und
  eingehend.
- Bei einem eingehenden Anruf kommt Audis Anruf-Popup im Cockpit: Annehmen, Ablehnen, „Stumm
  schalten“ (Klingelton). Die Telefontaste am Lenkrad nimmt an und legt auf wie gewohnt. Nach
  dem Annehmen wechselt das Cockpit in den Telefon-Reiter.
- Während eines Anrufs beendet das Menü des Telefon-Reiters den Anruf, und „Mikrofon stumm“
  schaltet ihn stumm; das iPhone zeigt das ebenfalls an.
- In der Statusleiste stehen Empfangsbalken und Anbieter des iPhones.
- Die Anrufliste des Telefon-Reiters zeigt die letzten Anrufe des iPhones, und das Menü des Telefon-Reiters (Menütaste am Lenkrad, wie bei Bluetooth) führt zu
  „Favoriten“ mit den Favoriten des iPhones. Ein Eintrag ruft über CarPlay an, ebenso die
  Telefontaste bei offener Anrufliste.
- Nach CarPlay zeigt das Cockpit wieder das Bluetooth-Telefon, seine Listen und Audis eigene
  Favoriten.

Was es nicht kann:

- Keine Kontaktbilder. Kein Halten und Makeln (CarPlay bietet beides im Cockpit nicht an). Ein
  zweiter eingehender Anruf während eines Gesprächs erscheint nicht im Cockpit.
- iOS gibt einem Auto höchstens 12 letzte Anrufe und lässt Anrufe anderer Apps weg (zum
  Beispiel WhatsApp). FaceTime-Favoriten und Favoriten nur mit Mail-Adresse stehen nicht in der
  Liste.
- Getestet in einem A6 C8 mit P2711 und einem S6 C8 mit P2873 (Anrufe, Anrufliste und
  Favoriten). Rückmeldungen aus anderen Autos sind sehr willkommen.

## Einstellungen (freiwillig)

Eine Datei stellt alles ein. Kopiere auf der Karte `Mods/ClusterIntegration/settings.example.txt`
nach `settings.txt` im selben Ordner. Jede Einstellung ist eine Zeile mit einem `#` davor: das
`#` entfernen, den Wert setzen, speichern und die Karte wie beim Installieren noch einmal
einstecken. Die Datei erklärt jeden Wert (auf Englisch), und das Log des Installers
(`Logs/ClusterIntegration.log`) nennt, was er gelesen hat.

Eine Zeile, die auskommentiert bleibt, ändert nichts: dann gilt der Standard. Ein Update überschreibt deine
`settings.txt` nicht. Die einzelnen Dateien früherer Versionen (`enable_carplay_altscreen.txt`,
`altscreen_conf.txt`) gelten weiter; eine Zeile in `settings.txt` hat Vorrang.

### Der nächste Abbiegehinweis in Audis Kasten und im Head-up-Display

Für die Software `P2711` und `P2873`, dort ohne jede Einstellung an:

- **Der Kasten:** der nächste Abbiegehinweis des Handys in Audis eigenem Kasten neben dem
  rechten Rundinstrument, mit Pfeil, Entfernung, Straße und Ankunftszeit. Mit CarPlay und mit
  Android Auto. Er steht auf den Cockpit-Reitern ohne Karte. Solange das Cockpit die Karte vom
  Handy zeigt, macht er Platz, weil das iPhone dort seine eigene Abbiegekarte zeichnet. *Routeninfos auf Karte*
  im Cockpit-Menü ändert das während der Fahrt.
- **Head-up-Display:** Pfeil und Entfernung.
- **Flagge:** Audis Bild mit der Flagge auf den letzten 200 m vor dem Ziel.

Wer das ändern will:

| Zeile in `settings.txt` | Was sie macht |
|---|---|
| `turn_box=0` | Kein Kasten. |
| `turn_box_on_map=1` | Der Kasten auf jedem Cockpit-Reiter, auch über der Karte vom Handy (der Punkt *Nur Audi* unter *Routeninfos auf Karte* macht dasselbe während der Fahrt). |
| `hud_navigation=0` | Nichts im Head-up-Display. |
| `destination_flag=0` | Keine Flagge, der Pfeil bleibt bis zum Schluss. |

- Dafür kommt ein kleiner Haken in Audis Navigationsprogramm. Verhält sich die Audi-Navigation
  danach anders als vorher: `turn_box=0`, `hud_navigation=0` und `destination_flag=0` setzen
  und die Karte noch einmal einstecken. Dann ist der Haken wieder draußen, die CarPlay-Karte
  bleibt.
- Bisher getestet: Kasten und Flagge in einem A6 C8 mit P2711, der Pfeil im Head-up-Display in
  einem Q8 mit P2711 sowie Kasten, Pfeil und Flagge in einem S6 C8 mit P2873.
- **Asien-Software** (neu in Beta 7): Auf `MH2p_AS_AUG35_P2873` und `MH2p_AS_AUG35_P2711` gehen
  Kasten und Abbiege-Animation mit kabellosem CarPlay, ausprobiert in drei A6 C8. Der Pfeil im
  Head-up-Display kommt dort noch nicht.
- Startest du eine Route in Audis Navigation, während CarPlay führt, zeigen Audis Kasten und
  das Head-up-Display Audis Führung (das Head-up-Display neu in Beta 7, ausprobiert in einem
  Auto mit P2873).
- Die Flagge kommt, sobald das Ziel das Nächste auf der Route ist. Liegt die letzte Abbiegung
  kurz vor dem Ziel, steht sie nur ein paar Sekunden.
- **CarPlay per Kabel** (neu in Beta 8): Kasten, Abbiege-Animation, Anrufliste, Favoriten und
  Stumm gehen jetzt auch per Kabel, bisher in einem A6 C8 mit P2711 gefahren. Startet CarPlay
  per Kabel nicht, steck das Kabel noch einmal an. Passiert das öfter, trag `carplay_wired=0`
  in die `settings.txt` ein und melde es bitte: Dann gehen per Kabel wie bisher nur
  Cockpit-Karte und Anrufe.
- Solange die nächste Abbiegung 20 km oder weiter weg ist, steht die Entfernung in ganzen
  Kilometern da (neu in Beta 6; bis Beta 5 stand der Pfeil dort ohne Zahl).
- Auf anderen Softwareversionen ist das alles aus. `hud_navigation=1` zeigt dort nur den
  Straßennamen, und der Kasten bleibt weg.

### Anrufe im Cockpit

| Zeile in `settings.txt` | Was sie macht |
|---|---|
| `carplay_phone=0` | Aus: Bei CarPlay zeigt der Telefon-Reiter wieder Audis Hinweis, Audis Telefon läuft unverändert. |
| `carplay_phone_log=1` | Schreibt `carplay-phone.log` für eine Fehlermeldung (nur Anzahlen und Längen, keine Namen oder Nummern). |

### Zwei Finger auf dem MMI-Bildschirm (neu in Beta 8)

| Zeile in `settings.txt` | Was sie macht |
|---|---|
| `carplay_multitouch=0` | Aus: CarPlay bekommt wie ab Werk nur einen Finger. Ohne die Zeile gehen auf P2711 und P2873 Zoomen, Drehen und Kippen mit zwei Fingern in den Karten-Apps (ab iOS 26). |

Reagiert CarPlay nicht mehr wie gewohnt auf Berührungen, setz `carplay_multitouch=0`, steck die
Karte noch einmal ein und gib bitte Bescheid. Getestet in einem A6 C8 mit P2711 und einem S6 C8
mit P2873.

### Abbiege-Animation (neu in Beta 6)

Ohne Einstellung an, wo der Kasten oder der Pfeil im Head-up-Display an ist (Software `P2711`
und `P2873`). Ab mindestens 300 m vor einer Abbiegung zeigt Audis Kasten die Kreuzung mit Pfeil, „in
150 m“ und einem Balken, der zur Abbiegung hin leer wird, ähnlich wie bei Audis eigener
Navigation; dazwischen ist der Kasten wie gewohnt Audis. Bei Autos mit Head-up-Display steht die
Kreuzung auch dort. Dafür muss Audis eigene Navigation im Gerät sein, sonst bleibt die Animation
aus.

| Zeile in `settings.txt` | Was sie macht |
|---|---|
| `turn_animation=0` | Keine Animation, Kasten und Pfeil wie vorher. |
| `turn_animation=500` | Ab mindestens 500 m vor der Abbiegung (jede Zahl von 20 bis 5000; ohne Zeile 300). |

Neu in Beta 8: Bei höherem Tempo kommt die Animation früher, etwa 22 s vor der Abbiegung (610 m
bei 100 km/h, höchstens 1500 m), vor Ausfahrten und Gabelungen ab 96 km/h schon ab 2,1 km.
*Abbiege-Animation ab* im Cockpit-Menü ändert den kleinsten Abstand während der Fahrt.

Getestet in einem A6 C8 und einem Q8 mit P2711 (Kasten) und einem S6 C8 mit P2873
(Head-up-Display).

### CarPlay neben den Parksensoren (neu in Beta 6)

Ohne Einstellung an, für die Software `P2711` und `P2873`. Zeigt Audi nur das Bild der
Parksensoren auf der rechten Hälfte des MMI, bleibt CarPlay links stehen und bedienbar. Kamera,
Einparkhilfe und Manövrierassistent nehmen wie bisher den ganzen Bildschirm; nach dem Wechsel
von der Kamera zu den Sensoren kommt CarPlay nach 2 s zurück, und nach dem Schließen der Kamera
geht das MMI zurück zu CarPlay statt ins Hauptmenü. Die Sensoren, ihr Bild und die Warntöne
bleiben unberührt.

| Zeile in `settings.txt` | Was sie macht |
|---|---|
| `carplay_park_sensors=0` | Audis Verhalten: CarPlay macht dem Sensorbild Platz, nach der Kamera das Hauptmenü. |
| `park_auto_camera=1` | Kommen die Sensoren beim langsamen Fahren von selbst, öffnet sich die Kamera von selbst (Audis eigener Kamera-Knopf wird einmal gedrückt; das Parksteuergerät entscheidet). Zurück zu den Sensoren bleibt, bis die Parkanzeige aus ist. Seit Beta 7 auch die Rückansicht im Rückwärtsgang, siehe unten. |
| `park_reverse_view=1` | Nur die Rückansicht im Rückwärtsgang, ohne die automatische Kamera. |

**Rückansicht im Rückwärtsgang** (neu in Beta 7): Ist die automatische Kamera an
(`park_auto_camera=1` oder *Parkkamera auto* im Cockpit-Menü) und zeigt die Kamera die
Frontansicht, wird beim Einlegen des Rückwärtsgangs einmal Audis eigener Knopf für die
Rückansicht gedrückt. Schaltest du im Rückwärtsgang zurück auf vorne, bleibt das so. Nimmst
du den Rückwärtsgang heraus, kommt die Frontansicht von selbst zurück (neu in Beta 8). Warntöne und
Sensor-Popup bleiben wie gehabt.

Getestet in einem A6 C8 mit P2711. Die Rückansicht zusammen mit *Parkkamera auto* ist bisher nur
am Rechner geprüft.

### Das CarPlay-Bild

- **Karte freiräumen:** Mit `turn_box_on_map=1` sagen der Kasten und die Abbiegekarte und
  Ankunftszeile des iPhones dasselbe doppelt. `map_turn_card=0` und `map_arrival_line=0`
  lassen die Karte frei, bis du im Cockpit-Menü unter *Routeninfos auf Karte* wählst: Ab dann
  entscheidet das Menü.
- **Bild anpassen:** Verdeckt das Cockpit deines Modells einen Teil der Karten-Anzeigen des
  iPhones, dann `map_area_large` und `map_area_small` setzen (links, oben, Breite, Höhe), wie
  in der Datei beschrieben.
- **Bilder pro Sekunde** (neu in Beta 8): Das iPhone wird um bis zu 60 statt 30 gebeten. Ruckelt
  eine Karte oder wird das MMI langsam, bringt `map_max_fps=30` den alten Wert zurück.
- **Bild endet zu früh:** `cockpit_size=1920x722`. Beim Audi Q3 setzt der Installer das von
  selbst, dort braucht es keine Zeile.

## Rückmeldung

Am meisten helfen:

- Fotos vom Cockpit.
- Der Ordner `Logs` von der Karte, vor allem `ClusterIntegration.log` und
  `altscreen-sessions.log`, mit Kasten oder Head-up-Display auch `hud-feed.log`, bei Anrufen im
  Cockpit `carplay-phone.log` (vorher `carplay_phone_log=1` setzen). Bitte vor dem
  Verschicken durchsehen, die erste Datei enthält Daten über dein MMI. Das Auto kopiert seine
  Logs immer dann auf die Karte, wenn sie eingesteckt wird; bei einem Problem während der
  Fahrt die Karte danach also noch einmal einstecken.
- Kurz beschreiben: Auto, MMI-Version, Handy und dessen Softwareversion und was passiert oder
  nicht passiert.

Falls das Cockpit nach dem Verbinden länger als ein paar Sekunden die Audi-Karte zeigt, obwohl
CarPlay läuft: bitte Bescheid geben, wie lange es gedauert hat.

## Wieder entfernen

- **Nur die CarPlay-Karte abschalten:** `carplay_map=0` in `settings.txt`, dann die Karte wie
  bei der Installation noch einmal einstecken. Mit der Karte gehen auch die Abbiegehinweise von
  CarPlay in Kasten und Head-up-Display und die Anrufliste. Fehlen auf der SD-Karte sowohl die
  Zeile `carplay_map=1` als auch die Datei `enable_carplay_altscreen.txt`, baut der Installer die
  CarPlay-Karte ebenfalls aus und sagt das am Ende des Logs (`NOTE:`).
- **Nur Kasten, Head-up-Display oder Flagge abschalten:** `turn_box=0`, `hud_navigation=0`
  oder `destination_flag=0` in `settings.txt`, dann die Karte noch einmal einstecken.
- **Nur die Anrufe im Cockpit abschalten:** `carplay_phone=0` in `settings.txt`, dann die Karte
  noch einmal einstecken.
- **Alles entfernen:** im Ordner `Mods/ClusterIntegration` eine leere Datei `uninstall.txt`
  anlegen und die Karte noch einmal einstecken. Danach ist das MMI wieder im
  Auslieferungszustand, was diesen Mod angeht. NavCompassIgnore bleibt installiert; wer ihn
  auch loswerden will, legt zusätzlich in `Mods/NavCompassIgnore` eine `uninstall.txt` an
  (nicht, wenn er schon vorher drauf war).

Kostenlos, nicht für den Verkauf (CC BY-NC-SA 4.0 bzw. GPL-3.0). NavCompassIgnore und das
MH2p SD ModKit sind von LawPaul (https://github.com/LawPaul), CC BY-NC-SA 4.0. Das ModKit liegt
unverändert bei, in NavCompassIgnore sind zwei Klassen geändert (Siri).

- Download (neueste Version): https://github.com/CrEaK/mh2p-cluster/releases
- Fehler und Fragen: https://github.com/CrEaK/mh2p-cluster/issues
- Projektseite und getestete Fahrzeuge: https://github.com/CrEaK/mh2p-cluster
