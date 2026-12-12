# Проход по неизвестным полям (порядок обязателен)

Захват: `sudo timeout 900 cat /sys/kernel/debug/usb/usbmon/1u > ~/GIT/NRGZ/captures/sweep2.bin`

Числовые поля — менять по одному, в этом порядке, пауза 2–3 секунды,
один шаг на поле в указанную сторону (на минимуме — вверх).

| № | Поле панели | Куда крутить |
|---|---|---|
| 1 | HP — Hammer pre-delay | вниз |
| 2 | ES — Trigger sensitivity | вниз |
| 3 | Hd — Hammer On decay | вниз |
| 4 | Transpose | вниз |
| 5 | Velocity table · Guitar | вниз по списку |
| 6 | Velocity table · Synth | вниз по списку |
| 7 | Velocity table · MIDI | вниз по списку |
| 8 | Bend · Sr | вниз |
| 9 | Bend · br | вниз |
| 10 | Patch PC | вниз |
| 11 | Custom Tuning — первая струна | вниз |

## Отдельный проход: флажки

Состояние меняется только переключением. Порядок:

1. od — Open string damping
2. HE — Hammer Enable
3. CF — Crossfader Talk
4. LH — Left Handed Mode
5. RS — Auto Silence Open Strings
6. Tap Mode
7. Open Tuning
