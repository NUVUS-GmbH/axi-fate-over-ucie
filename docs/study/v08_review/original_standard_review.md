# V0.8: Prüfung gegen die Originalstandards

Stand: 9. November 2026. Prüfgegenstand: **UCIe-S AXI zu AXI Fehlerspezifikation, Entwurf V0.8, 30.10.2026**, 24 Seiten.

**Ergebnis:** Der Entwurf enthält eine brauchbare Trennung von Fehlererkennung, lokalem AXI-Abschluss und Software-Reaktion. Vor einer Umsetzung müssen jedoch insbesondere die FDI-Cancel-Semantik, das Credit-Protokoll und die Lebensdauer der ID-Zuordnung präzisiert werden. CRC-Abdeckung und Cancel-Zeitpunkt sind bereits im öffentlichen Original festgelegt und benötigen keine Klärung im Synopsys-Databook. Die gemeinsame ID-Tabelle allein garantiert dagegen noch keine korrekte Exclusive-Sequenz.

Die 15 Befunde in `findings.csv` sind **nicht 15 nachgewiesene Normverstöße**: Sie unterscheiden widersprechende Normaussagen, fehlende Entwurfsbedingungen, Projektentscheidungen und eine Rechenpräzisierung. Die Prüfung umfasst den gesamten Entwurf als Lektüre und gezielt die dazu relevanten Originalabschnitte. Sie ist keine vollständige Prüfung sämtlicher Anforderungen beider UCIe-Revisionen, keine RTL-Verifikation und keine Freigabe eines kommerziellen Controllers. Es wurden keine neuen Simulationen ausgeführt.

## Quellen und Nachweisgrenze

Alle Seitenangaben unten sind **PDF-Seiten, ab 1 gezählt**; bei UCIe stimmen sie mit der gedruckten Seitennummer überein. Fundstellen beziehen sich auf die lokal vorhandenen Originaldokumente, nicht auf frühere Simulationsberichte oder Modellimplementierungen.

| Kürzel | Tatsächlicher Dokumentstand | Verwendung |
|---|---|---|
| U2 | UCIe 2.0, Version 1.0, 6. August 2024 | Format, CRC, Retry, FDI, Linkzustände |
| U3 | UCIe 3.0, Version 1.0, 5. August 2025 | Gegenprüfung derselben Kernaussagen |
| AXI F.b | ARM IHI 0022F.b, ID122117 | AXI4: Handshakes, Burst, IDs, Exclusive, USER |
| AXI L | Arm IHI 0022 Issue L | AXI5: Poison, USER-Empfehlungen, Parity |
| AXIS B | Arm IHI 0051 Issue B | AXI-Stream: Masken, Stream-IDs, Paketprofil |

**Quellenkorrektur:** Die lokale Datei `IHI0022H_amba_axi_ace_protocol_spec.pdf` enthält laut Titelseite tatsächlich **Issue F.b**. Issue L hat laut Änderungshistorie die AXI4-Beschreibung seit Issue J entfernt. Aussagen zu AXI4 werden deshalb hier nicht allein mit Issue L begründet. Für einen formellen projektspezifischen Konformitätsabgleich muss außerdem die verbindliche AXI-Ausgabe vereinbart werden. Dateipfade, Seitenzahlen und SHA-256 stehen in `source_manifest.json`.

Nicht verfügbar bzw. nicht geprüft: konkrete Synopsys-Konfigurationsdokumentation, zugehörige PHY-Databooks und der von UCIe §3.8 einbezogene PCIe-Flit-Retry-Abschnitt. Die hier ausdrücklich beschriebenen UCIe-Regeln lassen sich trotzdem prüfen; die vollständige Retry-Zustandsmaschine lässt sich daraus nicht abschließend rekonstruieren.

## 1. CRC: eine offene Frage lässt sich schließen

**V8-01 — POI-03/09, offene Punkte, Entwurf S.10–11/20.** Die Begründung, die CRC-Abdeckung der Optional Bytes sei noch unbestätigt, ist anhand beider Originale überholt:

- CRC0 umfasst Flit-Bytes **0–125**.
- CRC1 umfasst Flit-Bytes **128–253**.
- Die betreffenden Optional-Byte-Positionen 122–125 und 244–253 liegen vollständig darin.

