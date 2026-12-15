#include "tuninglibrary.h"

#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QRegularExpression>
#include <QSaveFile>
#include <QSet>
#include <QUrl>
#include <QUrlQuery>

namespace {

QString expandUser(QString path) {
    if (path == QLatin1String("~")) return QDir::homePath();
    if (path.startsWith(QLatin1String("~/")) || path.startsWith(QLatin1String("~\\"))) {
        return QDir::homePath() + path.mid(1);
    }
    return path;
}

QString configDir() {
    const QString overrideDir = qEnvironmentVariable("NRGZ_CONFIG_DIR");
    if (!overrideDir.isEmpty()) return expandUser(overrideDir);
#if defined(Q_OS_WIN)
    QString base = qEnvironmentVariable("APPDATA");
    if (base.isEmpty()) base = QDir::homePath() + QStringLiteral("/AppData/Roaming");
    return base + QStringLiteral("/omega9/nrgz");
#elif defined(Q_OS_MACOS)
    return QDir::homePath() + QStringLiteral("/Library/Application Support/omega9/nrgz");
#else
    QString base = qEnvironmentVariable("XDG_CONFIG_HOME");
    if (base.isEmpty()) base = QDir::homePath() + QStringLiteral("/.config");
    return base + QStringLiteral("/omega9/nrgz");
#endif
}

struct Section {
    int headerLine = -1;
    int endLine = -1;
    QString name;
    bool hasMidi = false;
    bool midiValid = false;
    bool midiDuplicate = false;
    QVector<int> midiValues;
    QString midiError;
    bool hasNotes = false;
    bool notesValid = false;
    bool notesDuplicate = false;
    QVector<int> notesValues;
    QString notesError;
    bool hasOpenTuning = false;
    int openTuning = 0;
    bool openTuningInvalid = false;
    bool valid = false;
    bool conflict = false;
    bool needsNormalize = false;
    bool duplicateSection = false;
    QVector<int> effective;
};

struct Document {
    QStringList lines;
    QVector<Section> sections;
    QStringList warnings;
    bool needsNormalize = false;
};

bool keyLine(const QString &line, QString &key) {
    const QString trimmed = line.trimmed();
    if (trimmed.isEmpty() || trimmed.startsWith('#')) return false;
    const int eq = line.indexOf('=');
    if (eq < 0) return false;
    key = line.left(eq).trimmed().toLower();
    return true;
}

Document parseDocument(const QString &text) {
    Document doc;
    doc.lines = text.split('\n');
    for (QString &line : doc.lines) {
        if (line.endsWith('\r')) line.chop(1);
    }
    int current = -1;
    for (int i = 0; i < doc.lines.size(); ++i) {
        const QString trimmed = doc.lines.at(i).trimmed();
        if (trimmed.size() >= 2 && trimmed.startsWith('[') && trimmed.endsWith(']')) {
            if (current >= 0) doc.sections[current].endLine = i;
            Section section;
            section.headerLine = i;
            section.name = trimmed.mid(1, trimmed.size() - 2).trimmed();
            doc.sections.append(section);
            current = doc.sections.size() - 1;
            continue;
        }
        if (current < 0) continue;
        QString key;
        if (!keyLine(doc.lines.at(i), key)) continue;
        const QString value = doc.lines.at(i).mid(doc.lines.at(i).indexOf('=') + 1).trimmed();
        Section &section = doc.sections[current];
        if (key == QLatin1String("midi_notes")) {
            if (section.hasMidi) section.midiDuplicate = true;
            section.hasMidi = true;
            QString error;
            QVector<int> parsed;
            if (parseSixNotes(value, parsed, error)) {
                section.midiValid = true;
                section.midiValues = parsed;
                section.midiError.clear();
            } else {
                section.midiValid = false;
                section.midiError = error;
            }
        } else if (key == QLatin1String("notes")) {
            if (section.hasNotes) section.notesDuplicate = true;
            section.hasNotes = true;
            QString error;
            QVector<int> parsed;
            if (parseSixNotes(value, parsed, error)) {
                section.notesValid = true;
                section.notesValues = parsed;
                section.notesError.clear();
            } else {
                section.notesValid = false;
                section.notesError = error;
            }
        } else if (key == QLatin1String("open_tuning")) {
            bool ok = false;
            const int valueInt = value.toInt(&ok, 10);
            if (ok && valueInt >= 0 && valueInt <= 64) {
                section.hasOpenTuning = true;
                section.openTuning = valueInt;
                section.openTuningInvalid = false;
            } else {
                section.hasOpenTuning = false;
                section.openTuning = 0;
                section.openTuningInvalid = true;
            }
        }
    }
    if (current >= 0) doc.sections[current].endLine = doc.lines.size();

    QSet<QString> seen;
    for (Section &section : doc.sections) {
        if (section.name.isEmpty()) {
            doc.warnings << QStringLiteral("line %1: empty section name ignored").arg(section.headerLine + 1);
            section.duplicateSection = true;
            continue;
        }
        const QString lower = section.name.toLower();
        if (seen.contains(lower)) {
            section.duplicateSection = true;
            doc.warnings << QStringLiteral("[%1] at line %2: duplicate section ignored")
                                .arg(section.name)
                                .arg(section.headerLine + 1);
            continue;
        }
        seen.insert(lower);
        if (section.openTuningInvalid) {
            doc.warnings << QStringLiteral("[%1]: open_tuning ignored (expected 0..64)").arg(section.name);
        }
        if (section.midiDuplicate || section.notesDuplicate) section.needsNormalize = true;
        if (!section.hasMidi && !section.hasNotes) continue;

        if (section.hasMidi && section.midiValid && section.hasNotes && section.notesValid) {
            if (section.midiValues == section.notesValues) {
                section.valid = true;
                section.effective = section.midiValues;
            } else {
                section.conflict = true;
                section.needsNormalize = true;
            }
        } else if (section.hasMidi && section.midiValid) {
            section.valid = true;
            section.effective = section.midiValues;
            section.needsNormalize = true;
            if (section.hasNotes) {
                doc.warnings << QStringLiteral("[%1]: notes ignored (%2)").arg(section.name, section.notesError);
            }
        } else if (section.hasNotes && section.notesValid) {
            section.valid = true;
            section.effective = section.notesValues;
            section.needsNormalize = true;
            if (section.hasMidi) {
                doc.warnings << QStringLiteral("[%1]: midi_notes ignored (%2)").arg(section.name, section.midiError);
            }
        } else {
            QStringList errors;
            if (section.hasMidi) errors << QStringLiteral("midi_notes: %1").arg(section.midiError);
            if (section.hasNotes) errors << QStringLiteral("notes: %1").arg(section.notesError);
            doc.warnings << QStringLiteral("[%1]: cannot read tuning (%2)")
                                .arg(section.name, errors.join(QStringLiteral("; ")));
        }
        if (section.valid && section.needsNormalize) doc.needsNormalize = true;
        if (section.conflict) doc.needsNormalize = true;
    }
    return doc;
}

bool findOverride(const QHash<QString, QVector<int>> &overrides, const QString &name,
                  QVector<int> &notes) {
    for (auto it = overrides.constBegin(); it != overrides.constEnd(); ++it) {
        if (it.key().compare(name, Qt::CaseInsensitive) == 0) {
            notes = it.value();
            return true;
        }
    }
    return false;
}

QStringList rewriteSectionSlice(const QStringList &slice, const QVector<int> &notes) {
    const QString midiLine = QStringLiteral("midi_notes = %1").arg(formatMidiNotes(notes));
    const QString notesLine = QStringLiteral("notes = %1").arg(formatNoteNames(notes));
    QVector<int> midiIdx;
    QVector<int> notesIdx;
    for (int i = 1; i < slice.size(); ++i) {
        QString key;
        if (!keyLine(slice.at(i), key)) continue;
        if (key == QLatin1String("midi_notes")) midiIdx.append(i);
        else if (key == QLatin1String("notes")) notesIdx.append(i);
    }
    if (midiIdx.isEmpty() && notesIdx.isEmpty()) {
        QStringList out;
        out << slice.at(0) << midiLine << notesLine;
        for (int i = 1; i < slice.size(); ++i) out << slice.at(i);
        return out;
    }

    QSet<int> drop;
    for (int i = 1; i < midiIdx.size(); ++i) drop.insert(midiIdx.at(i));
    for (int i = 1; i < notesIdx.size(); ++i) drop.insert(notesIdx.at(i));
    const int firstMidi = midiIdx.isEmpty() ? -1 : midiIdx.first();
    const int firstNotes = notesIdx.isEmpty() ? -1 : notesIdx.first();

    QStringList out;
    for (int i = 0; i < slice.size(); ++i) {
        if (drop.contains(i)) continue;
        if (i == firstMidi) {
            out << midiLine;
            if (firstNotes < 0) out << notesLine;
        } else if (i == firstNotes) {
            if (firstMidi < 0) out << midiLine;
            out << notesLine;
        } else {
            out << slice.at(i);
        }
    }
    return out;
}

bool rewriteDocument(const QString &text,
                     const QHash<QString, QVector<int>> &overrides,
                     bool normalizeMissing,
                     QString &outText,
                     bool &changed,
                     QString &error) {
    Q_UNUSED(error);
    changed = false;
    const Document doc = parseDocument(text);
    QStringList outLines;
    int pos = 0;
    for (const Section &section : doc.sections) {
        for (int i = pos; i < section.headerLine; ++i) outLines << doc.lines.at(i);
        QVector<int> target;
        bool hasTarget = false;
        bool rewrite = false;
        if (!section.duplicateSection && findOverride(overrides, section.name, target)) {
            hasTarget = true;
            rewrite = true;
        } else if (!section.duplicateSection && normalizeMissing && section.valid &&
                   section.needsNormalize) {
            target = section.effective;
            hasTarget = true;
            rewrite = true;
        }
        if (rewrite && hasTarget) {
            QStringList slice;
            for (int i = section.headerLine; i < section.endLine; ++i) slice << doc.lines.at(i);
            const QStringList rewritten = rewriteSectionSlice(slice, target);
            if (rewritten != slice) changed = true;
            outLines += rewritten;
        } else {
            for (int i = section.headerLine; i < section.endLine; ++i) outLines << doc.lines.at(i);
        }
        pos = section.endLine;
    }
    for (int i = pos; i < doc.lines.size(); ++i) outLines << doc.lines.at(i);
    outText = outLines.join('\n');
    return true;
}

bool writeTextFile(const QString &path, const QString &text, QString &error) {
    const QFileInfo info(path);
    if (!QDir().mkpath(info.absolutePath())) {
        error = QStringLiteral("cannot create directory %1").arg(info.absolutePath());
        return false;
    }
    QSaveFile file(path);
    if (!file.open(QIODevice::WriteOnly)) {
        error = file.errorString();
        return false;
    }
    const QByteArray data = text.toUtf8();
    if (file.write(data) != data.size()) {
        error = file.errorString();
        file.cancelWriting();
        return false;
    }
    if (!file.commit()) {
        error = file.errorString();
        return false;
    }
    return true;
}

}  // namespace

