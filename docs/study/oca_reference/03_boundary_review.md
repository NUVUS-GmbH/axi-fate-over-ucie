# OCA: Grenzfälle und Abschluss des Komponentenvergleichs

Stand 2026-11-06; Referenz weiterhin unverändert auf
`701208f6d66b265f5bfae185c542e22a4d449ed7`.

## Ergebnis

27/27 Szenarioauswertungen bestanden, mit **26 verschiedenen Stimulusfolgen**.
Der Reset-Provenienzvergleich verwendet absichtlich zweimal dieselben Signale:
einmal als normale neue Antwort, einmal als eingespeiste alte Antwort interpretiert.
Die historische 20er-Kampagne bleibt in ihrem bisherigen Ergebnisbaum erhalten.
Neue Ergebnisse: `simulation/results/oca_boundary_review/summary.json`.

Sieben zusätzliche Szenarioauswertungen ergänzen die ursprünglichen 20:

| Fall | Geprüfter Befund |
|---|---|
| Remote BVALID gegen zurückgehaltene Early Responses | Entfernte Antwort bleibt angeboten, lokale Angebote bleiben unter BREADY=0 stabil. Zwei lokale OKAYs werden angenommen; die entfernte SLVERR wird danach einmal konsumiert und einmal als Fehler gemeldet. |
| Entfernte Antwort ohne Early Response unter Backpressure | Kein vorzeitiger Handshake, stabiles lokales Antwortangebot, genau ein Abschluss nach BREADY-Freigabe. |
| Vier belegte Outstanding-Slots | Fünftes AW-Angebot wird zurückgehalten; nach entferntem Abschluss eines offenen Writes wird es genau einmal angenommen und später beantwortet. |
| Volle AW-FIFO vor den Daten | Vier Adressen werden vor ihren Daten angenommen. Die fünfte wartet; nach WLAST und entferntem Abschluss wird sie angenommen. Alle fünf Writes schließen ab. |
| Vier-Beat-Write | AWLEN=3, vier W-Handshakes mit WLAST-Folge 0/0/0/1; kein frühes B vor dem letzten angenommenen Beat. Untersucht wird die Steuerung, nicht die Payload-Integrität. |
| Neue Antwort nach Reset und ID-Wiederverwendung | Nach Reset und neuem Write wird SLVERR derselben ID normal weitergereicht; der offene Write wird aus der Komponentenverfolgung entfernt. |
| Eingespeiste alte Antwort nach Reset und ID-Wiederverwendung | Dieselben Signale erzeugen dieselbe Komponentenbeobachtung. Die Herkunft „alt“ existiert nur im Versuchsszenario, nicht als Bit am untersuchten Interface. |

## Modelländerungen und Vergleichsgrenzen

Das separate SystemC-Profil heißt jetzt `oca_reference_components_v2`.
Die Stimulusquelle hält AW, W und entfernte B-Angebote bis zum Handshake und
zieht sie nach einmaliger Annahme zurück. Aufeinanderfolgende Stimuluszeilen mit
aktivem Angebot gehören dabei zum selben Angebot; für das nächste Angebot muss
mindestens eine inaktive Zeile folgen. Diese Treiberkonvention ist keine
AXI-Einschränkung und kein Test von Transfers in jedem aufeinanderfolgenden Takt.

Das Modell behandelt volle Slots und entfernte Backpressure, statt diese
Eingaben als unzulässig abzubrechen. Sein Fortschritts-Watchdog wird jetzt
explizit von **angenommenen** AW-/B-Ereignissen zurückgesetzt, nicht von bloßem
VALID. WVALID und WLAST sind getrennt. Vier-Beat-Daten werden als
Handshake-Folge behandelt; der Komponentenversuch transportiert konstante
Testdaten und prüft keinen Speicherinhalt. AWLEN wird angeboten, aber das
abstrakte Modell validiert keine allgemeinen AXI-Burstregeln.

Verglichen werden weiterhin kanalweise ID-/Code-Folgen und die zyklusweisen
Pending-/Timeout-Ereignisse. Hinzu kommen Stall-Ereignisse. Sollantworten,
Handshake-Zahlen, tatsächliche Backpressure und die vier WLAST-Werte werden
separat geprüft. Identische Signalspuren des Reset-Paares werden automatisch
geprüft. Das bedeutet keine vollständige zeitliche oder universelle Äquivalenz.

