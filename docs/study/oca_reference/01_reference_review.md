# Erste RTL-Untersuchung der Tenstorrent-AoU-Referenz

Stand: 2026-11-06. Untersucht wurde `tt-oca-harness-aou` auf Commit
`701208f6d66b265f5bfae185c542e22a4d449ed7`. Die Referenz liefert konkrete,
prüfbare Bridge-Mechanismen. Sie ist weder Torstens V0.5-Konfiguration noch
Nachweis für ein kommerzielles UCIe-IP.

## Ergebnis

Zwei unveränderte RTL-Komponenten wurden mit eigenen isolierten Testbenches
unter Verilator 5.054 ausgeführt: **10 Prüfaussagen bestanden** (8 Watchdog,
2 Early Response). Das sind keine zehn vollständigen Systemtests. Die übrigen
Aussagen unten beruhen auf Quelltext- und Dokumentprüfung.

| Mechanismus | Referenzbefund | Konsequenz für unser Modell |
|---|---|---|
| Early Response | Bei aktivierter Funktion, bufferable Write und ohne AWLOCK wird lokal OKAY angeboten, bevor eine entfernte B-Antwort vorliegt. Im Test folgt entfernt SLVERR; ein separates Fehlersignal wird gesetzt, ohne zweite lokale B-Antwort. | Lokaler Protokollabschluss und Remote-Wirkungswissen müssen getrennt bleiben. OKAY allein genügt in dieser Betriebsart nicht als Wirkungsnachweis. |
| Watchdog | Zählt Zyklen ohne AW-/entfernten B-Fortschritt, solange Writes offen sind. Fortschritt setzt den Timer zurück. Nach Auslösung einmalig bis Reset; Enable-Toggle reicht nicht. | Kein Transaktionsalter-Timer wie unser V0.5-Bridge-Watchdog. Fortlaufende andere Writes können den Alarm verzögern. Das ist zunächst eine unterschiedliche Überwachungsdefinition. |
| Timeout-Ausgang | Die isolierte Watchdog-Komponente gibt ein Fehlerereignis aus; sie besitzt keinen AXI-Response-Ausgang. Die Integrationsdokumentation beschreibt den Interrupt. | Daraus folgt kein automatisches SLVERR und kein Remote-Cancel. Unsere lokale SLVERR-Policy ist nicht durch diesen RTL-Block bestätigt. |
| Software-Reset | Laut Integrationsvertrag gehen offene und gepufferte AXI-Transaktionen ohne Fehlerantwort verloren; die AXI-Protokollkontinuität ist über Reset nicht erhalten. Software bzw. angeschlossene Endpunkte müssen sich erholen. | Ein Profil dieser Referenz darf bei Reset nicht pauschal unsere lokalen Fehlerabschlüsse unterstellen. Das Löschen von Bridge-Zustand beweist kein Rückgängigmachen bereits erfolgter Target-Wirkungen. |
| Credits | Die Dokumentation beschreibt AoU-`MsgCredit` und deren Bindung an das Flit-Cancel-Fenster. | AoU-Nachrichtencredits getrennt von UCIe-Adapter-/Transportcredits untersuchen. Kein Beleg für unsere generische Ein-Credit-pro-Flit-Annahme. |

Early Response und Watchdog sind laut Registerbeschreibung im Reset deaktiviert.
Der Early-Response-Test schaltet die Funktion ausdrücklich ein. Er modelliert
keinen Speicher und misst keinen Remote-Commit; gemessen werden lokale und
entfernte B-Handshakes sowie der Fehlerausgang.

## Ausgeführte Prüfaussagen

Watchdog: deaktiviert; keine offenen Writes; Timeout bei offenem Write ohne
Fortschritt; Enable-Toggle reaktiviert nicht; AW-Fortschritt verschiebt Timeout;
Timeout nach Ende des AW-Fortschritts; B-Fortschritt verschiebt Timeout;
Reset reaktiviert den Watchdog. Pending-Zähler und Handshake-Ereignisse werden
hier direkt eingespeist: kein Test eines vollständigen AXI-Transaktionsverlaufs.

Early Response: genau ein lokales OKAY, während die entfernte Antwort fehlt und
`BRESP_DONE` noch falsch ist; späteres entferntes SLVERR führt zu genau einem
Fehlerereignis, keinem zweiten lokalen Abschluss und leerem Pending-Zustand.

Nicht dynamisch geprüft: Reset bei Remote-Commit, CSR-W1C, Interrupt-Maskierung,
mehrere IDs, Vollbridge, FDI, Half-Flit-Cancel, Replay, Credit-Lebenszyklus und
AXI5/AXI-Stream. Der Harness wurde als Integrationskontext gesichtet; ausgeführt
wurden ausschließlich die beiden AoU-Komponenten.