QString nrgzConfigDir() {
    const QString overrideDir = qEnvironmentVariable("NRGZ_CONFIG_DIR");
    if (!overrideDir.isEmpty()) {
        if (overrideDir == QLatin1String("~")) return QDir::homePath();
        if (overrideDir.startsWith(QLatin1String("~/")) || overrideDir.startsWith(QLatin1String("~\\"))) {
            return QDir::homePath() + overrideDir.mid(1);
        }
        return overrideDir;
    }
#if defined(Q_OS_WIN)
    QString base = qEnvironmentVariable("APPDATA");
    if (base.isEmpty()) base = QDir::homePath() + QStringLiteral("/AppData/Roaming");
    return base + QStringLiteral("/omega9/nrgz");
#elif defined(Q_OS_MACOS)
    return QDir::homePath() + QStringLiteral("/Library/Application Support/omega9/nrgz");
#else
    QString base = qEnvironmentVariable("XDG_CONFIG_HOME");
    if (base.isEmpty()) base = QDir::homePath() + QStringLiteral("/.config");
    return base + QStringLiteral("/omega9/nrgz");
#endif
}

QString tuningLibraryPath() {
    const QString overridePath = qEnvironmentVariable("NRGZ_TUNINGS");
    if (!overridePath.isEmpty()) return expandUser(overridePath);
    return configDir() + QStringLiteral("/tunings.ini");
}

