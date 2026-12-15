#include "device.h"

#include <QByteArray>
#include <QElapsedTimer>
#include <QFile>
#include <QRegularExpression>
#include <QStringList>
#include <QThread>
#include <QVector>

#ifdef NRGZ_USE_RTMIDI
#include "RtMidi.h"
#include <QMutex>
#include <QMutexLocker>
#include <QQueue>
#include <QtGlobal>
#include <exception>
#include <memory>
#include <vector>
#else
#include <alsa/asoundlib.h>
#include <poll.h>
#endif

#include <algorithm>
#include <cstring>

namespace {

struct ScalarSpec {
    const char *key;
    int page;
    int index;
    int offset;
    int valueIndex;
    bool flag;
    bool inverted;
};

const ScalarSpec kScalars[] = {
    {"global_volume", 0x00, 0x02, 0, 0, false, false},
    {"preset", 0x00, 0x01, 0, 0, false, false},
    {"left_handed", 0x00, 0x12, 0, 0, true, false},
    {"guitar_on", 0x01, 0x00, 0, 0, true, false},
    {"guitar_value", 0x01, 0x01, 1, 0, false, false},
    {"volume_guitar", 0x01, 0x02, 0, 0, false, false},
    {"transpose", 0x01, 0x03, -64, 0, false, false},
    {"velocity_table_guitar", 0x01, 0x04, 1, 0, false, false},
    {"synth_on", 0x02, 0x00, 0, 0, true, false},
    {"synth_value", 0x02, 0x01, 1, 0, false, false},
    {"volume_synth", 0x02, 0x02, 0, 0, false, false},
    {"velocity_table_synth", 0x02, 0x04, 1, 0, false, false},
    {"patch", 0x03, 0x01, 1, 0, false, false},
    {"velocity_table_midi", 0x03, 0x04, 1, 0, false, false},
    {"midi_channel", 0x03, 0x05, 1, 0, false, false},
    {"track", 0x04, 0x01, 1, 0, false, false},
    {"volume_track", 0x04, 0x02, 0, 0, false, false},
    {"open_tuning", 0x05, 0x00, 0, 0, true, false},
    {"open_tuning_value", 0x05, 0x01, 0, 0, false, false},
    {"auto_silence", 0x05, 0x02, 0, 0, true, false},
    {"tap_mode", 0x06, 0x00, 0, 0, true, false},
    {"velocity", 0x06, 0x02, 0, 0, false, false},
    {"slide_mode", 0x07, 0x00, 0, 0, true, false},
    {"slide_range", 0x07, 0x01, 0, 0, false, false},
    {"whammy", 0x07, 0x02, 0, 0, false, false},
    {"you_rock", 0x08, 0x00, 0, 0, true, false},
    {"you_rock_value", 0x08, 0x01, 1, 0, false, false},
    {"mod_depth", 0x09, 0x00, 0, 1, false, false},
    {"mod_speed", 0x09, 0x01, 0, 1, false, false},
    {"sensitivity", 0x0A, 0x00, 1, 0, false, false},
    {"hammer_predelay", 0x0A, 0x03, 0, 0, false, false},
    {"hammer_decay", 0x0A, 0x06, 0, 0, false, false},
    {"crosstalk", 0x0A, 0x07, 0, 0, true, false},
    {"hammer_enable", 0x0A, 0x08, 0, 0, true, false},
    {"open_string_damping", 0x0A, 0x09, 0, 0, true, false},
};

const ScalarSpec *findSpec(const QString &key) {
    for (const auto &spec : kScalars) {
        if (key == QLatin1String(spec.key)) return &spec;
    }
    return nullptr;
}

QByteArray sysex(std::initializer_list<int> bytes) {
    QByteArray out;
    out.reserve(int(bytes.size()) + 2);
    out.append(char(0xF0));
    for (int b : bytes) out.append(char(b & 0xFF));
    out.append(char(0xF7));
    return out;
}

QByteArray requestFrame(int page, int index, const QVector<int> &extra) {
    QByteArray out;
    out.append(char(0xF0));
    out.append(char(0x00));
    out.append(char(0x01));
    out.append(char(0x67));
    out.append(char(0x10));
    out.append(char(page & 0x7F));
    out.append(char(index & 0x7F));
    for (int value : extra) out.append(char(value & 0x7F));
    out.append(char(0xF7));
    return out;
}

QByteArray writeParamFrame(int page, int index, int value) {
    return sysex({0x00, 0x01, 0x67, page & 0x7F, index & 0x7F, value & 0x7F});
}

bool buildScalarFrame(const QString &key, const QVariant &value, QByteArray &frame, QString &error) {
    const ScalarSpec *spec = findSpec(key);
    if (!spec) {
        error = QStringLiteral("unknown parameter %1").arg(key);
        return false;
    }
    int raw = 0;
    if (spec->flag) {
        const bool on = value.toBool();
        if (spec->inverted) raw = on ? 0 : 1;
        else raw = on ? 1 : 0;
    } else {
        raw = std::clamp(value.toInt() - spec->offset, 0, 127);
    }
    if (key == QLatin1String("mod_depth") || key == QLatin1String("mod_speed")) {
        frame = sysex({0x00, 0x01, 0x67, spec->page & 0x7F, spec->index & 0x7F, 0x01, raw & 0x7F});
    } else {
        frame = writeParamFrame(spec->page, spec->index, raw);
    }
    return true;
}


QByteArray applyFrame() {
    return sysex({0x00, 0x01, 0x67, 0x00, 0x10});
}

QByteArray selectPresetFrame(int number) {
    return writeParamFrame(0x00, 0x01, number);
}

QByteArray resetCurrentFrame() {
    return sysex({0x00, 0x01, 0x67, 0x16, 0x18});
}

QByteArray resetAllFrame() {
    return sysex({0x00, 0x01, 0x67, 0x18});
}

QByteArray stringGainFrame(int sub, int value) {
    return sysex({0x00, 0x01, 0x67, 0x0A, 0x0A, sub & 0x7F, value & 0x7F});
}

QByteArray tuningFrame(int slot, const QVariantList &notes) {
    QByteArray out;
    out.append(char(0xF0));
    out.append(char(0x00));
    out.append(char(0x01));
    out.append(char(0x67));
    out.append(char(0x05));
    out.append(char(0x20));
    out.append(char(std::clamp(slot, 0, 8)));
    for (int i = 0; i < 6; ++i) out.append(char(notes.value(i).toInt() & 0x7F));
    out.append(char(0x00));
    out.append(char(0x00));
    out.append(char(0xF7));
    return out;
}

bool parseFrame(const QByteArray &msg, int &cmd, int &page, int &index, QVector<int> &values) {
    if (msg.size() < 7) return false;
    if (static_cast<unsigned char>(msg.at(0)) != 0xF0 ||
        static_cast<unsigned char>(msg.at(1)) != 0x00 ||
        static_cast<unsigned char>(msg.at(2)) != 0x01 ||
        static_cast<unsigned char>(msg.at(3)) != 0x67 ||
        static_cast<unsigned char>(msg.at(msg.size() - 1)) != 0xF7) {
        return false;
    }
    const QByteArray body = msg.mid(1, msg.size() - 3);
    int sum = 0;
    for (char c : body) sum = (sum + static_cast<unsigned char>(c)) & 0x7F;
    if (sum != static_cast<unsigned char>(msg.at(msg.size() - 2))) return false;
    cmd = static_cast<unsigned char>(msg.at(4));
    if (cmd != 0x7B) return true;
    if (msg.size() < 9) return false;
    page = static_cast<unsigned char>(msg.at(5));
    index = static_cast<unsigned char>(msg.at(6));
    values.clear();
    for (int i = 7; i < msg.size() - 2; ++i) {
        values.append(static_cast<unsigned char>(msg.at(i)));
    }
    return true;
}

#ifndef NRGZ_USE_RTMIDI
struct Candidate {
    int client = -1;
    int port = -1;
    QString clientName;
    QString portName;
};

QVector<Candidate> findPorts() {
    QVector<Candidate> out;
    QFile file("/proc/asound/seq/clients");
    if (!file.open(QIODevice::ReadOnly | QIODevice::Text)) return out;
    const QRegularExpression clientRe("^\\s*Client\\s+(\\d+)\\s+:\\s+\"([^\"]*)\"");
    const QRegularExpression portRe("^\\s*Port\\s+(\\d+)\\s+:\\s+\"([^\"]*)\"");
    const QByteArray contents = file.readAll();
    const QList<QByteArray> lines = contents.split('\n');
    int currentClient = -1;
    QString currentName;
    bool interested = false;
    for (const QByteArray &raw : lines) {
        const QString line = QString::fromUtf8(raw);
        auto cm = clientRe.match(line);
        if (cm.hasMatch()) {
            currentClient = cm.captured(1).toInt();
            currentName = cm.captured(2);
            interested = currentName.contains("you rock", Qt::CaseInsensitive);
            continue;
        }
        auto pm = portRe.match(line);
        if (pm.hasMatch() && interested && currentClient >= 0) {
            out.append({currentClient, pm.captured(1).toInt(), currentName, pm.captured(2)});
        }
    }
    return out;
}
#endif  // NRGZ_USE_RTMIDI

}  // namespace

