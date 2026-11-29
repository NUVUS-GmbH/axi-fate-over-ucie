# OCA-Komponentenprofil: RTL und SystemC im Vergleich

2026-11-06. Anschluss an die erste Referenzprüfung. Referenz unverändert:
`tenstorrent/tt-oca-harness-aou@701208f6d66b265f5bfae185c542e22a4d449ed7`.

## Ergebnis und Bedeutung

**20/20 gemeinsame Szenarien bestehen im unveränderten RTL und im neuen,
separaten SystemC-Profil `oca_reference_components_v1`.** Geprüft werden der
Early-Response-Controller einschließlich seiner FIFO-/Tabellenlogik und seines
Write-Watchdogs. Das Modell läuft im SystemC-Scheduler mit einem experimentellen
10-ns-Takt; es verwendet weder die V0.5-Bridge-Policy noch deren Klassifikator.

Das ist ein konkreter Implementierungsvergleich von Komponenten, keine
Integration von `AOU_TOP` in unseren UCIe-Link und keine Vollbridge-Verifikation.
Der zweite Repository-Link (AoU-RTL) ist die ausführbare Referenz; der gesamte
OCA-Harness wird hierfür nicht benötigt.

### Was jetzt zusätzlich belegt ist

- **Early Response ist konfigurationsabhängig.** Ausgeschaltet oder bei
  nicht-bufferable Writes wird die entfernte B-Antwort weitergereicht. `ALWAYS`
  erlaubt Early Response für nicht-bufferable Writes; AWLOCK verhindert sie
  auch dann. Der EXOKAY-Test untersucht nur die Antwortweiterleitung, keinen
  Exclusive-Monitor.
- **Lokales OKAY schließt die entfernte Verfolgung nicht ab.** Im zentralen Fall
  kommt lokales OKAY in Zyklus 8, entferntes SLVERR in Zyklus 30. Dann wird das
  Fehlerereignis gemeldet, ohne zweite lokale B-Antwort. Pending endet erst mit
  der entfernten Antwort. Ein lokales OKAY wird im Modell ausdrücklich mit
  `effect_knowledge=INDETERMINATE` protokolliert.
- **Backpressure hält die lokale Antwort stabil.** ID und Code werden bei
  zurückgehaltenem BREADY über mehrere Takte geprüft; der Handshake erfolgt
  erst nach Freigabe. Reset während dieser Phase entfernt das Angebot ohne
  synthetischen Fehlerabschluss.
- **Die ID-Reihenfolge ist sichtbar.** Ein jüngerer Early-Response-Write wartet
  auf die ältere, nicht früh beantwortete Transaktion derselben ID. Eine
  andere ID kann diese blockierte ID passieren. Zwei entfernte Antworten
  unterschiedlicher IDs wurden auch in umgekehrter Reihenfolge geprüft.
- **Der letzte W-Beat ist Voraussetzung der Early Response.** Bei verzögertem
  letzten Beat kommt vorher kein lokales OKAY. Das ist kein Nachweis, dass die
  gesamte Bridge store-and-forward arbeitet: AW/W werden an dieser Komponente
  bereits weitergereicht.
- **Reset beendet die Komponentenverfolgung ohne Ersatzantwort.** Geprüft vor
  dem lokalen Angebot, nach angenommenem OKAY und während BREADY-Backpressure.
  Ein Speicherziel ist nicht enthalten; ob bereits ein Effekt erfolgte, wird
  damit weder gemessen noch rückgängig gemacht.
- **Watchdog bleibt ein Fortschrittsalarm.** AW bzw. entfernte B-Handshakes
  verschieben ihn; lokales OKAY leert Pending nicht. Ohne weitere entfernte
  Antwort löst er einmalig aus. Reset reaktiviert ihn. Auch bei deaktivierter
  Early Response erzeugt sein Timeout keine synthetische B-Antwort.

## Vergleichsvertrag

Jeder Fall verwendet dieselbe gespeicherte Folge von Eingabewerten für RTL und
SystemC. Der RTL-Testbench prüft, dass geplante AW-, W- und entfernte B-Ereignisse
tatsächlich angenommen werden. Beide Ausgaben werden gegen unabhängig in der
Kampagne hinterlegte Soll-Antworten, Fehlerzahlen und Endzustände geprüft.

Zusätzlich werden pro Ereignisart die Folgen von ID und Antwortcode verglichen:
RESET, AW, W, lokale B-Annahme, entfernte B-Annahme, Fehler und Timeout. Pending
(`DONE`) und Timeout werden in jedem Stimuluszyklus verglichen. Antwortangebote
unter BREADY-Backpressure müssen stabil bleiben. Für nicht frühe Antworten ist
der gleichzeitige entfernte Handshake erforderlich; ausgewählte frühe Antworten
müssen dem entfernten Handshake vorausgehen.