QString midiNoteName(int midi) {
    static const char *names[] = {"C", "C#", "D", "D#", "E", "F", "F#", "G", "G#", "A", "A#", "B"};
    if (midi < 0 || midi > 127) return QString::number(midi);
    return QString::fromLatin1(names[midi % 12]) + QString::number(midi / 12 - 1);
}

bool parseNoteToken(const QString &token, int &midi, QString &error) {
    const QString trimmed = token.trimmed();
    static const QRegularExpression re(QStringLiteral("^([A-Ga-g])([#b\\x{266F}\\x{266D}]?)(-?\\d+)$"));
    const QRegularExpressionMatch match = re.match(trimmed);
    if (!match.hasMatch()) {
        error = QStringLiteral("bad note \"%1\" (use MIDI 0..127 or a name like E2, F#2, Bb2)").arg(token);
        return false;
    }
    const QChar letter = match.captured(1).at(0).toUpper();
    int base = 0;
    switch (letter.unicode()) {
        case 'C': base = 0; break;
        case 'D': base = 2; break;
        case 'E': base = 4; break;
        case 'F': base = 5; break;
        case 'G': base = 7; break;
        case 'A': base = 9; break;
        case 'B': base = 11; break;
        default: base = 0; break;
    }
    const QString accidental = match.captured(2);
    int delta = 0;
    if (accidental == QLatin1String("#") || accidental == QStringLiteral("♯")) delta = 1;
    else if (accidental == QLatin1String("b") || accidental == QStringLiteral("♭")) delta = -1;
    bool ok = false;
    const int octave = match.captured(3).toInt(&ok, 10);
    if (!ok) {
        error = QStringLiteral("bad octave in \"%1\"").arg(token);
        return false;
    }
    const int value = (octave + 1) * 12 + base + delta;
    if (value < 0 || value > 127) {
        error = QStringLiteral("note \"%1\" is outside MIDI 0..127").arg(token);
        return false;
    }
    midi = value;
    return true;
}

