# NRGZ — You Rock Guitar YRG-1000 Gen 1 (Linux)

Рабочий репозиторий по инструменту You Rock Guitar YRG-1000 Gen 1: диагностика
USB/MIDI, вскрытый протокол конфигурации и инструменты вместо вендорской панели
`YRG_App` (под Wine).

## Структура

| Каталог | Что внутри |
|---|---|
| `yrg-control/` | Основной инструмент: CLI и библиотека на чистом Python (без сторонних пакетов), работа через ALSA rawmidi и ALSA sequencer |
| `yrg1000-linux/` | Диагностика USB-дескрипторов: разбор `lsusb -v`, проверка class-compliant MIDI, генерация udev-правил |
| `captures/` | Сырые захваты usbmon и снимки параметров, на которых вскрыт протокол |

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

## Протокол (вскрыт и проверен на устройстве)

Заголовок всех сообщений — `F0 00 01 67`.

| Действие | Сообщение |
|---|---|
| чтение | `F0 00 01 67 10 <page> <index> F7` |
| ответ | `F0 00 01 67 7B <page> <index> <7 байт> <chk> F7` |
| запись | `F0 00 01 67 00 <param> <value> F7` |
| применить | `F0 00 01 67 00 10 F7` |
| выбрать пресет | `F0 00 01 67 00 01 <n> F7` |
| сохранить пресет | `F0 00 01 67 02 02 <n> F7` |

Контрольная сумма ответов: `sum(байты после F0 до chk) & 0x7F`.

Подробности, таблица адресов и статусы подтверждения — в
`yrg-control/docs/protocol-recovery.md`.

## Транспорт

Панель `YRG_App` под Wine держит ALSA sequencer (клиент `WINE midi driver`) и
пишет в порт гитары `28:0`; далее байты идут по bulk-эндпоинтам `0x01`/`0x82`
class-compliant MIDI-устройства. Пассивно подписаться на порт панели нельзя
(нет capability чтения) — трафик снимался через usbmon.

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