Der Bericht speichert außerdem die B-Handshake-Zyklen und deren Gleichheit.
Die Freigabebedingung ist **keine vollständige zeitliche Trace-Äquivalenz**.
Die Ereignisfolgen werden kanalweise verglichen; beliebige kanalübergreifende
Reihenfolgen und interne Pipelinezustände sind dadurch nicht abgedeckt.
Zyklus 0 bezeichnet jeweils die erste Stimuluszeile; absolute Startphasen der
beiden Scheduler werden nicht gleichgesetzt. Der 10-ns-Takt ist kein Produktwert.

## Umfang und bewusste Grenzen

Vier Outstanding-Slots, 32-bit-W-Daten, 4-bit-ID, ein RP; die Tests verwenden
Single-Beat-Writes. Der SystemC-Teil abstrahiert den Antwortcontroller auf
Transaktionsebene. Er ist kein RTL-Port und bildet nicht jede interne
Arbitrationsentscheidung ab. Geplante entfernte Antworten sind in diesen
Szenarien sofort annehmbar. Dauerhaft anliegende entfernte BVALIDs unter
konkurrierenden frühen Antworten, FIFO-Vollzustände, Multi-Beat-Bursts und
Konfigurationswechsel bei offenen Writes sind noch nicht verglichen.

Reset wird am Komponenten-Resetpin geprüft; die APB-Software-Reset-Sequenz,
CSR-W1C und Interrupt-Masken werden nicht dynamisch getestet. Ein verspätetes
Remote-Paket nach Reset ist kein ausgeführter Fall. FDI, CRC, Flit-Cancel,
Credits, Replay, Target-Speicher und vollständige UVM bleiben außerhalb dieses
Vergleichs. Es gibt deshalb keine Aussage über Remote-Commit-Zahl oder eine
kommerziell eingesetzte Bridge.

Auch bei einer entfernten Erfolgsmeldung bleibt das Wirkungswissen im neuen
Profil konservativ unbestimmt: Ein zusätzlich verifizierter Target-Vertrag ist
hier nicht hinterlegt. Das Profil liest keine Ground Truth. Bestehende
V0.5-/AXIS-/AXI5-Verträge werden nicht umgedeutet oder geändert.

## Dateien und Reproduktion

- `src/oca/reference_profile.hpp/.cpp`: separater SystemC-Prozess und Policy.
- `src/oca/main.cpp`: ausführbares Programm `oca_profile_sim`.
- `simulation/experiments/oca_rtl_probe/scenario_tb.sv`: externe RTL-Testbench.
- `simulation/experiments/oca_rtl_probe/compare.py`: Stimuli, Sollwerte,
  RTL-/SystemC-Ausführung und Vergleich.
- `simulation/experiments/oca_rtl_probe/test_model.py`: dieselben 20
  Policy-Verträge als CTest, ohne externes RTL lauffähig.
- `simulation/results/oca_profile_comparison/`: Eingaben, beide Traces,
  Compilerlog, Hashes und `summary.json`.

```sh
cmake -S . -B build
cmake --build build -j4
python3 simulation/experiments/oca_rtl_probe/compare.py \
  --rtl-root /tmp/ucie-oca-aou-review \
  --model build/oca_profile_sim \
  --output simulation/results/oca_profile_comparison
ctest --test-dir build --output-on-failure
python3 -m unittest discover -s simulation/tests
```

Der externe Checkout muss sauber auf dem oben genannten Commit stehen.
Werkzeuge: Verilator 5.054 und SystemC 3.0.2. Frische Regression: **60/60 CTests**
(eins davon bündelt die 20 neuen Modellfälle), **26/26 Python-Tests**.
Die 20 Differenzfälle sind keine zusätzlichen 40 unabhängigen Testfälle.
Die alten zehn RTL-Prüfaussagen und ihr Ergebnisbaum bleiben erhalten.
Die bisherigen großen Python-Kampagnen wurden in diesem Schritt nicht erneut
vollständig ausgeführt; CTest prüft die dort eingetragenen bestehenden Fälle.

Quellen und ursprüngliche statische Einordnung stehen in
[01_reference_review.md](01_reference_review.md), jeweils mit festgeschriebenen
GitHub-Links. Website, historische Resultatbäume und bestehende Simulationspfade
wurden durch diese Erweiterung nicht geändert. Kein Commit, Push oder Versand.