bool parseSixNotes(const QString &text, QVector<int> &notes, QString &error) {
    const QString trimmed = text.trimmed();
    const QStringList parts = trimmed.split(QRegularExpression(QStringLiteral("[\\s,]+")),
                                            Qt::SkipEmptyParts);
    if (parts.size() != 6) {
        error = QStringLiteral("expected 6 notes, got %1: \"%2\"").arg(parts.size()).arg(text);
        return false;
    }
    static const QRegularExpression intRe(QStringLiteral("^-?\\d+$"));
    QVector<int> parsed;
    for (const QString &part : parts) {
        int value = 0;
        if (intRe.match(part).hasMatch()) {
            bool ok = false;
            value = part.toInt(&ok, 10);
            if (!ok) {
                error = QStringLiteral("bad MIDI note \"%1\"").arg(part);
                return false;
            }
            if (value < 0 || value > 127) {
                error = QStringLiteral("MIDI note %1 is outside 0..127").arg(value);
                return false;
            }
        } else {
            QString noteError;
            if (!parseNoteToken(part, value, noteError)) {
                error = noteError;
                return false;
            }
        }
        parsed.append(value);
    }
    notes = parsed;
    return true;
}

QString formatMidiNotes(const QVector<int> &notes) {
    QStringList parts;
    parts.reserve(notes.size());
    for (int note : notes) parts.append(QString::number(note));
    return parts.join(' ');
}

QString formatNoteNames(const QVector<int> &notes) {
    QStringList parts;
    parts.reserve(notes.size());
    for (int note : notes) parts.append(midiNoteName(note));
    return parts.join(' ');
}

bool isValidTuningSectionName(const QString &name, QString &error) {
    const QString trimmed = name.trimmed();
    if (trimmed.isEmpty()) {
        error = QStringLiteral("tuning name must not be empty");
        return false;
    }
    if (trimmed.contains('[') || trimmed.contains(']') ||
        trimmed.contains('\n') || trimmed.contains('\r')) {
        error = QStringLiteral("tuning name must not contain '[', ']' or newlines");
        return false;
    }
    return true;
}

TuningLibraryLoad loadTuningLibrary(const QString &path, QString &error) {
    TuningLibraryLoad out;
    QFile file(path);
    if (!file.exists()) {
        out.exists = false;
        return out;
    }
    out.exists = true;
    if (!file.open(QIODevice::ReadOnly)) {
        error = QStringLiteral("cannot read tuning library %1: %2").arg(path, file.errorString());
        return out;
    }
    const QString text = QString::fromUtf8(file.readAll());
    file.close();
    const Document doc = parseDocument(text);
    out.warnings = doc.warnings;
    out.needsNormalize = doc.needsNormalize;
    for (const Section &section : doc.sections) {
        if (section.duplicateSection) continue;
        if (section.conflict) {
            TuningLibraryConflict conflict;
            conflict.name = section.name;
            conflict.notesFromNotes = section.notesValues;
            conflict.notesFromMidi = section.midiValues;
            out.conflicts.append(conflict);
        } else if (section.valid) {
            TuningLibraryEntry entry;
            entry.name = section.name;
            entry.notes = section.effective;
            entry.hasOpenTuning = section.hasOpenTuning;
            entry.openTuning = section.openTuning;
            out.entries.append(entry);
        }
    }
    return out;
}

