# Makcu Controller-FW (Aimbot per Controller)

Unterstützt wird die Community-Firmware `makcu-controller-fw` (Oso-Cute): Das Makcu-Board hängt zwischen
Controller und Spiel-PC/Konsole und macht aus `km.move(dx,dy)` eine Auslenkung des rechten Sticks.

## Einrichtung
1. Beide MCUs des Boards mit der Controller-Firmware flashen (siehe `FLASHING.md` des Firmware-Repos), danach einmal komplett aus- und einstecken.
2. Controller in den Makcu stecken, Makcu-Ausgang an den Spiel-PC.
3. Zintix-Menü → DMA-Tab → Aim-Device: **Makcu Controller-FW**, COM-Port leer lassen (Auto) oder eintragen, **Device verbinden**.
4. Aimbot-Tab → Aim-Modus: **Hardware**.
5. Aim-Taste: Maus/Tastatur des Cheat-PCs oder **Controller LB / RB / L3 / R3** (LT/RT meldet die Firmware nicht), oder „Immer".

## So funktioniert es
- Die Firmware summiert alle 8 ms die empfangenen Zähler und macht daraus `Stick = 5046 · Summe^0.40` (max. 32767). Danach fällt der Stick sofort auf 0.
- Zintix berechnet aus Pixelfehler und Antwortzeit eine Stickauslenkung, rechnet sie über die Umkehrkurve in Zähler um und sendet sie alle 8 ms.
- Die kleinste Stufe ist ein Zähler (≈15 % Auslenkung). Kleinere Werte entstehen, indem Stufen im Wechsel gesendet werden (Fehlerrückführung).
- Die echte Stickbewegung des Spielers hat Vorrang (Firmware mischt „user priority").
- Aim-Stärke (Menü) skaliert die Auslenkung je Pixel Fehler. Zu hoch → Überschwingen/Zittern, dann senken. Startwert: 65 %.