struct YrgDevice::Impl {
#ifdef NRGZ_USE_RTMIDI
    std::unique_ptr<RtMidiIn> midiIn;
    std::unique_ptr<RtMidiOut> midiOut;
    QMutex queueMutex;
    QQueue<QByteArray> queue;
    bool opened = false;
    unsigned int inputIndex = 0;
    unsigned int outputIndex = 0;
    QString inputName;
    QString outputName;
#else
    snd_seq_t *seq = nullptr;
    int port = -1;
    int clientId = -1;
    int destClient = -1;
    int destPort = -1;
    QString destName;
    QString destPortName;
    QString lastPath;
    snd_midi_event_t *parser = nullptr;
#endif
    QString preferredPort;

    ~Impl() { close(); }

#ifdef NRGZ_USE_RTMIDI
    static void midiCallback(double, std::vector<unsigned char> *message, void *userData) {
        auto *self = static_cast<Impl *>(userData);
        if (!self || !message || message->empty()) return;
        const QByteArray data(reinterpret_cast<const char *>(message->data()), int(message->size()));
        QMutexLocker locker(&self->queueMutex);
        self->queue.enqueue(data);
    }
#endif

    bool isOpen() const {
#ifdef NRGZ_USE_RTMIDI
        return opened && midiIn && midiOut;
#else
        return seq != nullptr;
#endif
    }

