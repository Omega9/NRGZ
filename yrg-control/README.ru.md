# yrg-control

[English version](README.md)

Замена официальной панели управления You Rock Guitar YRG-1000 Gen 1 для Linux:
отправка и приём MIDI, профили параметров, графическая панель, запись и повтор
сообщений. Только стандартная библиотека Python 3.10+, без pip-зависимостей.

## Честно о состоянии

- Связь с гитарой идёт через ALSA sequencer (клиент `iii You Rock Guitar V0.00`,
  порт 28:0), поэтому работает параллельно с PipeWire и DAW. Если sequencer
  недоступен, набор падает на rawmidi-узел `/dev/snd/midiC3D0`; правда, этот узел
  обычно уже занят PipeWire и открывается только одним процессом.
- Проверено на подключённой гитаре: устройство найдено, сообщения отправляются,
  universal identity request уходит (ответа нет — гитара его, судя по всему, не
  поддерживает).
- **Протокол настроек официального приложения неизвестен.** В дампе дескрипторов
  (USB `21f3:1001`) только AudioControl и MIDIStreaming — значит, панель шлёт
  обычные MIDI-сообщения, но их номера и структура публично не документированы.
- Поэтому в поставке нет выдуманных «команд настройки»: есть профили, которые
  наполняются из перехвата трафика. Пока в комплекте один профиль —
  стандартные GM-контроллеры (`profiles/generic-midi.json`), реакция гитары на
  них не проверялась.
- Порядок снятия протокола: `docs/protocol-recovery.md`.

## Быстрый старт

```sh
./yrg-control list                       # какие MIDI-узлы есть
./yrg-control monitor --duration 5       # что приходит от гитары
./yrg-control cc 1 7 100                 # CC volume на канал 1
./yrg-control sysex "7E 7F 06 01"        # SysEx, F0/F7 добавятся сами
./yrg-control probe                      # universal identity request
./yrg-control panel --profile profiles/generic-midi.json
```

Устройство выбирается по подстроке имени, по умолчанию ищется `you rock`:

```sh
./yrg-control monitor --match "you rock"
./yrg-control monitor --device /dev/snd/midiC3D0
./yrg-control monitor --backend rawmidi
```

## Профили

Профиль — JSON с параметрами и действиями. Параметр типа `cc` шлёт контроллер,
типа `sysex` подставляет значение в шаблон:

```json
{
  "name": "Моя панель",
  "device": {"match": "you rock"},
  "channel": 1,
  "parameters": [
    {"id": "volume", "label": "Volume", "type": "cc", "cc": 7,
     "min": 0, "max": 127, "default": 100},
    {"id": "table", "label": "Velocity table", "type": "sysex",
     "template": "F0 00 00 00 01 0C 00 {v} F7", "min": 0, "max": 5}
  ],
  "actions": [
    {"label": "All notes off", "messages": ["B0 7B 00"]}
  ]
}
```

Слоты шаблона: `{v}` — один 7-битный байт, `{v14}` — два, `{v21}` — три;
ровно один слот на сообщение.

```sh
./yrg-control set --profile profiles/my.json --param volume --value 90
./yrg-control play --profile profiles/my.json --action "All notes off"
./yrg-control replay capture.jsonl --delay 0.1
```

`--dry-run` печатает байты и ничего не отправляет.

## Запись и повтор

`monitor --jsonl file.jsonl` пишет поток в JSONL: время, сырые байты, разобранное
событие. `replay` отправляет записанные байты обратно — так проверяются
последовательности, снятые с официального приложения, до того как они попадут
в профиль.

## Состав

```
yrg-control                запуск CLI
yrgctl/midi.py             rawmidi, сборка и разбор MIDI
yrgctl/profile.py          профили и шаблоны SysEx
yrgctl/cli.py              команды
yrgctl/gui.py              панель на Tk
profiles/generic-midi.json стандартные GM-контроллеры
docs/protocol-recovery.md  как снять протокол официальной панели
tests/                     офлайн-тесты сборки и разбора MIDI
```

## Тесты

```sh
python3 -m unittest discover -s tests -v
```

Тесты не требуют гитары: проверяются сборка сообщений, декодер потока,
разбор шаблонов и валидация профилей.

## Ограничения

- Запись прошивки и режим обновления не поддерживаются: это риск для инструмента,
  и в задачу не входит.
- Панель на Tk показывает только то, что есть в профиле; пустой профиль — пустая
  панель.
- Горячее переподключение не отслеживается: при потере устройства панель нужно
  открыть заново.