Beleg: U2 §3.3.4 S.80; U3 §3.3.4 S.81 und Streaming-Format in Abb.3-25 S.83. Die Formatgrafik wurde zusätzlich visuell geprüft.

**Vorschlag:** „Die Format-6-Optional-Bytes liegen innerhalb der CRC-Abdeckung. Im Projekt werden diese Positionen als Null-Padding gesendet und ignoriert; ihre Nutzung für zusätzliche Protokollinformationen ist nicht Teil dieses Profils.“ Damit bleibt die gewählte Belegung bestehen, aber mit einer korrekten Begründung. Daraus folgt weder eine pauschale Latenzverbesserung noch ein Wechsel des ausgehandelten Formats.

## 2. Cancel: Hälfte, Zeitpunkt und Replay gehören zusammen

**V8-02 — DIR-04, Entwurf S.17.** Für Format 5/6 ist das Cancel-Fenster nicht frei im Databook festzulegen: `pl_flit_cancel` bezieht sich auf die betreffende **128-Byte-Hälfte** und wird **einen FDI-Takt nach deren letztem Transfer** ausgewertet. Die gecancelte Hälfte darf nicht konsumiert werden.

Beleg: U2 Tab.10-3 S.474; U3 Tab.10-3 S.542. Die Beispiele in U2 §10.2.5 S.483 bzw. U3 §10.2.5 S.551 behandeln ausdrücklich den Fall „erste Hälfte gültig, zweite Hälfte fehlerhaft“: Nach Replay verhindert der Adapter den erneuten Konsum der ersten Hälfte entweder durch Cancel oder durch unterdrücktes `pl_valid`.

**Folge für die Bridge:** Ein pauschales Verwerfen des ganzen Flits bei CRC1-Fehler kann die bereits gültige erste Hälfte verlieren. Die Bridge darf nicht darauf angewiesen sein, beide Hälften erneut als gültig zu erhalten. Auch eine Bridge, die AXI-Wirkungen erst nach vollständiger Reassembly zulässt, muss die gültige erste Hälfte behalten und später mit der gültigen zweiten Hälfte zusammensetzen.

**Vorschlag:** „Die Bridge führt Gültigkeit und Reassembly je 128-Byte-Hälfte. Die Entscheidung erfolgt einen FDI-Takt nach dem letzten Transfer dieser Hälfte. Nicht gecancelte Hälften bleiben für die Reassembly erhalten; eine gecancelte Hälfte erzeugt keine AXI-Wirkung.“ Der reale FDI-Takt und die konkrete IP-Schnittstellenkonfiguration bleiben Databook-Fragen, die Anzahl dieses Cancel-Verzugs nicht.

## 3. Credits und Recovery: verschiedene Zustände nicht zusammenfassen

**V8-03 — CRD-07, DIR-03/08.** Der Format-6-Streaming-Header in U2 Tab.3-5 S.79 und U3 Tab.3-5 S.80 enthält kein allgemeines Rückgabefeld für Bridge-RX-Credits. UCIe-3.0-Management-Credits und Retimer-Credits sind andere Mechanismen; beispielsweise zeigt Abb.3-26 S.83 ein Management-Format neben dem Streaming-Format in Abb.3-25.

Ein eigenes Bridge-Credit-Protokoll ist möglich. Es braucht aber eine definierte Nachricht bzw. Kodierung, Credit-Einheit, Speicherdomäne, Reservierung und Rückgabe. Insbesondere ist zu klären, ob ein gecancelter Transfer noch Speicher für Replay reserviert oder diesen freigibt. „Nicht zurückgeben“ ohne definierten Lebenszyklus kann Credits dauerhaft verlieren. Die vorliegende Rechnung der RX-FIFO-Tiefe beweist das Credit-Protokoll nicht.

**V8-04 — CRD-06, DIR-07.** Retrain, LinkReset und LinkError dürfen nicht allein aufgrund ihrer Namen dieselbe globale Flush-Regel erhalten. U2/U3 §3.8 unterscheiden Reset-Effekte auf Retry-Zustand; §10.3.3.4 verlangt beim Retrain ausdrücklich einen Reset der **Retimer**-Credits, falls ein Retimer vorhanden ist. Das ist kein allgemeines Gebot, alle Bridge-Credits und Reassembly-FIFOs zu leeren. FDI betrachtet Retrain außerdem weiterhin als Link-Up-Zustand (Tab.10-3).