    QString backendName() const {
#ifdef NRGZ_USE_RTMIDI
#ifdef Q_OS_WIN
        return QStringLiteral("WinMM (RtMidi)");
#elif defined(Q_OS_MACOS)
        return QStringLiteral("CoreMIDI (RtMidi)");
#else
        return QStringLiteral("RtMidi ALSA");
#endif
#else
        return QStringLiteral("ALSA sequencer");
#endif
    }

    QString deviceName() const {
#ifdef NRGZ_USE_RTMIDI
        return inputName;
#else
        return destName;
#endif
    }

    QString portDescription() const {
#ifdef NRGZ_USE_RTMIDI
        return QStringLiteral("input %1 (%2), output %3 (%4)")
            .arg(inputIndex)
            .arg(inputName)
            .arg(outputIndex)
            .arg(outputName);
#else
        return QStringLiteral("port %1, client %2:%3")
            .arg(destPortName)
            .arg(destClient)
            .arg(destPort);
#endif
    }

    QString connectionDescription() const {
#ifdef NRGZ_USE_RTMIDI
        return QStringLiteral("RtMidi input %1 / output %2  %3")
            .arg(inputIndex)
            .arg(outputIndex)
            .arg(inputName);
#else
        return lastPath;
#endif
    }

    void close() {
#ifdef NRGZ_USE_RTMIDI
        opened = false;
        if (midiIn) {
            midiIn->closePort();
            midiIn.reset();
        }
        if (midiOut) {
            midiOut->closePort();
            midiOut.reset();
        }
        {
            QMutexLocker locker(&queueMutex);
            queue.clear();
        }
        inputIndex = 0;
        outputIndex = 0;
        inputName.clear();
        outputName.clear();
#else
        if (parser) {
            snd_midi_event_free(parser);
            parser = nullptr;
        }
        if (seq) {
            snd_seq_close(seq);
            seq = nullptr;
        }
        port = -1;
        clientId = -1;
        destClient = -1;
        destPort = -1;
        destName.clear();
        destPortName.clear();
        lastPath.clear();
#endif
    }

    bool sendRaw(const QByteArray &data, QString &error) {
        if (!isOpen()) {
            error = QStringLiteral("device is not open");
            return false;
        }
#ifdef NRGZ_USE_RTMIDI
        if (data.isEmpty()) return true;
        try {
            const auto *bytes = reinterpret_cast<const unsigned char *>(data.constData());
            midiOut->sendMessage(bytes, static_cast<size_t>(data.size()));
        } catch (const RtMidiError &e) {
            error = QString::fromStdString(e.getMessage());
            return false;
        } catch (const std::exception &e) {
            error = QString::fromLocal8Bit(e.what());
            return false;
        }
        return true;
#else
        const auto *bytes = reinterpret_cast<const unsigned char *>(data.constData());
        int pos = 0;
        while (pos < data.size()) {
            snd_seq_event_t ev {};
            const long used = snd_midi_event_encode(parser, bytes + pos, data.size() - pos, &ev);
            if (used < 0) {
                error = QStringLiteral("MIDI encode: %1").arg(QString::fromLocal8Bit(snd_strerror(int(used))));
                return false;
            }
            if (used == 0) {
                error = QStringLiteral("incomplete MIDI message");
                return false;
            }
            pos += int(used);
            if (ev.type == 0) continue;
            ev.source.client = static_cast<unsigned char>(clientId & 0xFF);
            ev.source.port = static_cast<unsigned char>(port & 0xFF);
            ev.dest.client = static_cast<unsigned char>(destClient & 0xFF);
            ev.dest.port = static_cast<unsigned char>(destPort & 0xFF);
            ev.queue = SND_SEQ_QUEUE_DIRECT;
            int rc = snd_seq_event_output(seq, &ev);
            if (rc < 0) {
                error = QStringLiteral("ALSA output: %1").arg(QString::fromLocal8Bit(snd_strerror(rc)));
                return false;
            }
            rc = snd_seq_drain_output(seq);
            if (rc < 0) {
                error = QStringLiteral("ALSA drain: %1").arg(QString::fromLocal8Bit(snd_strerror(rc)));
                return false;
            }
        }
        return true;
#endif
    }

