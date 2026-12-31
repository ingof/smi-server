# V2: Fenster-SVG für die Web-Bedienoberfläche

Die kleine SVG-Vorschau wird vor den Rolladen-Bedientasten angezeigt. Jede Drive-Position
wird aus `/SmiStatus` aktualisiert; die Darstellung benutzt eigene Lamellenobjekte.

## Standort für Sonnenstand (optional)

In der bestehenden `[interface:0]`-Sektion geografische Dezimalgrade ergänzen. Aktuell gibt es nur `interface:0`; `interface:1` und `interface:2` bleiben für eine spätere Trennung von Web und MQTT reserviert. Die bisherige Schreibweise `[interface]` wird aus Kompatibilitätsgründen weiterhin akzeptiert:

```ini
[interface:0]
# Beispielstandort: Domplatz Münster
latitude=51.96250
longitude=7.62556
```

Das Beispiel verwendet den **Domplatz in Münster** (51,96250° N, 7,62556° O).
Für eine echte Installation müssen die Koordinaten durch den jeweiligen
Standort ersetzt werden, beispielsweise die eigenen Koordinaten in Altenberge. Die Zeitzone des Browsers spielt keine Rolle;
die astronomische Berechnung verwendet die aktuelle UTC-Zeit.

Solange eine oder beide Koordinaten fehlen, wird **keine Sonne angezeigt**.
Himmel, Gras, Hecke und Rollladen funktionieren trotzdem.

## Wiederverwendbare Layouts

```ini
[windowStyle:1]
name=Einzelfenster
width=normal
type=window
wings=1
wallColor=FFFFFF

[windowStyle:2]
name=Doppelfenster
width=normal
type=window
wings=2
wallColor=F4F4F4

[windowStyle:3]
name=Schmales Fenster
width=narrow
type=window
wings=1

[windowStyle:4]
name=Einfachtuer
width=normal
type=door
wings=1

[windowStyle:5]
name=Doppeltuer
width=normal
type=door
wings=2

[drive:00]
name=Wohnzimmer
windowStyle=1
direction=180

[drive:01]
name=Erker rechts
windowStyle=3
direction=225
```

`windowStyle` ist optional; Standard ist Style 1.
Es stehen 16 Style-Sektionen zur Verfügung. Zulässige Breiten:
`narrow`, `normal`, `wide`. `type` ist `window` oder `door`;
`wings` ist 1 oder 2. `wallColor` ist die Wandfarbe als sechsstelliger RGB-Hexwert **ohne `#`**, zum Beispiel `FFFFFF` für Weiß oder `F4F4F4` für Hellgrau. Ohne Angabe ist die Wand weiß und erhält einen dezenten hellgrauen Rand. `direction` ist der Fensterazimut in Grad
(0° Nord, 90° Ost, 180° Süd, 270° West); für Erkerfenster die
abweichende Ausrichtung je Drive setzen.

## Darstellung

- Kleine SVG-Icons; Breite/Höhe fest, Layoutgeometrie variiert.
- Sonne liegt vor dem SVG-Himmel und hinter Gras, Hecke, Fensterrahmen und Lamellen.
- Individuelle Berechnung des Sonnenwinkels je Fenster. Sonne außerhalb des
  sichtbaren Ausschnitts oder hinter dem Fenster wird ausgeblendet.
- Taghimmel und Nachthimmel verwenden ruhige, einfarbige SVG-Farben; nur der
  Sonnenlichtschein und das Gras können einen SVG-Farbverlauf erhalten.
  SVG unterstützt `<linearGradient>` und `<radialGradient>` ohne zusätzliche Bilddateien.
- Eine spätere fotorealistische Hecke als WebP/PNG wäre möglich, ist aber für
  die kompakte, offline nutzbare V2-Darstellung nicht notwendig.

Die große Raum-/openHAB-Ansicht mit eigener Sonnenübersicht ist V3:
https://github.com/ingof/smi-server/issues/3

## Weboberfläche und STOP

- Oben rechts hinter **SMI Control** befindet sich ein 3-Stufen-Umschalter: **Auto / Hell / Dunkel**. Auto verwendet die Systemeinstellung (`prefers-color-scheme`). Die Wahl wird pro Browser über `localStorage` gespeichert.
- Nach einem **STOP** über Web oder MQTT plant der SMI-Server für den betroffenen Motor sofort eine echte Positionsabfrage ein. Bei Gruppen-STOP werden die zur Gruppenmaske gehörenden Motoren einzeln abgefragt. **Keine Position wird geraten**; die Darstellung übernimmt erst die empfangene Position.
- Die Weboberfläche fragt `/SmiStatus` alle 600 ms ab. MQTT-Publikationen erfolgen beim tatsächlichen Positions-Update.
- Ohne erfolgreiche SMI-Positionsantwort ist eine aktualisierte Position nicht garantiert. Die SMI-Busabfragen laufen nacheinander, daher dauern Gruppenabfragen länger als Einzelmotoren.

## Kompakte Bedienansicht – Bedienoptionen

- **Zoom:** Auswahl von 50 %, 64 %, 75 %, 85 %, 100 %, 110 %, 125 % und 150 % oben rechts. Beim ersten Aufruf auf schmalen Mobilbrowsern voreingestellt 64 %, ansonsten 100 %. Der Browser speichert die Auswahl lokal pro Webserver-Adresse und behält sie bei Seitenneuladungen.
- **Wände aus:** Blendet nur die äußeren Wandflächen und den dezenten Icon-Rand aus; Fensterrahmen, Lamellen und Landschaft bleiben sichtbar. Die Wahl wird ebenso lokal gespeichert.
- **Gruppe ohne Einzelposition:** Neutrales schwarz-weißes Doppelfenster mit ungefähr 35 % geschlossenem Rollladen, statt gestricheltem Platzhalter; keine fiktive Istposition.
- **Himmelsfarbe:** Tagsüber einfarbiges helles Türkis (`#B9FFFE`, entsprechend den Lüftungsschlitzen), auch bei niedrigem Sonnenstand. Nachts dunkles Blaugrau.