GtdbLinkParse parseGtdbLink(const QString &input) {
    GtdbLinkParse out;
    QString text = input.trimmed();
    if (text.size() >= 2 &&
        ((text.startsWith('"') && text.endsWith('"')) ||
         (text.startsWith('\'') && text.endsWith('\'')) ||
         (text.startsWith('<') && text.endsWith('>')))) {
        text = text.mid(1, text.size() - 2).trimmed();
    }
    if (text.isEmpty()) {
        out.error = QStringLiteral("Paste a GTDB link, e.g. https://gtdb.org/dadgad");
        return out;
    }
    if (text.startsWith(QStringLiteral("gtdb.org/"), Qt::CaseInsensitive) ||
        text.startsWith(QStringLiteral("www.gtdb.org/"), Qt::CaseInsensitive)) {
        text.prepend(QStringLiteral("https://"));
    } else if (text.startsWith(QStringLiteral("//"))) {
        text.prepend(QStringLiteral("https:"));
    }
    const QUrl url(text, QUrl::StrictMode);
    if (!url.isValid() || url.host().isEmpty()) {
        out.error = QStringLiteral("Not a valid GTDB link: \"%1\"").arg(input.trimmed());
        return out;
    }
    const QString scheme = url.scheme().toLower();
    if (scheme != QLatin1String("http") && scheme != QLatin1String("https")) {
        out.error = QStringLiteral("GTDB link must use http or https");
        return out;
    }
    QString host = url.host().toLower();
    if (host.startsWith(QStringLiteral("www."))) host.remove(0, 4);
    if (host != QLatin1String("gtdb.org")) {
        out.error = QStringLiteral("Unsupported site \"%1\": only gtdb.org links are supported").arg(url.host());
        return out;
    }
    const QStringList segments = url.path(QUrl::FullyDecoded).split('/', Qt::SkipEmptyParts);
    QString slug;
    if (segments.size() == 1) {
        slug = segments.at(0);
    } else if (segments.size() == 2 &&
               (segments.at(0).compare(QStringLiteral("guitar-tuner"), Qt::CaseInsensitive) == 0 ||
                segments.at(0).compare(QStringLiteral("tuner"), Qt::CaseInsensitive) == 0)) {
        slug = segments.at(1);
    } else {
        out.error = QStringLiteral("Expected a tuning page link like https://gtdb.org/dadgad");
        return out;
    }

    const QString lower = slug.toLower();
    for (int i = 0; i < lower.size(); ++i) {
        const QChar ch = lower.at(i);
        if (ch >= 'a' && ch <= 'g') {
            int base = 0;
            switch (ch.unicode()) {
                case 'a': base = 9; break;
                case 'b': base = 11; break;
                case 'c': base = 0; break;
                case 'd': base = 2; break;
                case 'e': base = 4; break;
                case 'f': base = 5; break;
                case 'g': base = 7; break;
                default: break;
            }
            out.pitchClasses.append(base);
            out.noteNames.append(QString(ch).toUpper());
        } else if (ch == 's') {
            if (out.pitchClasses.isEmpty() || out.noteNames.last().endsWith('#')) {
                out.error = QStringLiteral("Unexpected 's' in GTDB tuning code \"%1\"").arg(slug);
                return out;
            }
            out.pitchClasses.last() = (out.pitchClasses.last() + 1) % 12;
            out.noteNames.last() += '#';
        } else {
            out.error = QStringLiteral("Unsupported character \"%1\" in GTDB tuning code \"%2\"")
                            .arg(ch, slug);
            return out;
        }
    }
    if (out.pitchClasses.isEmpty()) {
        out.error = QStringLiteral("No tuning notes found in \"%1\"").arg(slug);
        return out;
    }
    if (out.pitchClasses.size() > 12) {
        out.error = QStringLiteral("GTDB link has too many strings (%1)").arg(out.pitchClasses.size());
        return out;
    }
    out.slug = lower;
    out.ignoredVariation = QUrlQuery(url).hasQueryItem(QStringLiteral("variation"));
    out.ok = true;
    return out;
}