    QByteArray readChunk(int timeoutMs) {
#ifdef NRGZ_USE_RTMIDI
        QElapsedTimer timer;
        timer.start();
        for (;;) {
            {
                QMutexLocker locker(&queueMutex);
                if (!queue.isEmpty()) return queue.dequeue();
            }
            const qint64 elapsed = timer.elapsed();
            if (elapsed >= timeoutMs) return {};
            const qint64 remaining = timeoutMs - elapsed;
            QThread::msleep(static_cast<unsigned long>(std::max<qint64>(1, std::min<qint64>(5, remaining))));
        }
#else
        if (!seq || !parser) return {};
        QElapsedTimer timer;
        timer.start();
        for (;;) {
            struct pollfd pfds[8];
            const int count = snd_seq_poll_descriptors(seq, pfds, 8, POLLIN);
            int left = timeoutMs - int(timer.elapsed());
            if (left < 0) left = 0;
            if (count <= 0) {
                if (left == 0) return {};
                QThread::msleep(5);
                continue;
            }
            const int ready = ::poll(pfds, static_cast<nfds_t>(count), left);
            if (ready <= 0) return {};
            snd_seq_event_t *ev = nullptr;
            const int rc = snd_seq_event_input(seq, &ev);
            if (rc < 0) {
                if (rc == -EAGAIN) {
                    if (timeoutMs == 0) return {};
                    continue;
                }
                return {};
            }
            if (!ev) continue;
            unsigned char buffer[4096];
            const long decoded = snd_midi_event_decode(parser, buffer, sizeof(buffer), ev);
            if (decoded > 0) return QByteArray(reinterpret_cast<const char *>(buffer), int(decoded));
            if (ev->type == SND_SEQ_EVENT_SYSEX && ev->data.ext.len > 0 && ev->data.ext.ptr) {
                return QByteArray(static_cast<const char *>(ev->data.ext.ptr), int(ev->data.ext.len));
            }
            if (timeoutMs == 0) return {};
        }
#endif
    }

    void drainInput() {
#ifdef NRGZ_USE_RTMIDI
        QMutexLocker locker(&queueMutex);
        queue.clear();
#else
        for (int i = 0; i < 128; ++i) {
            if (readChunk(0).isEmpty()) break;
        }
#endif
    }

    bool readReply(int page, int index, const QVector<int> &extra, QVector<int> &values, int timeoutMs) {
        values.clear();
        if (!isOpen()) return false;
        drainInput();
        QString error;
        if (!sendRaw(requestFrame(page, index, extra), error)) return false;
        QByteArray buffer;
        QElapsedTimer timer;
        timer.start();
        while (timer.elapsed() < timeoutMs) {
            const int remain = timeoutMs - int(timer.elapsed());
            const QByteArray chunk = readChunk(std::max(5, std::min(50, remain)));
            if (!chunk.isEmpty()) buffer.append(chunk);
            for (;;) {
                const int start = buffer.indexOf(char(0xF0));
                if (start < 0) {
                    buffer.clear();
                    break;
                }
                if (start > 0) buffer.remove(0, start);
                const int end = buffer.indexOf(char(0xF7), 1);
                if (end < 0) break;
                const QByteArray frame = buffer.left(end + 1);
                buffer.remove(0, end + 1);
                int cmd = 0;
                int gotPage = 0;
                int gotIndex = 0;
                QVector<int> gotValues;
                if (parseFrame(frame, cmd, gotPage, gotIndex, gotValues) &&
                    cmd == 0x7B && gotPage == page && gotIndex == index) {
                    values = gotValues;
                    return true;
                }
            }
            if (chunk.isEmpty() && timer.elapsed() >= timeoutMs) break;
        }
        return false;
    }

#ifndef NRGZ_USE_RTMIDI
    bool openCandidate(const Candidate &candidate, QString &error) {
        snd_seq_t *newSeq = nullptr;
        int rc = snd_seq_open(&newSeq, "default", SND_SEQ_OPEN_DUPLEX, SND_SEQ_NONBLOCK);
        if (rc < 0) {
            error = QStringLiteral("ALSA open: %1").arg(QString::fromLocal8Bit(snd_strerror(rc)));
            return false;
        }
        snd_seq_set_client_name(newSeq, "Nobody Rocks Guitar Zero");
        const int newClientId = snd_seq_client_id(newSeq);
        const unsigned int caps = SND_SEQ_PORT_CAP_READ | SND_SEQ_PORT_CAP_WRITE |
                                  SND_SEQ_PORT_CAP_SUBS_READ | SND_SEQ_PORT_CAP_SUBS_WRITE;
        const unsigned int types = SND_SEQ_PORT_TYPE_MIDI_GENERIC | SND_SEQ_PORT_TYPE_APPLICATION;
        const int newPort = snd_seq_create_simple_port(newSeq, "io", caps, types);
        if (newPort < 0) {
            error = QStringLiteral("ALSA port: %1").arg(QString::fromLocal8Bit(snd_strerror(newPort)));
            snd_seq_close(newSeq);
            return false;
        }
        rc = snd_seq_connect_to(newSeq, newPort, candidate.client, candidate.port);
        if (rc < 0) {
            error = QStringLiteral("ALSA connect out: %1").arg(QString::fromLocal8Bit(snd_strerror(rc)));
            snd_seq_close(newSeq);
            return false;
        }
        rc = snd_seq_connect_from(newSeq, newPort, candidate.client, candidate.port);
        if (rc < 0) {
            error = QStringLiteral("ALSA connect in: %1").arg(QString::fromLocal8Bit(snd_strerror(rc)));
            snd_seq_close(newSeq);
            return false;
        }
        snd_midi_event_t *newParser = nullptr;
        rc = snd_midi_event_new(4096, &newParser);
        if (rc < 0 || !newParser) {
            error = QStringLiteral("ALSA MIDI parser: %1").arg(QString::fromLocal8Bit(snd_strerror(rc)));
            snd_seq_close(newSeq);
            return false;
        }
        snd_midi_event_no_status(newParser, 0);

        seq = newSeq;
        port = newPort;
        clientId = newClientId;
        parser = newParser;
        destClient = candidate.client;
        destPort = candidate.port;
        destName = candidate.clientName;
        destPortName = candidate.portName;
        lastPath = QStringLiteral("seq client %1:%2  %3").arg(destClient).arg(destPort).arg(destName);

        QVector<int> probe;
        if (!readReply(0x00, 0x01, {}, probe, 300)) {
            error = QStringLiteral("no reply from %1").arg(destName);
            close();
            return false;
        }
        return true;
    }
#endif  // NRGZ_USE_RTMIDI

