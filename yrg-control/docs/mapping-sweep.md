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

## Результат (sweep2.bin, сопоставление по времени)

| № | Поле | Адрес | Кадр |
|---|---|---|---|
| 1 | HP | 0A:03 | `06 05` (вектор по струнам) |
| 2 | ES | 0A:00 | `05` |
| 3 | Hd | 0A:06 | `05` |
| 4 | Transpose | 01:03 | `0x3B` |
| 5 | Velocity · Guitar | 01:04 | `01` |
| 6 | Velocity · Synth | 02:04 | `02` |
| 7 | Velocity · MIDI | 03:04 | `02` |
| 8 | Bend · Sr | 07:01 | `01`, затем `02` |
| 9 | Bend · br | 07:02 | `02`, затем `01`; рядом `07:00` 01→00 |
| 10 | Patch | 03:01 | `0x60` |
| 11 | Custom Tuning | 05:20 | `28 2E 33 38 3C 40` |

Bend · br нельзя опустить с текущего значения — в этот момент панель писала
`07:00` и `07:02`, это и есть заминка.

После прохода (3243–3263) панель ещё раз писала `0A:07..0A:09`, `00:12`,
`05:00`, `05:02`, `06:00` — это флаги/синхронизация, не числовые поля.

## Проход 3: флажки (od, HE, CF, LH, RS, Tap Mode, Open Tuning)

Захват: `sudo timeout 900 cat /sys/kernel/debug/usb/usbmon/1u > ~/GIT/NRGZ/captures/sweep3.bin`

Каждый флажок переключить один раз, в этом порядке, пауза 2–3 секунды.
Флажок меняет только состояние 0/1 — в кадре будет `page index 00` или
`page index 01`.

| № | Флажок | Сейчас | После |
|---|---|---|---|
| 1 | od — Open string damping | выкл | вкл |
| 2 | HE — Hammer Enable | вкл | выкл |
| 3 | CF — Crossfader Talk | вкл | выкл |
| 4 | LH — Left Handed Mode | выкл | вкл |
| 5 | RS — Auto Silence Open Strings | вкл | выкл |
| 6 | Tap Mode | выкл | вкл |
| 7 | Open Tuning | выкл | вкл |

`Save Preset` не нажимать. После прохода выключить и включить гитару —
правки в памяти пропадут, пресеты останутся как были.

## Результат (sweep3.bin)

Ровно семь кадров, порядок совпал с переключениями:

| № | Флажок | Адрес | Кадр |
|---|---|---|---|
| 1 | od — Open string damping | 0A:09 | `01` |
| 2 | HE — Hammer Enable | 0A:08 | `00` |
| 3 | CF — Crossfader Talk | 0A:07 | `00` |
| 4 | LH — Left Handed Mode | 00:12 | `01` |
| 5 | RS — Auto Silence Open Strings | 05:02 | `00` |
| 6 | Tap Mode | 06:00 | `01` |
| 7 | Open Tuning | 05:00 | `01` |

Значения согласуются с исходными состояниями: HE и CF выключились, LH, Tap
Mode и Open Tuning включились. Все семь адресов — флаги 0/1.
