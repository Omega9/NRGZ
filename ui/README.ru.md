# Nobody Rocks Guitar Zero — Qt Widgets-панель

[English version](README.md)

Интерфейс панели `Nobody Rocks Guitar Zero` написан на **C++ Qt Widgets**
и работает с гитарой через платформенный MIDI-транспорт: на Linux это
нативный ALSA sequencer, на Windows (WinMM) и macOS (CoreMIDI) — встроенный
бэкенд RtMidi 6.0.0.

## Каталоги

| Каталог | Что внутри |
|---|---|
| `qt/` | Qt Widgets-приложение: `src/`, `resources/`, `mainwindow.ui`, `CMakeLists.txt`, сборка в `qt/build/` |
| `qt/third_party/rtmidi/` | Встроенный RtMidi 6.0.0 (`RtMidi.cpp`, `RtMidi.h`, `LICENSE`, `README.md`) для Windows/macOS и необязательной сборки под Linux |

## Сборка и запуск

На Linux нужны Qt 6 (Widgets), CMake, Ninja и libasound (ALSA):

```bash
cmake -S ui/qt -B ui/qt/build -G Ninja -DCMAKE_BUILD_TYPE=Release
cmake --build ui/qt/build -j 2
./ui/qt/build/nobody-rocks-guitar-zero
```

На Windows и macOS встроенный бэкенд RtMidi включается автоматически:
CMake компилирует `third_party/rtmidi/RtMidi.cpp` с WinMM (`__WINDOWS_MM__`,
линковка с `winmm`) на Windows или с CoreMIDI (`__MACOSX_CORE__`, CoreMIDI /
CoreFoundation / CoreAudio / CoreServices) на macOS; дополнительно нужен
только Qt 6 Widgets. На Linux опция `-DNRGZ_USE_RTMIDI=ON` собирает
ALSA-бэкенд RtMidi вместо нативного ALSA-транспорта (полезно для проверки
кроссплатформенного пути).

Версия приложения задаётся в одном месте — `project(nobody-rocks-guitar-zero VERSION
0.2.0 ...)` в `ui/qt/CMakeLists.txt` — и показывается в заголовке окна как
`Nobody Rocks Guitar Zero v0.2.0`. Для нового релиза достаточно поднять эту
строку.

На Linux бинарник динамически линкуется с системными Qt6 Widgets/Gui/Core и
libasound и занимает около 0,5 МБ. Для выбора конкретного ALSA-порта
(например, эмулятора, если одновременно подключена гитара) можно указать
`--port CLIENT:PORT`:

```bash
./ui/qt/build/nobody-rocks-guitar-zero --port 129:0
```

На Windows/macOS (RtMidi) `--port` принимает номер порта или подстроку его
имени без учёта регистра. Без `--port` на всех бэкендах выбираются первые
входной и выходной порты, в имени которых есть `you rock` (как правило,
реальная гитара). Диалог **Show MIDI Config** показывает активный бэкенд,
выбранные порты и соединение.

## Headless-чтение строя (`--dump-tuning`)

Для скриптов и моста NRGZ-JSFX панель умеет прочитать текущий строй без
открытия окна и без требования к дисплею (в этом режиме используется
`QCoreApplication`):

```bash
./ui/qt/build/nobody-rocks-guitar-zero --dump-tuning [--port PORT]
```

Он читает Open Tuning (`05:00`), Transpose (`01:03`, raw − 64) и Custom
Tuning (`05:20`, sub-index `0`, ноты в байтах `data[3..8]`), печатает ровно
одну строку UTF-8 JSON в stdout и выходит:

```json
{"ok":true,"base":[38,43,48,53,57,62],"custom":[40,45,50,55,59,64],"open_tuning":true,"transpose":-2}
```

- `base` — шесть эффективных нот low E .. high E: пользовательские ноты при
  `open_tuning = true`, иначе стандартный строй `[40,45,50,55,59,64]`, плюс
  transpose, с ограничением `0..127`;