    bool open(QString &error) {
        if (isOpen()) return true;
#ifdef NRGZ_USE_RTMIDI
        close();
        try {
            auto in = std::make_unique<RtMidiIn>(RtMidi::UNSPECIFIED, "Nobody Rocks Guitar Zero Input");
            auto out = std::make_unique<RtMidiOut>(RtMidi::UNSPECIFIED, "Nobody Rocks Guitar Zero Output");
            const QString match = preferredPort.trimmed().isEmpty()
                                      ? QStringLiteral("you rock")
                                      : preferredPort.trimmed();
            auto findPort = [&](RtMidi &device, const QString &kind, unsigned int &index, QString &name) -> bool {
                const unsigned int count = device.getPortCount();
                QStringList names;
                for (unsigned int i = 0; i < count; ++i) {
                    names.append(QString::fromStdString(device.getPortName(i)));
                }
                bool numeric = false;
                const int wanted = match.toInt(&numeric);
                if (numeric) {
                    if (wanted >= 0 && wanted < int(count)) {
                        index = static_cast<unsigned int>(wanted);
                        name = names.at(wanted);
                        return true;
                    }
                    error = QStringLiteral("%1 port index %2 is out of range (0..%3)")
                                .arg(kind)
                                .arg(wanted)
                                .arg(count == 0 ? -1 : int(count) - 1);
                    return false;
                }
                for (unsigned int i = 0; i < count; ++i) {
                    if (names.at(int(i)).contains(match, Qt::CaseInsensitive)) {
                        index = i;
                        name = names.at(int(i));
                        return true;
                    }
                }
                if (names.isEmpty()) {
                    error = QStringLiteral("no MIDI %1 ports found").arg(kind);
                } else {
                    error = QStringLiteral("no MIDI %1 port matching \"%2\" (available: %3)")
                                .arg(kind)
                                .arg(match)
                                .arg(names.join(QStringLiteral("; ")));
                }
                return false;
            };
            unsigned int inPort = 0;
            unsigned int outPort = 0;
            QString inPortName;
            QString outPortName;
            if (!findPort(*in, QStringLiteral("input"), inPort, inPortName)) return false;
            if (!findPort(*out, QStringLiteral("output"), outPort, outPortName)) return false;

            in->ignoreTypes(false, true, true);
            in->setCallback(&Impl::midiCallback, this);
            in->openPort(inPort, "Nobody Rocks Guitar Zero Input");
            out->openPort(outPort, "Nobody Rocks Guitar Zero Output");

            midiIn = std::move(in);
            midiOut = std::move(out);
            opened = true;
            inputIndex = inPort;
            outputIndex = outPort;
            inputName = inPortName.isEmpty() ? QStringLiteral("MIDI input %1").arg(inPort) : inPortName;
            outputName = outPortName.isEmpty() ? QStringLiteral("MIDI output %1").arg(outPort) : outPortName;

            QVector<int> probe;
            if (!readReply(0x00, 0x01, {}, probe, 500)) {
                error = QStringLiteral("no reply from \"%1\"").arg(inputName);
                close();
                return false;
            }
            return true;
        } catch (const RtMidiError &e) {
            error = QString::fromStdString(e.getMessage());
            close();
            return false;
        } catch (const std::exception &e) {
            error = QString::fromLocal8Bit(e.what());
            close();
            return false;
        }
#else
        QVector<Candidate> candidates = findPorts();
        if (candidates.isEmpty()) {
            error = QStringLiteral("no ALSA sequencer port matching \"you rock\"");
            return false;
        }
        if (!preferredPort.isEmpty()) {
            const int colon = preferredPort.indexOf(':');
            bool numericPort = false;
            int wantClient = 0;
            int wantPort = 0;
            if (colon > 0 && colon + 1 < preferredPort.size()) {
                bool okClient = false;
                bool okPort = false;
                wantClient = preferredPort.left(colon).toInt(&okClient, 0);
                wantPort = preferredPort.mid(colon + 1).toInt(&okPort, 0);
                numericPort = okClient && okPort;
            }
            QVector<Candidate> filtered;
            for (const Candidate &candidate : candidates) {
                if (numericPort) {
                    if (candidate.client == wantClient && candidate.port == wantPort) {
                        filtered.append(candidate);
                    }
                } else if (candidate.clientName.contains(preferredPort, Qt::CaseInsensitive) ||
                           candidate.portName.contains(preferredPort, Qt::CaseInsensitive)) {
                    filtered.append(candidate);
                }
            }
            if (filtered.isEmpty()) {
                error = numericPort
                            ? QStringLiteral("ALSA port %1 not found").arg(preferredPort)
                            : QStringLiteral("no ALSA sequencer port matching \"%1\"")
                                  .arg(preferredPort);
                return false;
            }
            candidates = filtered;
        }
        QStringList errors;
        for (const Candidate &candidate : candidates) {
            QString oneError;
            if (openCandidate(candidate, oneError)) return true;
            errors.append(QStringLiteral("%1:%2: %3")
                              .arg(candidate.client)
                              .arg(candidate.port)
                              .arg(oneError));
            close();
        }
        error = errors.join(QStringLiteral("; "));
        return false;
#endif
    }

