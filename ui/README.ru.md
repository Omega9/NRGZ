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
0.3.1 ...)` в `ui/qt/CMakeLists.txt` — и показывается в заголовке окна как
`Nobody Rocks Guitar Zero v0.3.1`. Для нового релиза достаточно поднять эту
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

## Режимы моста (`--print-config`, `--set`, `--once`, `--watch`)

Команды и ключи командной строки `bridge/nrgz_bridge.py` из NRGZ-JSFX
встроены в панель, поэтому на Windows и macOS не нужны ни Python, ни
отдельный консольный мост. Эти режимы используют `QCoreApplication`, пишут в
stdout и выходят без открытия окна:

```bash
./ui/qt/build/nobody-rocks-guitar-zero --print-config
./ui/qt/build/nobody-rocks-guitar-zero --set "40 45 50 55 59 64"
./ui/qt/build/nobody-rocks-guitar-zero --once [--port PORT]
./ui/qt/build/nobody-rocks-guitar-zero --watch [--port PORT] [--interval SECONDS]
```

- `--print-config` — показать найденные пути конфига, state-файла, указателя,
  port/match и интервал;
- `--set NOTES` — записать шесть нот (low E .. high E, `0..127`) в state-файл
  без обращения к устройству;
- `--once` — один раз прочитать строй с гитары, записать эффективные базовые
  ноты в state-файл и файл-указатель, напечатать строку `base:`;
- `--watch` — опрашивать гитару и обновлять state-файл при изменении базового
  строя (`Ctrl+C` корректно завершает работу);
- `--state FILE`, `--config FILE`, `--match TEXT`, `--interval SECONDS`,
  `--quiet` — как в Python-мосте; `--port PORT` / `--nrgz-port PORT` выбирают
  MIDI-порт (`CLIENT:PORT` для ALSA, индекс или подстрока имени для RtMidi);
  на ALSA значение не в формате `CLIENT:PORT` ищется как подстрока имени
  клиента/порта;
- `--provider auto|qt` принимается для совместимости (встроенный ридер — это
  всегда `qt`; `yrgctl` и `mido` есть только в Python-мосте); `--nrgz DIR` и
  `--nrgz-binary FILE` принимаются и игнорируются.

Пути определяются так же, как в Python-мосте: конфиг —
`$NRGZ_CONFIG` / `$NRGZ_CONFIG_DIR` / конфиг-каталог платформы + `/omega9/nrgz/config`
(ключи `state_file`, `reaper_data_dir`, `interval`, `device_match`,
`nrgz_port`); state-файл — `--state` → `$NRGZ_STATE` → `state_file` из
конфига → временный каталог (`$XDG_RUNTIME_DIR/nrgz-base.txt` на Linux, если
задан, иначе системный temp); указатель `nrgz-state-path.txt` пишется в
каталог `Data` REAPER (`$REAPER_RESOURCE_PATH`, `reaper_data_dir` из конфига
или стандартный каталог ресурсов REAPER). Формат state-файла прежний: шесть
чисел и перевод строки; оба файла пишутся атомарно.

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
  показывает активный MIDI-бэкенд и порты; **Save Preset** применяет правки
  (`00 10`) и записывает рабочую копию во флеш текущего пресета, отправляя
  после подтверждения All Notes Off (`7B`) + Reset All Controllers (`79`) по
  всем 16 каналам; **Quit** закрывает окно после подтверждения, не сохраняя
  несохранённые правки.
- **Channel (mono)** переключается по кругу 1–20 и обновляет список
  струн с учётом MIDI MONO режимов 17–20.
- **Whammy Bar** ограничен значением **Slide Range** (как в оригинальной
  панели); при уменьшении Slide Range значение Whammy поджимается и
  записывается.
- **Custom Tuning**: ноты показываются буквенными именами по MIDI-значению;
  последний спинбокс сдвигает все шесть нот на дельту и отправляет новый
  вектор. На реальной гитаре читается полный ответ `05:20`; эмулятор
  отдаёт укороченный ответ, поэтому на эмуляторе значения остаются
  исходными по умолчанию. Официальная панель ограничивает каждую струну
  диапазоном Standard E ±12 полутонов (E 28–52, A 33–57, D 38–62, G 43–67,
  B 47–71, E 52–76), тогда как само устройство принимает по SysEx значения
  0–127. Ноты вне официального диапазона подсвечиваются янтарным и выводят
  предупреждение. Без включённого **Extended Custom Tuning** такие правки и
  сдвиги отклоняются; с включённым флажком можно редактировать и отправлять
  значения в диапазоне 0–127.
- **Tuning Library** (под Custom Tuning): именованные строи из `tunings.ini`
  (путь: `$NRGZ_TUNINGS` → `$NRGZ_CONFIG_DIR/tunings.ini` →
  конфиг-каталог платформы `omega9/nrgz/tunings.ini`). Формат: секции `[Имя]`,
  `midi_notes = 0..127` (шесть значений), `notes = ноты` (`C4 = 60`,
  принимаются диезы/бемоли и MIDI-числа), опционально `open_tuning = 0..64`.
  Если задана только одна строка, вторая достраивается в памяти; недостающее
  и невалидное записывается в файл только по **Save current…** или
  **Normalize**. Если обе строки валидны и различаются, **Reload** и
  **Normalize** спрашивают `Use notes` / `Use midi_notes` / `Skip`; при
  `Skip` конфликт остаётся в файле. Комментарии, незнакомые ключи и порядок
  секций сохраняются. **Apply** отправляет шесть нот (`05 20`) и включает
  **Open Tuning**: если в секции указан `open_tuning` (0..64), выбирается
  встроенный строй с этим номером; если `open_tuning` не указан, выбирается
  пользовательский слот -1 (`Custom tuning 1`). Ручная правка Custom Tuning
  также автоматически включает Open Tuning и слот -1, чтобы изменения были
  слышны. Расширенный строй автоматически включает **Extended Custom
  Tuning**. Пример — `ui/tunings.example.ini`. Тот же файл читает мост
  NRGZ-JSFX (`--tuning NAME`).
- **GTDB-ссылки** (поле `Paste GTDB link` и кнопка **Read link** в Tuning
  Library): вставьте ссылку вида `https://gtdb.org/dadgad` (или
  `https://www.gtdb.org/...`, `/guitar-tuner/<код>`) и нажмите Enter или
  **Read link**. Код ссылки разбирается локально, без запроса к сайту:
  буквы `a`–`g` задают ноты от низкой струны к высокой, `s` после буквы
  означает диез (`#`), например `egsbfsbds` = E G# B F# B D#. Если струн
  больше шести, открывается диалог выбора шести струн для YRG-1000
  (по умолчанию выбраны последние шесть; можно выбрать любые шесть в
  порядке от низкой к высокой). Если струн меньше шести — ссылка
  отклоняется. Октавы в URL не закодированы, поэтому панель подбирает их
  по стандартным регистрам гитары (E2 A2 D3 G3 B3 E4); при необходимости
  ноты можно поправить в Custom Tuning вручную. Параметр `?variation=`
  игнорируется (это отмечается в строке состояния). Загруженный строй
  отправляется в устройство, а **Save current…** предлагает имя
  `GTDB <код>`.