Ein lokales SLVERR bei Retrain kann eine bewusst gewählte Projektpolicy sein. Dann muss sie mit weiter bestehendem Remote-Zustand, späteren Antworten und Zombie-IDs zusammenpassen. Sie beweist nicht, dass eine bereits weitergeleitete Operation nicht mehr wirkt.

**V8-05 — D2D-05.** §3.8 beschreibt unter anderem Replay-Timeout als Correctable Internal Error und übernimmt weitere Recovery-Regeln aus PCIe. Daraus folgt keine allgemeine Kette „jeder Replay-Timeout → Retrain → beim nächsten Fehler LinkError“. Diese Eskalation braucht eine benannte Projekt-/IP-Regel. Zusätzlich gilt in beiden Revisionen §10.3.3.4: Bei diesem Streaming-Flit-Profil darf die Protocol Layer **kein Retrain über FDI anfordern**. Adapter-interne oder Software-gesteuerte Retrain-Auslöser sind davon zu unterscheiden.

## 4. ID-Mapping: die Exclusive-Lücke liegt zwischen den Transaktionen

**V8-06 — IDM-04/05/08 und EXC-07.** Die gemeinsame Read-/Write-Tabelle ist sinnvoll, aber die Bindung nur während `outstanding > 0` genügt nicht.

Konkreter Gegenablauf:

1. Ein Exclusive-Read von AXI-ID A wird zum Ziel unter TID 7 übertragen.
2. Der Read wird abgeschlossen. Der Outstanding-Zähler wird null; der Eintrag darf nach IDM-04 wieder verfügbar werden.
3. Andere Zugriffe belegen die Tabelle um.
4. Der zugehörige Exclusive-Write von A bekommt TID 8. Der Zielmonitor sieht eine andere ID als beim Read.

AXI F.b §A7.2.1–A7.2.4, S.98–99 verlangt dieselbe ID für das Exclusive-Paar; der Monitorzustand lebt über den abgeschlossenen Read hinaus. Eine gemeinsame Tabelle ersetzt diese Lebensdauer nicht. Wiederverwendung derselben Ziel-ID für andere Initiator-IDs benötigt ebenfalls eine sichere Monitor-Zuordnung.

**Vorschlag:** Eine stabile Abbildung über die Exclusive-Sequenz garantieren oder ein ausdrücklich entworfenes Monitor-/Reservation-Verfahren vorsehen. Dabei müssen auch aufgegebene Exclusive-Sequenzen und Tabellenerschöpfung behandelt werden. „Eintrag bis zum Write behalten“ allein beantwortet nicht, was passiert, wenn dieser Write nie kommt.

**V8-07 — IDM-07/13, WDT-04.** Bei mehreren offenen Transaktionen derselben TID genügt „bis die späte Antwort eintrifft“ nicht als Freigaberegel. Es können weitere alte Antworten folgen. Die Sperre ist für DIRECT ausdrücklich beschrieben, für TABLE muss sie ebenso klar sein. Nötig sind die Zuordnung der alten Antworten je Kanal/Transaktion und ein belegtes Ende des alten Zustands vor Wiederverwendung. Eine Simulator-Generationsnummer ist dafür kein auf dem Draht vorhandener Schutz.

**V8-11 — Einleitung §5.5.** Die Aussage „Exclusive-Write antwortet mit OKAY und schreibt nicht“ braucht die Einschränkung auf einen fehlgeschlagenen Exclusive-Zugriff an einem unterstützenden Ziel. Ein Ziel ohne Exclusive-Unterstützung darf laut AXI F.b §A7.2.5 S.100 den Write ausführen und OKAY liefern. Ebenso ist ein von der Bridge erzeugtes SLVERR kein Beweis fehlender Remote-Wirkung.

## 5. Fehlerabschluss: Handshake-Fortschritt berücksichtigen