    DeviceState readState() {
        DeviceState state;
        if (!open(state.error)) return state;
        state.ok = true;
        state.backend = backendName();
        state.deviceName = deviceName();
        state.devicePath = connectionDescription();

        QVariantMap &params = state.params;
        QVector<int> values;
        for (const ScalarSpec &spec : kScalars) {
            const QString key = QString::fromLatin1(spec.key);
            if (key == QLatin1String("global_volume")) continue;  // write-only on the device
            if (!readReply(spec.page, spec.index, {}, values, 300) || values.isEmpty()) continue;
            if (spec.flag) {
                const bool raw = values.at(0) != 0;
                params.insert(key, spec.inverted ? !raw : raw);
            } else if (spec.valueIndex < values.size()) {
                params.insert(key, values.at(spec.valueIndex) + spec.offset);
            }
        }

        if (readReply(0x0A, 0x0A, {}, values, 300) && values.size() >= 6) {
            QVariantList gains;
            for (int i = 0; i < 6; ++i) gains.append(values.at(i));
            params.insert(QStringLiteral("string_gain"), gains);
        }

        QVariantList customSlots;
        for (int sub = 0; sub < 9; ++sub) {
            QVector<int> slotNotes;
            if (readReply(0x05, 0x20, {sub}, values, 300) && values.size() >= 9) {
                for (int i = 3; i < 9; ++i) slotNotes.append(values.at(i));
            }
            for (int note : slotNotes) customSlots.append(note);
        }
        params.insert(QStringLiteral("custom_tuning_slots"), customSlots);
        const int rawTuningNumber = params.value(QStringLiteral("open_tuning_value"), 1).toInt();
        const int activeSlot = rawTuningNumber >= 119 ? std::clamp(127 - rawTuningNumber, 0, 8) : 0;
        QVariantList activeNotes;
        for (int i = 0; i < 6; ++i) {
            const int index = activeSlot * 6 + i;
            if (index < customSlots.size()) activeNotes.append(customSlots.at(index));
        }
        if (activeNotes.size() == 6) {
            params.insert(QStringLiteral("custom_tuning"), activeNotes);
        }

        return state;
    }

    TuningState readTuning() {
        TuningState tuning;
        if (!open(tuning.error)) {
            tuning.exitCode = 2;
            return tuning;
        }

        QVector<int> values;
        if (!readReply(0x05, 0x00, {}, values, 500) || values.isEmpty()) {
            tuning.error = QStringLiteral("no reply for Open Tuning (05:00)");
            tuning.exitCode = 3;
            return tuning;
        }
        const bool openTuning = values.at(0) != 0;

        if (!readReply(0x01, 0x03, {}, values, 500) || values.isEmpty()) {
            tuning.error = QStringLiteral("no reply for Transpose (01:03)");
            tuning.exitCode = 3;
            return tuning;
        }
        const int transpose = values.at(0) - 64;

        static const QVector<int> kStandard = {40, 45, 50, 55, 59, 64};
        int customSlot = 0;
        if (readReply(0x05, 0x01, {}, values, 500) && !values.isEmpty()) {
            const int rawTuningNumber = values.at(0);
            if (rawTuningNumber >= 119 && rawTuningNumber <= 127) {
                customSlot = 127 - rawTuningNumber;
            }
        }
        QVector<int> custom = kStandard;
        if (readReply(0x05, 0x20, {customSlot}, values, 500) && values.size() >= 9) {
            custom.clear();
            for (int i = 3; i < 9; ++i) custom.append(values.at(i));
        }

        int midiChannel = 0;
        if (readReply(0x03, 0x05, {}, values, 500) && !values.isEmpty()) {
            midiChannel = values.at(0) + 1;
        }

        // The Transpose setting affects the internal GUITAR/SYNTH layers, not
        // the MIDI notes sent by the controller; the open strings are the
        // selected tuning (custom notes in open-tuning mode, otherwise E).
        const QVector<int> &notes = openTuning ? custom : kStandard;
        QVector<int> base;
        base.reserve(notes.size());
        for (int note : notes) base.append(std::clamp(note, 0, 127));

        tuning.ok = true;
        tuning.exitCode = 0;
        tuning.openTuning = openTuning;
        tuning.transpose = transpose;
        tuning.custom = custom;
        tuning.midiChannel = midiChannel;
        tuning.base = base;
        return tuning;
    }

