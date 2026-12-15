#pragma once

#include <QHash>
#include <QString>
#include <QStringList>
#include <QVector>

struct TuningLibraryEntry {
    QString name;
    QVector<int> notes;
    bool hasOpenTuning = false;
    int openTuning = 0;
};

struct TuningLibraryConflict {
    QString name;
    QVector<int> notesFromNotes;
    QVector<int> notesFromMidi;
};

struct TuningLibraryLoad {
    bool exists = false;
    QVector<TuningLibraryEntry> entries;
    QVector<TuningLibraryConflict> conflicts;
    QStringList warnings;
    bool needsNormalize = false;
};

QString nrgzConfigDir();
QString tuningLibraryPath();
QString midiNoteName(int midi);
bool parseNoteToken(const QString &token, int &midi, QString &error);
bool parseSixNotes(const QString &text, QVector<int> &notes, QString &error);
QString formatMidiNotes(const QVector<int> &notes);
QString formatNoteNames(const QVector<int> &notes);
bool isValidTuningSectionName(const QString &name, QString &error);

struct GtdbLinkParse {
    bool ok = false;
    QString error;
    QString slug;
    QStringList noteNames;
    QVector<int> pitchClasses;
    bool ignoredVariation = false;
};

GtdbLinkParse parseGtdbLink(const QString &input);
QVector<int> assignGuitarOctaves(const QVector<int> &pitchClasses);

TuningLibraryLoad loadTuningLibrary(const QString &path, QString &error);
bool normalizeTuningLibrary(const QString &path,
                            const QHash<QString, QVector<int>> &resolvedConflicts,
                            QString &error);
bool saveTuningEntry(const QString &path, const QString &name,
                     const QVector<int> &notes, QString &error);