QVector<int> assignGuitarOctaves(const QVector<int> &pitchClasses) {
    if (pitchClasses.size() != 6) return {};
    static const int kReference[6] = {40, 45, 50, 55, 59, 64};  // E2 A2 D3 G3 B3 E4
    const int kInf = 1000000000;
    QVector<QVector<int>> dp(6, QVector<int>(128, kInf));
    QVector<QVector<int>> parent(6, QVector<int>(128, -1));
    const int firstPc = ((pitchClasses.at(0) % 12) + 12) % 12;
    for (int midi = 0; midi < 128; ++midi) {
        if (midi % 12 == firstPc) dp[0][midi] = qAbs(midi - kReference[0]);
    }
    for (int i = 1; i < 6; ++i) {
        const int pc = ((pitchClasses.at(i) % 12) + 12) % 12;
        for (int midi = 0; midi < 128; ++midi) {
            if (midi % 12 != pc) continue;
            int best = kInf;
            int bestPrev = -1;
            for (int prev = 0; prev <= midi; ++prev) {
                if (dp[i - 1][prev] < best) {
                    best = dp[i - 1][prev];
                    bestPrev = prev;
                }
            }
            if (best < kInf) {
                dp[i][midi] = best + qAbs(midi - kReference[i]);
                parent[i][midi] = bestPrev;
            }
        }
    }
    int bestEnd = -1;
    int bestCost = kInf;
    for (int midi = 0; midi < 128; ++midi) {
        if (dp[5][midi] < bestCost) {
            bestCost = dp[5][midi];
            bestEnd = midi;
        }
    }
    if (bestEnd < 0) return {};
    QVector<int> notes(6);
    int cur = bestEnd;
    for (int i = 5; i >= 0; --i) {
        notes[i] = cur;
        if (i > 0) cur = parent[i][cur];
    }
    return notes;
}

bool normalizeTuningLibrary(const QString &path,
                            const QHash<QString, QVector<int>> &resolvedConflicts,
                            QString &error) {
    QFile file(path);
    if (!file.exists()) {
        error = QStringLiteral("tuning library not found: %1").arg(path);
        return false;
    }
    if (!file.open(QIODevice::ReadOnly)) {
        error = QStringLiteral("cannot read tuning library %1: %2").arg(path, file.errorString());
        return false;
    }
    const QString text = QString::fromUtf8(file.readAll());
    file.close();
    QString outText;
    bool changed = false;
    if (!rewriteDocument(text, resolvedConflicts, true, outText, changed, error)) return false;
    if (!changed) return true;
    return writeTextFile(path, outText, error);
}

bool saveTuningEntry(const QString &path, const QString &name,
                     const QVector<int> &notes, QString &error) {
    if (notes.size() != 6) {
        error = QStringLiteral("expected 6 notes");
        return false;
    }
    for (int note : notes) {
        if (note < 0 || note > 127) {
            error = QStringLiteral("notes must be in 0..127");
            return false;
        }
    }
    const QString trimmedName = name.trimmed();
    if (!isValidTuningSectionName(trimmedName, error)) return false;

    QFile file(path);
    const bool exists = file.exists();
    QString text;
    if (exists) {
        if (!file.open(QIODevice::ReadOnly)) {
            error = QStringLiteral("cannot read tuning library %1: %2").arg(path, file.errorString());
            return false;
        }
        text = QString::fromUtf8(file.readAll());
        file.close();
    } else {
        text = QStringLiteral(
            "# NRGZ tunings v1 - UTF-8\n"
            "# notes: 6 notes low E -> high E (note names, C4 = 60, or MIDI 0..127)\n"
            "# midi_notes: the same 6 notes as MIDI numbers (0..127)\n"
            "# optional: open_tuning = manual open tuning number (0..64)\n");
    }

    QHash<QString, QVector<int>> overrides;
    bool added = false;
    const Document doc = parseDocument(text);
    bool found = false;
    for (const Section &section : doc.sections) {
        if (!section.duplicateSection && section.name.compare(trimmedName, Qt::CaseInsensitive) == 0) {
            overrides.insert(section.name, notes);
            found = true;
            break;
        }
    }
    if (!found) {
        if (!text.isEmpty() && !text.endsWith('\n')) text += '\n';
        if (!text.trimmed().isEmpty()) text += '\n';
        text += QStringLiteral("[%1]\nmidi_notes = %2\nnotes = %3\n")
                    .arg(trimmedName, formatMidiNotes(notes), formatNoteNames(notes));
        added = true;
    }

    QString outText;
    bool changed = false;
    if (!rewriteDocument(text, overrides, true, outText, changed, error)) return false;
    if (!added && !changed) return true;
    return writeTextFile(path, outText, error);
}
