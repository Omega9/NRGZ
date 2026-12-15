# Nobody Rocks Guitar Zero

[English version](README.md)

Официальное приложение работает нестабильно и к тому же я хотел нативное приложение под Linux, поэтому сделал это. Вроде бы получилось. Спасибо GigaChat Reason за это, потому что я не кодер. Использую на свой страх и риск, прошу иметь в виду.

> Рабочий репозиторий по инструменту You Rock Guitar YRG-1000 Gen 1: диагностика
USB/MIDI, вскрытый протокол конфигурации и инструменты вместо вендорской панели
`YRG_App` (под Wine). В отличие от оригинальной программы снят лимит по нотам,
есть более удобное управление строями, поддержка ссылок GTDB и список пресетов.

![Панель Nobody Rocks Guitar Zero](screenshot.webp)

## Структура

| Каталог | Что внутри |
|---|---|
| `yrg-control/` | Основной инструмент: CLI и библиотека на чистом Python (без сторонних пакетов), работа через ALSA rawmidi и ALSA sequencer |
| `yrg1000-linux/` | Диагностика USB-дескрипторов: разбор `lsusb -v`, проверка class-compliant MIDI, генерация udev-правил |
| `ui/` | Qt Widgets-панель: чтение и запись параметров; на Linux нативный ALSA sequencer, на Windows WinMM и на macOS CoreMIDI через встроенный RtMidi; разметка редактируется в Qt Designer (`ui/qt/mainwindow.ui`) |
| `captures/` | Сырые захваты usbmon и снимки параметров, на которых вскрыт протокол |
| `packaging/` | `PKGBUILD` для Arch Linux, скрипт сборки обновляемого AppImage, `.desktop`, иконка и заметки по дистрибуции |

## Что уже работает

```bash
cd yrg-control

./yrg-control list                      # rawmidi-устройства
./yrg-control monitor -m "you rock" -b aseq --duration 10
./yrg-control param get 0x06 0x02       # чтение параметра (page, index)
./yrg-control param set 0x02 0x40       # запись параметра (громкость)
./yrg-control dump -o dump.json         # снять все известные параметры
./yrg-control diff before.json after.json
./yrg-control params                    # карта параметров
./yrg-control preset-recall 99
./yrg-control preset-store 99
```

Qt-панель собирается отдельно:

```bash
cmake -S ui/qt -B ui/qt/build -G Ninja -DCMAKE_BUILD_TYPE=Release
cmake --build ui/qt/build -j 2
./ui/qt/build/nobody-rocks-guitar-zero
```

На Linux панель использует нативный ALSA sequencer; в сборках для Windows
(WinMM) и macOS (CoreMIDI) автоматически включается встроенный бэкенд
RtMidi. На Linux его можно включить для проверки опцией
`-DNRGZ_USE_RTMIDI=ON`.

GitHub Actions (`.github/workflows/build.yml`) собирает и проверяет проект,
выдавая Windows `.zip`, macOS `.dmg`, Linux `.tar.gz`, обновляемый
`.AppImage` + `.zsync` и Arch `.pkg.tar.zst`. Пуш тега `v*` публикует эти
файлы в GitHub Release. В AppImage встроена информация AppImageUpdate,
указывающая на релизы репозитория, поэтому AppImageUpdate / AppImageUpdater
могут обновлять его на месте. Подробности — в `packaging/README.md`.

## Протокол (вскрыт и проверен на устройстве)

Заголовок всех сообщений — `F0 00 01 67`.

| Действие | Сообщение |
|---|---|
| чтение | `F0 00 01 67 10 <page> <index> F7` |
| ответ | `F0 00 01 67 7B <page> <index> <7 байт> <chk> F7` |
| запись | `F0 00 01 67 00 <param> <value> F7` |
| применить | `F0 00 01 67 00 10 F7` |
| выбрать пресет | `F0 00 01 67 00 01 <n> F7` |
| сохранить пресет | `00 10` (apply) + panic: All Notes Off (`7B`) и Reset All Controllers (`79`) по 16 каналам |

Контрольная сумма ответов: `sum(байты после F0 до chk) & 0x7F`.

Подробности, таблица адресов и статусы подтверждения — в
`yrg-control/docs/protocol-recovery.md`.

## Транспорт

Панель `YRG_App` под Wine держит ALSA sequencer (клиент `WINE midi driver`) и
пишет в порт гитары `28:0`; далее байты идут по bulk-эндпоинтам `0x01`/`0x82`
class-compliant MIDI-устройства. Пассивно подписаться на порт панели нельзя
(нет capability чтения) — трафик снимался через usbmon.

Qt-панель использует нативный ALSA sequencer на Linux, WinMM на Windows и
CoreMIDI на macOS (встроенный RtMidi 6.0.0). Сам `yrg-control` остаётся
Linux-only и работает через ALSA rawmidi/sequencer.

## Проверка

```bash
cd yrg-control && python3 -m unittest discover -s tests
cd ../yrg1000-linux && make test
```

## Ограничения

- `preset-store` пишет во флеш инструмента и намеренно не проверялся.
- Не все адреса параметров сопоставлены с полями панели; способ добить —
  `dump` + правка одного поля в панели + `diff`.
- Команды режима обновления прошивки не перехватывались и не воспроизводятся.
- Сборки для Windows и macOS делает GitHub Actions, но на реальной гитаре под
  этими системами они ещё не проверялись.
- `.dmg` для macOS подписан ad-hoc и не нотаризован, поэтому Gatekeeper
  предупреждает при первом запуске. Обновляемый AppImage собран на Ubuntu 22.04
  и требует glibc 2.35 или новее.

## Лицензия

MIT — см. [LICENSE](LICENSE). Встроенная библиотека RtMidi распространяется по
собственной MIT-подобной лицензии в `ui/qt/third_party/rtmidi/LICENSE`.