## Reproduktion

Benötigt Python 3, Git und Verilator mit Timing-Unterstützung (hier 5.054):

```sh
git clone https://github.com/tenstorrent/tt-oca-harness-aou.git /tmp/ucie-oca-aou-review
git -C /tmp/ucie-oca-aou-review checkout 701208f6d66b265f5bfae185c542e22a4d449ed7
python3 simulation/experiments/oca_rtl_probe/run.py \
  --rtl-root /tmp/ucie-oca-aou-review \
  --output simulation/results/oca_reference_review
```

Der Runner verlangt den angegebenen Commit und einen sauberen externen Checkout.
Er speichert Dateihashes, Toolversion, Compilerlogs, Prüfaussagen und Exitcodes.
Die RTL-Dateien werden weder verändert noch in unser Repository kopiert.
Ergebnis: `simulation/results/oca_reference_review/summary.json`.

Icarus Verilog 13.0 führte den Watchdog aus, scheiterte jedoch beim Elaborieren
der gepackten Tabellenarrays der Early-Response-Komponente (Compilerabbruch).
Daher wurden beide Probes mit Verilator reproduziert. Das ist kein DUT-Fehler.
Die offizielle UVM-Suite wurde nicht ausgeführt: `make check-config` fand die
noch nicht eingerichteten `ocah_lib`-Abhängigkeiten nicht. Keine Aussage über
bestehende oder fehlschlagende upstream UVM-Tests wird daraus abgeleitet.

## Abgrenzung und nächste Umsetzung

Die vorhandenen SystemC-Profile bleiben unverändert. Insbesondere beruht
`classify_effect()` in `src/common/classify.cpp` für unpoisoned OKAY auf einem
expliziten Endpoint-Vertrag. Für ein neues OCA-Early-Response-Profil ist dieser
Vertrag nicht gegeben: lokale Completion bleibt sichtbar, Remote-Wirkungswissen
bleibt ohne geeignetes Abschlusszeugnis unbestimmt. Das ist eine Profilgrenze,
kein Anlass, historische Messungen nachträglich umzudeuten.

Der nächste sinnvolle Vergleich ist ein **separates OCA-Profil** mit explizitem
Early-Response-Schalter, Fortschritts-Watchdog und Reset ohne synthetische
Fehlerantwort. Zuerst sollten die Probes um deaktivierte Early Response,
Backpressure, mehrere IDs und Reset erweitert werden; danach dieselben
beobachtbaren Fälle im Modell vergleichen. Vollständiges FDI-/Replay-Verhalten
braucht zusätzliche Integration und ist mit diesen Komponenten nicht bewiesen.
Für diesen ersten Schritt waren weder kommerzielle Bridge-IP noch private
Databooks erforderlich. Die öffentliche Referenz ersetzt diese Quellen für
kundenspezifische Aussagen aber nicht.

## Quellen (festgeschriebener Stand)

- [README: Schnittstellen, AoU-Versionen, Evaluation-Status](https://github.com/tenstorrent/tt-oca-harness-aou/blob/701208f6d66b265f5bfae185c542e22a4d449ed7/README.md)
- [Early-Response-Controller](https://github.com/tenstorrent/tt-oca-harness-aou/blob/701208f6d66b265f5bfae185c542e22a4d449ed7/RTL/AOU_EARLY_BRESP_CTRL_AWCACHE.sv)
- [Watchdog-RTL](https://github.com/tenstorrent/tt-oca-harness-aou/blob/701208f6d66b265f5bfae185c542e22a4d449ed7/RTL/AOU_WRITE_TRANS_WDT.sv)
- [Registerbeschreibung](https://github.com/tenstorrent/tt-oca-harness-aou/blob/701208f6d66b265f5bfae185c542e22a4d449ed7/csr/aou-core.rdl)
- [Interrupts und Watchdog](https://github.com/tenstorrent/tt-oca-harness-aou/blob/701208f6d66b265f5bfae185c542e22a4d449ed7/DOC/integration_guide/integrator.adoc#L1254-L1273)
- [Reset-Vertrag](https://github.com/tenstorrent/tt-oca-harness-aou/blob/701208f6d66b265f5bfae185c542e22a4d449ed7/DOC/integration_guide/integrator.adoc#L1533-L1560)
- [AoU-Credits](https://github.com/tenstorrent/tt-oca-harness-aou/blob/701208f6d66b265f5bfae185c542e22a4d449ed7/DOC/integration_guide/integrator.adoc#L1335-L1353)