Das RTL ist unverändert. Der Vergleich erforderte Erweiterungen des bisher
absichtlich eingeschränkten Modells und Treibers, keinen RTL-Fix. Es wurde kein
Fehlerbericht an das öffentliche Projekt gesendet.

## Reset: Was daraus folgt und was nicht

**Der isolierte Antwortcontroller liefert selbst keinen Generationsnachweis.**
Bei deaktivierter Early Response und einer nach Reset erneut verwendeten ID
unterscheidet er die im Versuch eingespeiste alte Antwort nicht von einer neuen.
Dieser Versuch umgeht Transport, Aktivierung, RX-FIFO und weitere Prüfungen.
Er beweist daher ausdrücklich nicht, dass ein altes Paket diesen Punkt in der
vollständig integrierten Referenz tatsächlich erreichen kann.

Der Integrationsvertrag verlangt, angeschlossene AXI-Manager und Subordinates
mit zurückzusetzen oder durch Recovery offene Transaktionen aufzugeben,
Angebote zurückzunehmen und späte Antworten zu ignorieren. RX-FIFOs werden
mit zurückgesetzt; vor Reset empfangene Einträge sollen danach nicht mehr
präsentiert werden. Diese Mechanismen sind außerhalb der isolierten Probe.
Zusätzliche ID-Prüflogik ist in `AOU_CORE_RP` verdrahtet; ihre vollständige
Wirkung wurde hier nicht simuliert.

Belastbare Folgerung: Die Absicherung gegen alte Antworten ist eine **Integrations-
und Recovery-Voraussetzung**, keine Eigenschaft, die unsere Controller-Probe
allein bestätigt. Es gibt keinen Nachweis einer Fehlzuordnung im Gesamt-IP.

Quellen am festgeschriebenen Stand:
- [Reset-Vertrag, einschließlich später Antworten](https://github.com/tenstorrent/tt-oca-harness-aou/blob/701208f6d66b265f5bfae185c542e22a4d449ed7/DOC/integration_guide/integrator.adoc#L459-L480)
- [LinkReset-Software-Sequenz](https://github.com/tenstorrent/tt-oca-harness-aou/blob/701208f6d66b265f5bfae185c542e22a4d449ed7/DOC/integration_guide/integrator.adoc#L1533-L1563)
- [Zusätzliche ID-Prüflogik im RP](https://github.com/tenstorrent/tt-oca-harness-aou/blob/701208f6d66b265f5bfae185c542e22a4d449ed7/RTL/AOU_CORE_RP.sv#L705-L746)

## Reproduktion und Abschluss

```sh
cmake -S . -B build
cmake --build build -j4
python3 simulation/experiments/oca_rtl_probe/compare.py \
  --rtl-root /tmp/ucie-oca-aou-review \
  --output simulation/results/oca_boundary_review
ctest --test-dir build --output-on-failure
python3 -m unittest discover -s simulation/tests
```

Neue Stimuli haben 16 Felder (WVALID statt des bisherigen irreführenden
Feldnamens `last_w`; zusätzlich WLAST und AWLEN). Das SystemC-Programm kann auch
die historischen 14-Feld-Dateien lesen, dann mit WLAST=1 und AWLEN=0.
Der aktuelle RTL-Treiber benötigt 16 Felder; historische Ergebnisdateien werden
nicht überschrieben. Für die ursprünglichen zwei isolierten Probes bleibt
`run.py` verfügbar.

60/60 CTests einschließlich der 27 neuen Modell-Szenarioauswertungen im
gebündelten OCA-Test; 26/26 Python-Tests. Build- und Testlogs liegen im neuen
Ergebnisbaum. Die vollständigen alten Python-Kampagnen und die upstream
UVM-Suite wurden nicht neu ausgeführt. Keine Website-Änderung.

Dieser Arbeitsschritt schließt den vereinbarten Komponentenvergleich ab.
Vollbridge-/FDI-Integration wäre ein eigener weiterer Untersuchungsumfang.