**V8-08 — ERR-08, WDT-03.** „ARLEN+1 Beats“ muss die Gesamtzahl des Bursts meinen. Sind vor dem Fehler bereits k Beats angenommen, dürfen nur die verbleibenden `ARLEN+1−k` geliefert werden. Bereits angebotene, unter Backpressure gehaltene Antworten müssen ebenfalls unverändert korrekt abgeschlossen werden. Ein neuer voller Fehlerburst würde zu viele Beats erzeugen.

BVALID darf bei AXI4 erst nach **angenommener AW-Adresse und angenommenem letzten W-Beat** auftreten. Ein lediglich gesetztes WLAST ohne WVALID/WREADY-Handshake reicht nicht. Belege: AXI F.b §A3.3 S.46, §A3.4.1 S.48, §A3.4.4 S.59.

**V8-09 — EXC-08, POI-05.** Einheitliches SLVERR für den gesamten Exclusive-Read-Burst bei einem Fehler im letzten Beat erfordert, dass frühere Beats noch nicht erfolgreich ausgegeben wurden. Der Entwurf muss hierfür eine Pufferung festlegen oder die Policy ändern. Analog setzt das Verbot jeglicher Wirkung einer später als poisoned erkannten 64-Bit-Granule voraus, dass frühere Teile dieser Granule noch nicht geschrieben wurden. Das sind Architekturbedingungen, die eine Fehlerkennzeichnung allein nicht erfüllt.

## 6. Watchdog: zulässiger lokaler Abbruch ist keine Recovery-Garantie

**V8-10 — WDT und IDO-06/07.** Die Rechnung `512 × 64 B / 8 GB/s = 4,096 µs` ist arithmetisch richtig. Sie ist jedoch eine reine Serialisierungsrechnung und keine obere Schranke für AXI-Antworten. Zielwartezeit, Backpressure, Metadaten, Linkausfälle und Recovery fehlen. Eine Rohbandbreite im Nenner kann die Abarbeitungszeit unterschätzen; sie ist dafür keine konservative garantierte Nutzrate.

Beide Originale schreiben für LinkError eine Mindestverweildauer von **16 ms** vor: U2 §10.3.3.7 S.500–501; U3 §10.3.3.7 S.568–569. Daraus folgt weder, dass jede Transaktion 16 ms braucht, noch eine obere Schranke von 16 oder 17 ms.

**Vorschlag:** Zwei Ziele getrennt festlegen:

- Soll der Watchdog vor einer langen Recovery einen **lokalen Fehlerabschluss** anbieten? Dann kann 1 ms eine Projektentscheidung sein, ohne dass die Remote-Wirkung ausgeschlossen wird.
- Soll er die mögliche Recovery abwarten? Dann reichen Rohbandbreitenrechnung und 1-ms-Startwert als Begründung nicht.

WDT-01 muss außerdem zwischen Antwortangebot und angenommenem Abschluss unterscheiden. BVALID allein und RLAST allein sind keine Handshakes. Ein bereits angebotenes, blockiertes Response darf der Watchdog nicht durch ein zweites ersetzen. Fehlendes WLAST oder dauerhaft fehlendes BREADY/RREADY begrenzen jede Fortschrittsgarantie; ein Timer kann die Annahme durch den Master nicht erzwingen.

## 7. Profil, Kodierung und Quellen sauber festlegen

**V8-12 — DIR-01/05.** 512 Bit auf beiden Seiten ersparen einen Breitenwandler, nicht die Protokollkodierung. FDI transportiert ein Flit mit reservierten Adapter-Feldern. AXI-Adressen, Attribute, Kanalidentität, Masken, Poison und Fragmentierung müssen vollständig im Projektformat festgelegt sein. Die bestehende TBD-Markierung ist richtig; „Packing entfällt“ sollte auf die entfallende Stream-Interconnect-Funktion begrenzt werden.

**V8-13 — AXI4/AXI5.** AXI4-USER-Poison und Poison→SLVERR sind Projektverträge. AXI5 §A16.1 spezifiziert Poison unabhängig von der Error-Response. Die native Breite ist `ceil(DATA_WIDTH/64)`, bei 512 Bit also acht. AXI5-Regeln bzw. USER-Empfehlungen aus Issue L sollten nicht als zusätzliche AXI4-Pflichten dargestellt werden. Insbesondere ist die verpflichtende Konsistenz von DECERR als gewählte Projektregel von einer für AXI4 belegten Normforderung zu unterscheiden.

