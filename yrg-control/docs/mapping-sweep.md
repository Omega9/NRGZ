# Проход по неизвестным полям (порядок обязателен)

Захват: `sudo timeout 900 cat /sys/kernel/debug/usb/usbmon/1u > ~/GIT/NRGZ/captures/sweep2.bin`

Менять по одному, в этом порядке, пауза 2–3 секунды. Один шаг на поле,
в указанную сторону (если нельзя — в противоположную, пропустить не нужно).

| № | Поле панели | Куда крутить |
|---|---|---|
| 1 | HP — Hammer pre-delay | вниз |
| 2 | ES — Trigger sensitivity | вниз |
| 3 | Hd — Hammer On decay | вниз |
| 4 | od — Open string damping | вниз |
| 5 | Transpose | вниз |
| 6 | Velocity table · Guitar | вниз по списку |
| 7 | Velocity table · Synth | вниз по списку |
| 8 | Velocity table · MIDI | вниз по списку |
| 9 | Bend · Sr | вниз |
| 10 | Bend · br | вниз |
| 11 | Patch PC (MIDI Patch) | вниз |
| 12 | Custom Tuning — первая струна | вниз |

Чекбоксы (HE, CF, LH, RS, Tap Mode) — отдельным проходом, их состояние
меняется только переключением.