    PresetInfo readPresetInfo(int number, int settleMs) {
        PresetInfo info;
        info.number = number;
        QString error;
        if (!open(error)) {
            info.error = error;
            return info;
        }
        if (!sendRaw(selectPresetFrame(number), error)) {
            close();
            info.error = error;
            return info;
        }
        if (settleMs > 0) QThread::msleep(static_cast<unsigned long>(settleMs));
        const DeviceState state = readState();
        if (!state.ok) {
            info.error = state.error;
            return info;
        }
        info = makePresetInfo(number, state.params);
        info.ok = true;
        return info;
    }
};

PresetInfo makePresetInfo(int number, const QVariantMap &params) {
    PresetInfo info;
    info.number = std::clamp(number, 1, 99);
    info.ok = true;
    info.openTuning = params.value(QStringLiteral("open_tuning")).toBool();
    const int rawNumber = params.value(QStringLiteral("open_tuning_value"), 1).toInt();
    info.openTuningValue = rawNumber >= 119 ? rawNumber - 128 : rawNumber;
    const QVariantList custom = params.value(QStringLiteral("custom_tuning")).toList();
    for (const QVariant &value : custom) info.customNotes.append(value.toInt());
    info.patch = params.value(QStringLiteral("patch")).toInt();
    info.midiChannel = params.value(QStringLiteral("midi_channel")).toInt();
    info.volumeGuitar = params.value(QStringLiteral("volume_guitar")).toInt();
    info.volumeSynth = params.value(QStringLiteral("volume_synth")).toInt();
    info.volumeTrack = params.value(QStringLiteral("volume_track")).toInt();
    info.guitarValue = params.value(QStringLiteral("guitar_value")).toInt();
    info.synthValue = params.value(QStringLiteral("synth_value")).toInt();
    info.track = params.value(QStringLiteral("track")).toInt();
    info.velocity = params.value(QStringLiteral("velocity")).toInt();
    info.transpose = params.value(QStringLiteral("transpose")).toInt();
    info.guitarOn = params.value(QStringLiteral("guitar_on")).toBool();
    info.synthOn = params.value(QStringLiteral("synth_on")).toBool();
    info.youRock = params.value(QStringLiteral("you_rock")).toBool();
    info.tapMode = params.value(QStringLiteral("tap_mode")).toBool();
    info.slideMode = params.value(QStringLiteral("slide_mode")).toBool();
    info.leftHanded = params.value(QStringLiteral("left_handed")).toBool();
    info.params = params;
    return info;
}

YrgDevice::YrgDevice(const QString &preferredPort, QObject *parent)
    : QObject(parent), d(std::make_unique<Impl>()) {
    d->preferredPort = preferredPort;
    qRegisterMetaType<PresetInfo>("PresetInfo");
}

YrgDevice::~YrgDevice() = default;

TuningState YrgDevice::readTuning() {
    return d->readTuning();
}

void YrgDevice::refresh() {
    emit stateReady(d->readState());
}

void YrgDevice::writeScalar(const QString &key, const QVariant &value) {
    QByteArray frame;
    QString error;
    if (!buildScalarFrame(key, value, frame, error)) {
        emit writeResult(key, false, error);
        return;
    }
    if (!d->open(error)) {
        emit writeResult(key, false, error);
        return;
    }
    if (!d->sendRaw(frame, error)) {
        d->close();
        emit writeResult(key, false, error);
        return;
    }
    emit writeResult(key, true, {});
}

void YrgDevice::writeStringGain(int sub, int value) {
    QString error;
    if (!d->open(error)) {
        emit gainResult(sub, false, error);
        return;
    }
    const int clampedSub = std::clamp(sub, 0, 5);
    const int clampedValue = std::clamp(value, 0, 127);
    if (!d->sendRaw(stringGainFrame(clampedSub, clampedValue), error)) {
        d->close();
        emit gainResult(sub, false, error);
        return;
    }
    emit gainResult(sub, true, {});
}

void YrgDevice::writeCustomTuning(int slot, const QVariantList &notes) {
    QString error;
    if (notes.size() != 6) {
        emit tuningResult(false, QStringLiteral("six notes required"));
        return;
    }
    if (!d->open(error)) {
        emit tuningResult(false, error);
        return;
    }
    if (!d->sendRaw(tuningFrame(slot, notes), error)) {
        d->close();
        emit tuningResult(false, error);
        return;
    }
    emit tuningResult(true, {});
}

void YrgDevice::selectPreset(int number) {
    QString error;
    if (!d->open(error)) {
        emit presetSelected(false, error);
        return;
    }
    if (!d->sendRaw(selectPresetFrame(std::clamp(number, 1, 99)), error)) {
        d->close();
        emit presetSelected(false, error);
        return;
    }
    emit presetSelected(true, {});
}