**V8-14 — Dimensionierung.** Die Outstanding-Werte 64/512/1024 und die angegebenen Zählerbreiten sind mit den angesetzten Parametern nachvollziehbar. Für RX-Credits liefert die ausgeschriebene Ceiling-Formel dagegen 32/63/125; die Tabelle nennt 32/64/128. Sie verwendet offenbar zusätzlich die nächste Zweierpotenz. Diese Rundung sollte in IDO-05 ergänzt werden. Nachrechnung: `calculations.json`. Weder diese Formel noch die Zweierpotenz beweisen Überlauffreiheit unter einem noch undefinierten Credit-Protokoll.

**V8-15 — Kundenkonfiguration, kein Normbefund.** Torstens Mail nennt Extoll mit 16 Gb/s je Lane und Racyics mit 8 Gb/s je Lane. V0.8 dimensioniert und testet überwiegend bei 32 GT/s. Die Varianten sollten getrennte Parameterprofile erhalten. Diese Geschwindigkeiten stammen hier ausschließlich aus der Kundenmail; Produktunterstützung, RTT und FDI-Takt wurden nicht unabhängig bestätigt. Die 32-GT/s-Rechnung kann als allgemeines Profil bestehen bleiben, sollte aber nicht als Nachweis der konkreten Varianten auftreten.

## Was sich bereits bestätigen lässt

| V0.8-Punkt | Ergebnis und Grenze | Original |
|---|---|---|
| DIR-01 TX-Transfer | Annahme bei lp_valid, lp_irdy und pl_trdy gemeinsam | U2 Tab.10-3 S.472–473; U3 Tab.10-3 |
| DIR-02 Flit-Kontinuität | Keine vom Sender eingefügten Lücken innerhalb des Flits; vier 64-B-Transfers je 256-B-Flit | U2 §10.2.4 S.481–482; U3 §10.2.4 |
| DIR-03 RX ohne Backpressure | FDI-Empfang hat kein RX-READY; die Speicher-/Credit-Lösung bleibt Projektaufgabe | U2 Tab.10-3 S.473 |
| STR-03 Position Bytes | TKEEP=1, TSTRB=0 ist die passende Kodierung | AXIS B §2.5 S.24 |
| STR-07 Continuous_Packets=False | Passend zum gewählten Profil mit Position Bytes und möglichem Interleaving | AXIS B §3.3 S.38 |
| IDM-02 acht Bit TID | Im Entwurf korrekt als Empfehlung, nicht als zwingendes AXIS-Maximum benannt | AXIS B Signalbeschreibung S.16 |
| Same-ID-Response-Reihenfolge | Je Kanal erforderlich; daraus folgt keine allgemeine Read-vor-Write-Ordnung | AXI F.b §A5.3 S.82 |
| Kein automatischer Write-Retry | Sinnvolle explizite Projektpolicy; kein allgemeines AXI-Verbot von Software-Wiederholung | V0.8 MST-02; kein neuer Normanspruch |

## Sinnvoller nächster Arbeitsschritt

Zuerst die direkt aus den Originalen bestimmbaren Punkte korrigieren: CRC, Cancel, Credit-Header, Retrain-Initiator und AXI-Quellen. Danach die Architekturverträge entscheiden: Exclusive-ID-Lebensdauer, Zombie-Abbau, Fehlerabschluss/Pufferung und Bridge-Credit-Nachrichten. Erst mit diesen Entscheidungen sind zusätzliche Simulationen aussagekräftig.

Für Synopsys bleibt eine kleine, konkrete Abfrageliste: exakte IP-Version und ausgehandeltes Format; FDI-Breite/Takt; vorhandene Protokoll-Credit-Funktion; Register und Recovery-Auslöser; Retry-Buffer und Zeitparameter; Zusammenspiel der PHY-Varianten; Retimer-Konfiguration. Eine Antwort aus dem Databook bestätigt dabei die konkrete Implementierung, nicht rückwirkend eine unvollständige Projektanforderung.