- **String Gain** пишется по суб-индексам, отдельно для каждой струны.
- **ES (Trigger Sensitivity)** отображается как `raw + 1` (как в
  оригинальной панели), **Track # / Patch / MIDI Channel / Velocity Tables**
  также с `+1`, **Transpose** — `raw − 64`.
- Блок Preset: флажки/значения Guitar (`01:00`/`01:01`), Synth
  (`02:00`/`02:01`), You Rock (`08:00`/`08:01`), Open Tuning
  (`05:00`/`05:01`) читаются и пишутся; **Global Volume** (`00:02`) также
  подключён. Под числом Open Tuning расположен выпадающий список: встроенные
  строи из мануала YRG-1000 (0–64, включая №39 Robert Fripp / New Standard
  Tuning) и пользовательские слоты -1…-9 (`Custom tuning 1…9`); выбор пункта
  задаёт номер `05:01`, а смена номера выбирает соответствующий пункт.
  Отрицательные значения (`-1`…`-9`, в SysEx 119…127) означают
  пользовательские строи; значения вне списка показываются как
  «(not in manual)».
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
- Tuning Library проверена на эмуляторе под Xvfb: строй только с `notes`
  и только с `midi_notes` читается; **Apply** отправил `05 20 ...` и
  `05 01 27` для `open_tuning = 39`; расширенный строй включил
  **Extended Custom Tuning**; **Save current…** дополнил отсутствующие
  строки; конфликт `Use notes` и **Normalize** синхронизировали обе строки
  в `[Conflict]` (`40 45 50 55 59 63`), сохранив комментарии и
  `description`.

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
