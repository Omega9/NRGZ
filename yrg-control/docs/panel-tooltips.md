# Подсказки интерфейса панели (tooltips)

Источник — строки самого `YRG_APP_PCPanel.exe`: подсказки хранятся там открытым
ASCII-текстом, декомпиляция не нужна. Извлечены `strings -t d`; текст совпадает
с тем, что видно при наведении (сверено по скриншоту Whammy Bar).

## Верхняя панель

| Элемент | Подсказка |
|---|---|
| Get Preset | Retrieve the selected preset from the guitar. |
| Refresh | Get the current settings from the guitar. |
| Show MIDI Config | Display the current MIDI in/out ports |
| Current Preset | Currently loaded preset |
| Volume (Global Settings) | Global volume |

## Preset

| Элемент | Подсказка |
|---|---|
| Volume Guitar / Synth / Track | Guitar Volume (0 - 11) / Synth Volume (0 - 11) / Backing-track Volume (0 - 11) |
| Track # | Currenly select backing track |
| Velocity | Midi velocity for notes sent in Tap Mode |
| Guitar / Synth / You Rock | Guitar on/off / Synth on/off / You Rock Mode enabled/disabled |
| Open Tuning | Custom/alt tuning enabled/disabled |
| Tap Mode | Tap Mode enabled/disabled |
| Patch | Sets the MIDI patch for the current preset |
| MIDI Channel | Midi channel.  (17-20 are multi-channel, mono modes) |
| Transpose | Transpose |
| od / Open string damping | When enabled, the sensitivity of open strings is decreased to help prevent false triggers |

## Bend

| Элемент | Подсказка |
|---|---|
| Slide | Slide mode enabled/disabled |
| Slide Range | Slide range in semitones (half-steps) |
| Whammy Bar Range | Whammy Bar range in semitones (half-steps).  Can not be greater than Slide Range. |

## Velocity Tables

| Элемент | Подсказка |
|---|---|
| Guitar / Synth / MIDI | Currently selected Guitar / Synth / MIDI Velocity Curve |

## Modulation

| Элемент | Подсказка |
|---|---|
| Pd (Depth) | Modulation Depth (0 - 127) |
| PS (Speed) | Modulation Speed (0 - 127) |

## Performance Parameters

| Элемент | Подсказка |
|---|---|
| HP (Hammer pre Delay) | Sets a short pre-delay time before recognizing hammers ons |
| ES (Trigger Sensitivity) | Sets the level at which vibration on a string triggers a note |
| Hd (Decay) | Controls how quickly hammer-ons decay. |
| HE (Hammer Enable) | Enable/disable hammer-ons |
| CF (Crosstalk Filter) | Enable/disable Crosstalk Filter. Reduces input from strings adjacent to the last plucked string. |
| LH (Left Handed Mode) | Enable/disable Left Handed mode |
| RS (Auto Silence Open Strings) | Automatically silence open strings. |

## String Gain / Custom Tuning

| Элемент | Подсказка |
|---|---|
| String Gain | Controls the gain of each string. |
| Gain струн 1–6 | Input gain of the 1st … 6th string |
| Custom Tuning | Current custom tuning |
| Строки 1–6 | MIDI note value of the 1st … 6th string |

## Кнопки внизу

| Элемент | Подсказка |
|---|---|
| Save Preset | Save the selected preset to the guitar |
| Reset All Presets | Return all presets to factory settings. |
| Reset (Performance Parameters) | Return performance parameters to factory settings |
| BACK TO STUDIO | подсказки нет (только картинки `QuitBut*.png`) |
| QUIT | подсказки нет |

## Замечания по поведению контролов

- **Whammy Bar Range**: стрелка вверх неактивна, когда значение уже равно
  Slide Range — это прямо следует из подсказки «Can not be greater than
  Slide Range». При Slide Range = 2 и Whammy = 2 вверх заблокирована,
  поэтому мои клики по ней и не давали кадров.
- **od / Open string damping**: контрол отключён, пока снят чекбокс
  `chkOpenStringDamping`; поэтому клики по od в записях ничего не слали.
- **Track #**: по подсказке — выбор backing-трека (`Currenly select backing
  track`), в бинарнике диапазон задан строкой `spinBox_Track 1 - %d`.
  Скачать мануал для уточнения верхней границы не удалось (сеть недоступна),
  поэтому диапазон пока не подтверждён.

## Связанные строки из бинарника

- `spinBox_Track 1 - %d`, `spinBox_CurrentPreset 1 - %d`,
  `spinBox_TrackVolume 0 - %d` — диапазоны для соответствующих полей.
- `chkOpenStringDamping`, `spinBox_TapVelocity`, `spinBox_GuitarTranspose_2` —
  имена виджетов, по которым сопоставлены подсказки.