- `custom` — сырые ноты из `05:20`; если ответ отсутствует или короче 9
  значений (например, эмулятор NRGZ отдаёт укороченный ответ `05:20`),
  используется стандартный строй;
- `open_tuning` — bool; `transpose` — целое (−64..+63).

Коды возврата: `0` — успех, `2` — устройство/порт не найдены, `3` — не
удалось прочитать параметр; при ошибке в stdout выводится
`{"ok":false,"error":"..."}`. `--port` работает так же, как в GUI-режиме
(`CLIENT:PORT` для ALSA, индекс или подстрока имени порта для RtMidi); без
него используется обычный автопоиск по `you rock`.

## Редактирование интерфейса мышкой — Qt Designer

Вся разметка панели лежит в **`ui/qt/mainwindow.ui`**. `MainWindow` больше не
строит интерфейс вручную: форма компилируется через `uic` (CMake `AUTOUIC`).

Открыть форму в Qt Designer:

```bash
designer6 ui/qt/mainwindow.ui
```

(или `designer ui/qt/mainwindow.ui`).

Что можно делать мышкой:

- выделять и перетаскивать кнопки, подписи, спинбоксы, чекбоксы и блоки
  между контейнерами и layout'ами;
- менять размеры и отступы через свойства справа (layout margins/spacing,
  minimumSize/maximumSize у спинбоксов);
- редактировать тексты, подсказки (`toolTip`) и стили через панель свойств;
- менять порядок элементов в Object Inspector.

После сохранения в Designer (`Ctrl+S`) пересобрать приложение:

```bash
cmake --build ui/qt/build -j 2
./ui/qt/build/nobody-rocks-guitar-zero
```

Особенности формы:

- спинбоксы имеют класс **`SpinBox`** — это promoted-виджет из
  `ui/qt/src/widgets.h` (обёртка над `QSpinBox` с поддержкой wrap для
  Current Preset, Track # и MIDI Channel). В Designer он выглядит и
  редактируется как обычный `QSpinBox`;
- не переименовывай `objectName` интерактивных контролов без правки
  `ui/qt/src/mainwindow.cpp`: логика находит их по именам (`presetSpin`,
  `trackSpin`, `channelSpin`, `velocitySpin`, `slideRangeSpin`, `whammySpin`,
  `gainSpin0..5`, `tuningSpin0..5`, кнопки и т.д.);
- цветовые роли подписей заданы динамическим свойством `role`
  (`title`, `subtitle`, `cardTitle`, `caption`, `subhead`, `status`,
  `footerNote`), карточки — свойством `card=true`; стили и подсказки
  хранятся прямо в `.ui`;
- ширины колонок `col1Widget`, `col2Widget`, `col3Widget` заданы через
  `minimumSize`/`maximumSize`; при необходимости их можно поменять в
  Designer.

## Что умеет панель

- Чтение состояния с устройства при запуске и по **Refresh**: пресет,
  громкости, Track # / Patch / MIDI Channel, Velocity, таблицы Velocity
  Tables, Bend (Slide/Sr/Whammy), Pd/PS, HP/ES/Hd, String Gain, Custom
  Tuning, флаги, Transpose, Global Volume.
- Запись скалярных полей и флажков сразу при изменении:
  `F0 00 01 67 page index value F7`; особые форматы — Pd/PS
  (`page index 01 value`), String Gain (`0A 0A sub value`), Custom Tuning
  (`05 20 00 <6 нот> 00 00`).
- **Get Preset** выбирает пресет на устройстве; **Show MIDI Config**
  показывает активный MIDI-бэкенд и порты; **Save Preset** отправляет `00 10`
  после подтверждения; **Quit** закрывает окно после подтверждения.
- **Channel (mono)** переключается по кругу 1–20 и обновляет список
  струн с учётом MIDI MONO режимов 17–20.
- **Whammy Bar** ограничен значением **Slide Range** (как в оригинальной
  панели); при уменьшении Slide Range значение Whammy поджимается и
  записывается.
- **Custom Tuning**: ноты показываются буквенными именами по MIDI-значению;
  последний спинбокс сдвигает все шесть нот на дельту и отправляет новый
  вектор. На реальной гитаре читается полный ответ `05:20`; эмулятор
  отдаёт укороченный ответ, поэтому на эмуляторе значения остаются
  исходными по умолчанию.
- **String Gain** пишется по суб-индексам, отдельно для каждой струны.
- **ES (Trigger Sensitivity)** отображается как `raw + 1` (как в
  оригинальной панели), **Track # / Patch / MIDI Channel / Velocity Tables**
  также с `+1`, **Transpose** — `raw − 64`.
- Блок Preset: флажки/значения Guitar (`01:00`/`01:01`), Synth
  (`02:00`/`02:01`), You Rock (`08:00`/`08:01`), Open Tuning
  (`05:00`/`05:01`) читаются и пишутся; **Global Volume** (`00:02`) также
  подключён.
- **Reset** сбрасывает текущий загруженный пресет (1 из 99) к заводским
  значениям командой `F0 00 01 67 16 18 F7`; **Reset All Presets** сбрасывает
  все 99 пресетов командой `F0 00 01 67 18 F7`. Обе кнопки спрашивают
  подтверждение и проверены на эмуляторе; на реальном устройстве используйте
  на свой страх и риск.
- **Save State** и **Load State** сохраняют и загружают
  JSON-снимок только текущего загруженного пресета (параметры, показанные в
  панели). Это не полный бэкап устройства, остальные 98 пресетов в файл не
  попадают — это указано на кнопках, в примечании внизу и в диалогах.
  Загрузка отклоняет файл от другого пресета и требует подтверждения. В файле
  есть маркер формата и `"scope": "single-preset"`; после загрузки используйте
  **Save Preset**, чтобы сохранить пресет.
- Подсказки взяты из оригинальной панели (`yrg-control/docs/panel-tooltips.md`).

## Проверка

- Сборка: `nobody-rocks-guitar-zero` собирается без предупреждений (около
  0,5 МБ на Linux). Вариант с RtMidi под Linux (`-DNRGZ_USE_RTMIDI=ON`) также
  собирается и подключается к эмулятору, показывая `[RtMidi ALSA]` в строке
  состояния.
- Чтение: приложение подключается к реальной YRG-1000 (клиент ядра
  `iii You Rock Guitar V0.00`) и к эмулятору (`--port 129:0`), показывает
  живые значения.
- Запись: через Xvfb + `xdotool` клик по стрелке Velocity отправил
  `F0 00 01 67 06 02 65 F7` (100 → 101) и затем `... 06 02 64 F7`
  (обратно 100); эмулятор ответил ack.
- Диалоги **Show MIDI Config**, **Save Preset**, **Quit** открываются и
  закрываются; подтверждения не отправляют запись без нажатия кнопки.
- Команды сброса и сценарий Save/Load State проверены на эмуляторе: Reset
  отправил `16 18`, Reset All — `18`, JSON-снимок сохранил только текущий
  пресет, загрузка файла от другого пресета была отклонена, а загрузка
  подходящего файла записала сохранённые параметры обратно.

## Ограничения

- На Linux используется нативный ALSA sequencer; на Windows/macOS — RtMidi
  (WinMM / CoreMIDI). Сборки для Windows и macOS делает GitHub Actions, но
  проверка на реальном оборудовании под этими системами ещё не проводилась.
- Сборка для macOS подписана ad-hoc и не нотаризована; Gatekeeper показывает
  предупреждение о неизвестном разработчике, пока не добавлены подпись и
  notarization.
- Обновляемый AppImage собран на Ubuntu 22.04 и требует glibc 2.35+.
- RtMidi распространяется по собственной MIT-подобной лицензии в
  `qt/third_party/rtmidi/LICENSE`; сам проект — MIT (`LICENSE`).