void YrgDevice::dumpAllPresets(int restorePreset) {
    const int restore = std::clamp(restorePreset, 1, 99);
    QString error;
    if (!d->open(error)) {
        emit presetDumpFinished(false, error, 0);
        return;
    }
    int readCount = 0;
    for (int number = 1; number <= 99; ++number) {
        const PresetInfo info = d->readPresetInfo(number, 60);
        if (!info.ok) {
            QString ignored;
            if (d->open(ignored)) {
                d->sendRaw(selectPresetFrame(restore), ignored);
                QThread::msleep(60);
            }
            emit presetDumpFinished(false,
                                    QStringLiteral("Preset %1: %2").arg(number).arg(info.error),
                                    readCount);
            return;
        }
        ++readCount;
        emit presetInfoReady(info);
        emit presetDumpProgress(number, 99);
    }
    QString restoreError;
    if (!d->sendRaw(selectPresetFrame(restore), restoreError)) {
        d->close();
        emit presetDumpFinished(false,
                                QStringLiteral("Could not restore preset %1: %2")
                                    .arg(restore)
                                    .arg(restoreError),
                                readCount);
        return;
    }
    QThread::msleep(60);
    emit presetDumpFinished(true, {}, readCount);
}

void YrgDevice::savePreset() {
    QString error;
    if (!d->open(error)) {
        emit saved(false, error);
        return;
    }
    if (!d->sendRaw(applyFrame(), error)) {
        d->close();
        emit saved(false, error);
        return;
    }
    QThread::msleep(250);
    static const int kPanicControllers[] = {0x7B, 0x79};
    for (int channel = 0; channel < 16; ++channel) {
        for (int controller : kPanicControllers) {
            QByteArray frame;
            frame.append(char(0xB0 | channel));
            frame.append(char(controller));
            frame.append(char(0x00));
            if (!d->sendRaw(frame, error)) {
                d->close();
                emit saved(false, error);
                return;
            }
        }
    }
    QThread::msleep(150);
    emit saved(true, {});
}

void YrgDevice::resetCurrentPreset() {
    QString error;
    if (!d->open(error)) {
        emit resetFinished(false, false, error);
        return;
    }
    if (!d->sendRaw(resetCurrentFrame(), error)) {
        d->close();
        emit resetFinished(false, false, error);
        return;
    }
    emit resetFinished(false, true, {});
}

void YrgDevice::resetAllPresets() {
    QString error;
    if (!d->open(error)) {
        emit resetFinished(true, false, error);
        return;
    }
    if (!d->sendRaw(resetAllFrame(), error)) {
        d->close();
        emit resetFinished(true, false, error);
        return;
    }
    emit resetFinished(true, true, {});
}

void YrgDevice::applyParameters(const QVariantMap &params) {
    QString error;
    if (!d->open(error)) {
        emit parametersApplied(false, error, 0);
        return;
    }
    int count = 0;
    for (const ScalarSpec &spec : kScalars) {
        const QString key = QString::fromLatin1(spec.key);
        if (key == QLatin1String("preset")) continue;
        if (!params.contains(key)) continue;
        QByteArray frame;
        QVariant scalarValue = params.value(key);
        if (key == QLatin1String("open_tuning_value") && scalarValue.toInt() < 0) {
            scalarValue = scalarValue.toInt() + 128;
        }
        if (!buildScalarFrame(key, scalarValue, frame, error)) {
            emit parametersApplied(false, error, count);
            return;
        }
        if (!d->sendRaw(frame, error)) {
            d->close();
            emit parametersApplied(false, error, count);
            return;
        }
        ++count;
    }
    if (params.contains(QStringLiteral("string_gain"))) {
        const QVariantList gains = params.value(QStringLiteral("string_gain")).toList();
        for (int i = 0; i < 6 && i < gains.size(); ++i) {
            const int value = std::clamp(gains.at(i).toInt(), 0, 127);
            if (!d->sendRaw(stringGainFrame(i, value), error)) {
                d->close();
                emit parametersApplied(false, error, count);
                return;
            }
            ++count;
        }
    }
    if (params.contains(QStringLiteral("custom_tuning"))) {
        const QVariantList notes = params.value(QStringLiteral("custom_tuning")).toList();
        int customSlot = 0;
        if (params.contains(QStringLiteral("open_tuning_value"))) {
            const int value = params.value(QStringLiteral("open_tuning_value")).toInt();
            if (value < 0) {
                customSlot = std::clamp(-value - 1, 0, 8);
            } else if (value >= 119 && value <= 127) {
                customSlot = std::clamp(127 - value, 0, 8);
            }
        }
        if (notes.size() >= 6) {
            QVariantList six;
            for (int i = 0; i < 6; ++i) six.append(std::clamp(notes.at(i).toInt(), 0, 127));
            if (!d->sendRaw(tuningFrame(customSlot, six), error)) {
                d->close();
                emit parametersApplied(false, error, count);
                return;
            }
            ++count;
        }
    }
    if (count == 0) {
        emit parametersApplied(false, QStringLiteral("no recognized parameters in the state file"), 0);
        return;
    }
    d->drainInput();
    emit parametersApplied(true, {}, count);
}

void YrgDevice::requestInfo() {
    QString error;
    if (!d->open(error)) {
        emit infoReady(QStringLiteral("Device is not connected.\n%1").arg(error));
        return;
    }
    const QString info = QStringLiteral(
        "Backend: %1\n"
        "Device: %2\n"
        "Port: %3\n"
        "Connection: %4")
        .arg(d->backendName())
        .arg(d->deviceName())
        .arg(d->portDescription())
        .arg(d->connectionDescription());
    emit infoReady(info);
}

void YrgDevice::shutdown() {
    d->close();
}
