#include "mainwindow.h"

#include "ui_mainwindow.h"
#include "widgets.h"

#include <QAbstractItemView>
#include <QCheckBox>
#include <QColor>
#include <QComboBox>
#include <QCoreApplication>
#include <QCloseEvent>
#include <QDateTime>
#include <QDialog>
#include <QDialogButtonBox>
#include <QDir>
#include <QFile>
#include <QFileDialog>
#include <QFontMetrics>
#include <QFormLayout>
#include <QInputDialog>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QJsonParseError>
#include <QLabel>
#include <QLineEdit>
#include <QListWidget>
#include <QMessageBox>
#include <QMetaObject>
#include <QPushButton>
#include <QRadioButton>
#include <QSaveFile>
#include <QSignalBlocker>
#include <QSpinBox>
#include <QStandardPaths>
#include <QStyle>
#include <QThread>
#include <QTimer>
#include <QVBoxLayout>

#include <algorithm>

namespace {

struct OpenTuningEntry {
    int number;
    const char *name;
};

const OpenTuningEntry kOpenTunings[] = {
    {0, "Standard Tuning: E A D G B E"},
    {1, "Standard Tuning: E A D G B E"},
    {2, "Rock E Tuning: E B E G# B E"},
    {3, "Open E Tuning: E A D G# B E"},
    {4, "Open e minor: E B E G G E"},
    {5, "E Guinnevere: E B D G A D"},
    {6, "E Major add9: E G# E F# B B"},
    {7, "Drop D on low E: D A D G B E"},
    {8, "Drop D on E's: D A D G B D"},
    {9, "Rock D: D A D G A D"},
    {10, "Open D: D A D F# A D"},
    {11, "Modal D: D A D G B D"},
    {12, "Open Dmaj7: D A D F# A C#"},
    {13, "Open D minor: D A D F A D"},
    {14, "Open D minor7: D A D F A C"},
    {15, "Open D5: D A D D A D"},
    {16, "Open G: D G D G B D"},
    {17, "Open G6 Drop D: D G D G B E"},
    {18, "Modal G: D G D G C D"},
    {19, "Open G minor: D G D G Bb D"},
    {20, "Open G min 2: G Bb D G Bb D"},
    {21, "Open G maj7: D-G-D-F#-B-D"},
    {22, "Open G maj7 V2: D-G-D-G-D-F#"},
    {23, "Open G sus4: D G C-G c d"},
    {24, "Open G sus4 -2/lo-hi: D G C G C D"},
    {25, "Open G5: D G D G D G"},
    {26, "G add9: G G D G G A"},
    {27, "G add9 2: D G D G A D"},
    {28, "Cross-note G: D G D G Bb D"},
    {29, "Dobro Open G: lo-hi; G-B-D-G-B-D"},
    {30, "Cross Note A: E A E A C E"},
    {31, "a Minor Pentatonic: A C D E G A"},
    {32, "Open A: E A C# E A E"},
    {33, "Open C: C G C G C E"},
    {34, "Open C V2: C G E G C E"},
    {35, "Hardcore C: C G C F A B#"},
    {36, "Orkney C: C-G-D-G-C-D"},
    {37, "G/C Hedges: C-G-D-G-B-D"},
    {38, "C6 add9 Hedges: C-C-D-G-A-D"},
    {39, "Robert Fripp tuning (New Standard Tuning): C G D A E G"},
    {40, "Nashville: E A d g b e"},
    {41, "Ostrich E: E E E E E E"},
    {42, "Banjo Style in G: g G D G B D"},
    {43, "Joni Style: G G D G B D"},
    {44, "f minor: F-C-F-Ab-C-F"},
    {45, "Bb add2 Sus4: Bb F C Eb F Bb"},
    {46, "am7 add4: E A D G A C"},
    {47, "Lute tuning: E A D F# B E"},
    {48, "Hedges B6: C# G# D# E G# D#"},
    {49, "Hedges b min9 sus4: B F# C# E A A"},
    {50, "Hedges Bbadd2sus4: Bb F C Eb F Bb"},
    {51, "Low - D - CAPO"},
    {52, "Low - Eb - CAPO"},
    {53, "First Fret - F - CAPO"},
    {54, "Second Fret - F# - CAPO"},
    {55, "Third Fret - G - CAPO"},
    {56, "Fourth Fret - G# - CAPO"},
    {57, "Fifth Fret - A - CAPO"},
    {58, "Sixth Fret - A# - CAPO"},
    {59, "Seventh Fret - B - CAPO"},
    {60, "Eighth Fret - C - CAPO"},
    {61, "Ninth Fret - C# - CAPO"},
    {62, "Tenth Fret - D - CAPO"},
    {63, "Eleventh Fret - D# - CAPO"},
    {64, "Twelfth Fret - E - CAPO"},
};

const OpenTuningEntry *findOpenTuningEntry(int number) {
    for (const OpenTuningEntry &entry : kOpenTunings) {
        if (entry.number == number) return &entry;
    }
    return nullptr;
}

QString noteLetters(const QVector<int> &notes) {
    QStringList parts;
    parts.reserve(notes.size());
    for (int note : notes) {
        QString name = midiNoteName(note);
        int end = name.size();
        while (end > 0 && name.at(end - 1).isDigit()) --end;
        parts.append(name.left(end));
    }
    return parts.join(QLatin1Char(' '));
}

const int kStandardTuningNotes[6] = {40, 45, 50, 55, 59, 64};
const int kOfficialTuningRange = 12;

bool isOfficialTuningNote(int stringIndex, int note) {
    if (stringIndex < 0 || stringIndex >= 6) return true;
    return note >= kStandardTuningNotes[stringIndex] - kOfficialTuningRange &&
           note <= kStandardTuningNotes[stringIndex] + kOfficialTuningRange;
}

QString reaperResourceDirPath() {
    const QByteArray env = qgetenv("REAPER_RESOURCE_PATH");
    if (!env.isEmpty()) return QString::fromLocal8Bit(env);
#if defined(Q_OS_WIN)
    QString base = qEnvironmentVariable("APPDATA");
    if (base.isEmpty()) base = QDir::homePath() + QStringLiteral("/AppData/Roaming");
    return QDir(base).filePath(QStringLiteral("REAPER"));
#elif defined(Q_OS_MACOS) || defined(Q_OS_DARWIN)
    return QDir(QDir::homePath())
        .filePath(QStringLiteral("Library/Application Support/REAPER"));
#else
    const QString xdg = qEnvironmentVariable("XDG_CONFIG_HOME");
    const QString base = xdg.isEmpty() ? QDir::homePath() + QStringLiteral("/.config") : xdg;
    return QDir(base).filePath(QStringLiteral("REAPER"));
#endif
}

// The REAPER export is an optional integration: if REAPER is not installed
// (no resource directory and no explicit REAPER_RESOURCE_PATH), NRGZ must not
// create REAPER directories or files at all.
bool reaperExportEnabled() {
    if (!qEnvironmentVariableIsEmpty("REAPER_RESOURCE_PATH")) return true;
    return QDir(reaperResourceDirPath()).exists();
}

QString reaperDataDirPath() {
    return QDir(reaperResourceDirPath()).filePath(QStringLiteral("Data/Omega9"));
}

// Writes the effective instrument base tuning and MIDI channel mode for the
// REAPER JSFX panel into <REAPER>/Data/Omega9/nrgz-base.txt (and the pointer file
// naming it). No background process is needed: the file is refreshed whenever
// this application reads the device or changes a tuning-related setting.
void writeReaperStateFile(const QVector<int> &base, int channel) {
    if (!reaperExportEnabled()) return;
    const QString dataDir = reaperDataDirPath();
    if (!QDir().mkpath(dataDir)) return;
    const QString statePath = QDir(dataDir).filePath(QStringLiteral("nrgz-base.txt"));
    QStringList notes;
    notes.reserve(base.size());
    for (int note : base) notes << QString::number(std::clamp(note, 0, 127));
    const QString text = QStringLiteral("%1\nchannel=%2\nupdated=%3\n")
                             .arg(notes.join(QLatin1Char(' ')))
                             .arg(std::clamp(channel, 0, 20))
                             .arg(QDateTime::currentSecsSinceEpoch());
    QSaveFile file(statePath);
    if (file.open(QIODevice::WriteOnly | QIODevice::Text)) {
        file.write(text.toUtf8());
        file.commit();
    }
    const QString pointerPath = QDir(dataDir).filePath(QStringLiteral("nrgz-state-path.txt"));
    QSaveFile pointer(pointerPath);
    if (pointer.open(QIODevice::WriteOnly | QIODevice::Text)) {
        pointer.write(QDir(dataDir).absoluteFilePath(QStringLiteral("nrgz-base.txt")).toUtf8());
        pointer.commit();
    }
}

// Exports the shared tuning library (tunings.ini) in the flat form read by
// the REAPER JSFX preset selector: alternating lines (name, six MIDI notes).
void writeReaperTuningsLibrary(const QVector<TuningLibraryEntry> &entries) {
    if (!reaperExportEnabled()) return;
    const QString dataDir = reaperDataDirPath();
    if (!QDir().mkpath(dataDir)) return;
    QStringList lines;
    for (const TuningLibraryEntry &entry : entries) {
        if (entry.notes.size() < 6) continue;
        const QString name = entry.name.simplified();
        if (name.isEmpty()) continue;
        lines << name;
        lines << formatMidiNotes(entry.notes);
    }
    const QString text = lines.isEmpty() ? QString() : lines.join(QLatin1Char('\n')) + QLatin1Char('\n');
    QSaveFile file(QDir(dataDir).filePath(QStringLiteral("nrgz-tunings.txt")));
    if (file.open(QIODevice::WriteOnly | QIODevice::Text)) {
        file.write(text.toUtf8());
        file.commit();
    }
}

}  // namespace

MainWindow::MainWindow(const QString &preferredPort, QWidget *parent)
    : QMainWindow(parent), preferredPort_(preferredPort) {
    qRegisterMetaType<DeviceState>("DeviceState");
    ui = new Ui::MainWindow;
    ui->setupUi(this);
    setWindowTitle(QStringLiteral("Nobody Rocks Guitar Zero v%1")
                       .arg(QCoreApplication::applicationVersion()));
    initializeUi();
    connectDevice();
    QTimer::singleShot(50, this, &MainWindow::refresh);
}

MainWindow::~MainWindow() {
    if (device_ && deviceThread_ && deviceThread_->isRunning()) {
        QMetaObject::invokeMethod(device_, "shutdown", Qt::BlockingQueuedConnection);
    }
    if (deviceThread_) {
        deviceThread_->quit();
        deviceThread_->wait(3000);
    }
    delete ui;
}

void MainWindow::closeEvent(QCloseEvent *event) {
    event->accept();
}

void MainWindow::initializeUi() {
    presetSpin_ = ui->presetSpin;
    channelSpin_ = ui->channelSpin;
    slideRangeSpin_ = ui->slideRangeSpin;
    whammySpin_ = ui->whammySpin;
    tuningShiftSpin_ = ui->tuningShiftSpin;
    channelList_ = ui->channelList;
    statusLabel_ = ui->statusLabel;

    populateOpenTuningList();

    presetSpin_->setWrappingEnabled(true);
    ui->trackSpin->setWrappingEnabled(true);
    channelSpin_->setWrappingEnabled(true);

    gainSpins_ = {ui->gainSpin0, ui->gainSpin1, ui->gainSpin2,
                  ui->gainSpin3, ui->gainSpin4, ui->gainSpin5};
    tuningSpins_ = {ui->tuningSpin0, ui->tuningSpin1, ui->tuningSpin2,
                    ui->tuningSpin3, ui->tuningSpin4, ui->tuningSpin5};
    tuningLabels_ = {ui->tuningNote0, ui->tuningNote1, ui->tuningNote2,
                     ui->tuningNote3, ui->tuningNote4, ui->tuningNote5};
    for (int i = 0; i < tuningSpins_.size() && i < 6; ++i) {
        tuningSpins_.at(i)->setToolTip(
            QStringLiteral("MIDI note value of the %1-th string (official range %2–%3)")
                .arg(i + 1)
                .arg(kStandardTuningNotes[i] - kOfficialTuningRange)
                .arg(kStandardTuningNotes[i] + kOfficialTuningRange));
    }
    tuningNotes_.clear();
    for (SpinBox *spin : tuningSpins_) tuningNotes_.append(spin->value());
    ensureCustomTuningSlots();
    tuningShift_ = tuningShiftSpin_->value();

    velocityCaptions_.insert(QStringLiteral("velocity_table_guitar"), ui->velocityGuitarCaption);
    velocityCaptions_.insert(QStringLiteral("velocity_table_synth"), ui->velocitySynthCaption);
    velocityCaptions_.insert(QStringLiteral("velocity_table_midi"), ui->velocityMidiCaption);

    bindSpin(QStringLiteral("track"), ui->trackSpin);
    bindSpin(QStringLiteral("velocity"), ui->velocitySpin);
    bindSpin(QStringLiteral("guitar_value"), ui->guitarValueSpin);
    bindSpin(QStringLiteral("synth_value"), ui->synthValueSpin);
    bindSpin(QStringLiteral("you_rock_value"), ui->youRockValueSpin);
    bindSpin(QStringLiteral("open_tuning_value"), ui->openTuningValueSpin);
    bindSpin(QStringLiteral("midi_channel"), channelSpin_);
    bindSpin(QStringLiteral("patch"), ui->patchSpin);
    bindSpin(QStringLiteral("transpose"), ui->transposeSpin);
    bindSpin(QStringLiteral("volume_guitar"), ui->volumeGuitarSpin);
    bindSpin(QStringLiteral("volume_synth"), ui->volumeSynthSpin);
    bindSpin(QStringLiteral("volume_track"), ui->volumeTrackSpin);
    bindSpin(QStringLiteral("velocity_table_guitar"), ui->velocityTableGuitarSpin);
    bindSpin(QStringLiteral("velocity_table_synth"), ui->velocityTableSynthSpin);
    bindSpin(QStringLiteral("velocity_table_midi"), ui->velocityTableMidiSpin);
    bindSpin(QStringLiteral("slide_range"), slideRangeSpin_);
    bindSpin(QStringLiteral("whammy"), whammySpin_);
    bindSpin(QStringLiteral("mod_depth"), ui->modDepthSpin);
    bindSpin(QStringLiteral("mod_speed"), ui->modSpeedSpin);
    bindSpin(QStringLiteral("hammer_decay"), ui->hammerDecaySpin);
    bindSpin(QStringLiteral("global_volume"), ui->globalVolumeSpin);
    bindSpin(QStringLiteral("hammer_predelay"), ui->hammerPredelaySpin);
    bindSpin(QStringLiteral("sensitivity"), ui->sensitivitySpin);

    bindCheck(QStringLiteral("tap_mode"), ui->tapModeCheck);
    bindCheck(QStringLiteral("open_string_damping"), ui->openDampingCheck);
    bindCheck(QStringLiteral("slide_mode"), ui->slideModeCheck);
    bindCheck(QStringLiteral("hammer_enable"), ui->hammerEnableCheck);
    bindCheck(QStringLiteral("crosstalk"), ui->crosstalkCheck);
    bindCheck(QStringLiteral("left_handed"), ui->leftHandedCheck);
    bindCheck(QStringLiteral("auto_silence"), ui->autoSilenceCheck);

    bindRadio(QStringLiteral("guitar_on"), ui->guitarOptionRadio);
    bindRadio(QStringLiteral("synth_on"), ui->synthOptionRadio);
    bindRadio(QStringLiteral("you_rock"), ui->youRockOptionRadio);
    bindRadio(QStringLiteral("open_tuning"), ui->openTuningOptionRadio);

    connect(ui->openTuningCombo, qOverload<int>(&QComboBox::currentIndexChanged), this,
            [this](int index) {
                if (applying_ || index < 0) return;
                const int number = ui->openTuningCombo->itemData(index).toInt();
                if (ui->openTuningValueSpin->value() != number) {
                    ui->openTuningValueSpin->setValue(number);
                }
            });
    connect(ui->openTuningValueSpin, qOverload<int>(&QSpinBox::valueChanged), this,
            [this](int value) { syncOpenTuningCombo(value); });
    syncOpenTuningCombo(ui->openTuningValueSpin->value());

    connect(channelSpin_, qOverload<int>(&QSpinBox::valueChanged), this, [this](int value) {
        updateChannelList(value);
    });
    connect(slideRangeSpin_, qOverload<int>(&QSpinBox::valueChanged), this, [this](int) {
        updateWhammyLimit();
    });

    for (int i = 0; i < gainSpins_.size(); ++i) {
        connect(gainSpins_.at(i), qOverload<int>(&QSpinBox::valueChanged), this, [this, i](int value) {
            if (applying_) return;
            QMetaObject::invokeMethod(device_, "writeStringGain", Qt::QueuedConnection,
                                      Q_ARG(int, i), Q_ARG(int, value));
        });
    }
    for (int i = 0; i < tuningSpins_.size(); ++i) {
        connect(tuningSpins_.at(i), qOverload<int>(&QSpinBox::valueChanged), this, [this, i](int value) {
            onTuningNoteChanged(i, value);
        });
    }
    connect(tuningShiftSpin_, qOverload<int>(&QSpinBox::valueChanged), this, [this](int value) {
        onTuningShiftChanged(value);
    });
    connect(ui->extendedTuningCheck, &QCheckBox::toggled, this, [this](bool) {
        updateTuningRangeHints();
    });

    connect(ui->velocityTableGuitarSpin, qOverload<int>(&QSpinBox::valueChanged), this,
            [this](int value) { updateVelocityCaption(QStringLiteral("velocity_table_guitar"), value); });
    connect(ui->velocityTableSynthSpin, qOverload<int>(&QSpinBox::valueChanged), this,
            [this](int value) { updateVelocityCaption(QStringLiteral("velocity_table_synth"), value); });
    connect(ui->velocityTableMidiSpin, qOverload<int>(&QSpinBox::valueChanged), this,
            [this](int value) { updateVelocityCaption(QStringLiteral("velocity_table_midi"), value); });

    connect(ui->getPresetButton, &QPushButton::clicked, this, [this]() {
        loadPreset(presetSpin_->value());
    });
    connect(ui->presetList, &QListWidget::itemClicked, this, [this](QListWidgetItem *item) {
        if (!item || dumpingPresets_) return;
        const int number = item->data(Qt::UserRole).toInt();
        if (number >= 1 && number <= 99) loadPreset(number);
    });
    connect(ui->presetDumpButton, &QPushButton::clicked, this, &MainWindow::downloadAllPresets);
    connect(ui->refreshButton, &QPushButton::clicked, this, &MainWindow::refresh);
    connect(ui->midiButton, &QPushButton::clicked, this, [this]() {
        QMetaObject::invokeMethod(device_, "requestInfo", Qt::QueuedConnection);
    });
    connect(ui->saveButton, &QPushButton::clicked, this, &MainWindow::confirmSave);
    connect(ui->quitButton, &QPushButton::clicked, this, &MainWindow::confirmQuit);
    connect(ui->resetButton, &QPushButton::clicked, this, &MainWindow::confirmResetCurrent);
    connect(ui->resetAllButton, &QPushButton::clicked, this, &MainWindow::confirmResetAll);
    connect(ui->saveStateButton, &QPushButton::clicked, this, &MainWindow::saveStateFile);
    connect(ui->loadStateButton, &QPushButton::clicked, this, &MainWindow::loadStateFile);

    ui->tuningLibraryCombo->setSizeAdjustPolicy(QComboBox::AdjustToMinimumContentsLengthWithIcon);
    ui->tuningLibraryCombo->setMinimumContentsLength(10);
    connect(ui->tuningApplyButton, &QPushButton::clicked, this, &MainWindow::applySelectedTuning);
    connect(ui->gtdbReadButton, &QPushButton::clicked, this, &MainWindow::readGtdbLink);
    connect(ui->gtdbLinkEdit, &QLineEdit::returnPressed, this, &MainWindow::readGtdbLink);
    connect(ui->tuningSaveButton, &QPushButton::clicked, this, &MainWindow::saveCurrentTuning);
    connect(ui->tuningReloadButton, &QPushButton::clicked, this, [this]() { reloadTuningLibrary(true); });
    connect(ui->tuningNormalizeButton, &QPushButton::clicked, this, &MainWindow::normalizeTuningLibraryFile);
    reloadTuningLibrary(false);
    initPresetList();
    loadPresetCache();

    updateChannelList(1);
    updateWhammyLimit();
    updateVelocityCaption(QStringLiteral("velocity_table_guitar"), ui->velocityTableGuitarSpin->value());
    updateVelocityCaption(QStringLiteral("velocity_table_synth"), ui->velocityTableSynthSpin->value());
    updateVelocityCaption(QStringLiteral("velocity_table_midi"), ui->velocityTableMidiSpin->value());
    updateTuningLabels();
}

void MainWindow::connectDevice() {
    deviceThread_ = new QThread(this);
    device_ = new YrgDevice(preferredPort_);
    device_->moveToThread(deviceThread_);
    connect(deviceThread_, &QThread::finished, device_, &QObject::deleteLater);
    connect(device_, &YrgDevice::stateReady, this, &MainWindow::applyState);
    connect(device_, &YrgDevice::writeResult, this, &MainWindow::onWriteResult);
    connect(device_, &YrgDevice::gainResult, this, &MainWindow::onGainResult);
    connect(device_, &YrgDevice::tuningResult, this, &MainWindow::onTuningResult);
    connect(device_, &YrgDevice::presetSelected, this, &MainWindow::onPresetSelected);
    connect(device_, &YrgDevice::presetInfoReady, this, &MainWindow::onPresetInfoReady);
    connect(device_, &YrgDevice::presetDumpProgress, this, &MainWindow::onPresetDumpProgress);
    connect(device_, &YrgDevice::presetDumpFinished, this, &MainWindow::onPresetDumpFinished);
    connect(device_, &YrgDevice::saved, this, &MainWindow::onSaved);
    connect(device_, &YrgDevice::resetFinished, this, &MainWindow::onResetFinished);
    connect(device_, &YrgDevice::parametersApplied, this, &MainWindow::onParametersApplied);
    connect(device_, &YrgDevice::infoReady, this, &MainWindow::onInfoReady);
    deviceThread_->start();
}

void MainWindow::bindSpin(const QString &key, SpinBox *spin) {
    spins_.insert(key, spin);
    connect(spin, qOverload<int>(&QSpinBox::valueChanged), this, [this, key](int value) {
        if (applying_) return;
        if (key == QLatin1String("open_tuning_value")) {
            writeScalar(key, value < 0 ? value + 128 : value);
            const int slot = customSlotForValue(value);
            if (slot >= 0 && slot < customTuningSlots_.size() &&
                customTuningSlots_.at(slot).size() >= 6) {
                applying_ = true;
                for (int i = 0; i < tuningSpins_.size() && i < 6; ++i) {
                    tuningNotes_[i] = customTuningSlots_.at(slot).at(i);
                    QSignalBlocker blocker(tuningSpins_.at(i));
                    tuningSpins_.at(i)->setValue(tuningNotes_.at(i));
                }
                tuningShift_ = 0;
                {
                    QSignalBlocker blocker(tuningShiftSpin_);
                    tuningShiftSpin_->setValue(0);
                }
                applying_ = false;
                updateTuningLabels();
            }
            exportTuningState();
            return;
        }
        writeScalar(key, value);
    });
}

void MainWindow::bindCheck(const QString &key, QCheckBox *check) {
    checks_.insert(key, check);
    connect(check, &QCheckBox::toggled, this, [this, key](bool on) {
        if (applying_) return;
        writeScalar(key, on);
    });
}

void MainWindow::bindRadio(const QString &key, QRadioButton *radio) {
    radios_.insert(key, radio);
    connect(radio, &QRadioButton::toggled, this, [this, key](bool on) {
        if (applying_) return;
        writeScalar(key, on);
    });
}

void MainWindow::populateOpenTuningList() {
    QComboBox *combo = ui->openTuningCombo;
    if (!combo) return;
    QSignalBlocker blocker(combo);
    combo->setSizeAdjustPolicy(QComboBox::AdjustToMinimumContentsLengthWithIcon);
    combo->setMinimumContentsLength(8);
    combo->clear();
    for (const OpenTuningEntry &entry : kOpenTunings) {
        const QString text = QStringLiteral("%1. %2")
                                 .arg(entry.number)
                                 .arg(QString::fromLatin1(entry.name));
        combo->addItem(text, entry.number);
    }
    for (int custom = -1; custom >= -9; --custom) {
        combo->addItem(QStringLiteral("%1. Custom tuning %2").arg(custom).arg(-custom), custom);
    }
}

void MainWindow::syncOpenTuningCombo(int number) {
    QComboBox *combo = ui->openTuningCombo;
    if (!combo) return;
    const QSignalBlocker blocker(combo);
    int dynamicIndex = -1;
    if (combo->count() > 0) {
        const int last = combo->count() - 1;
        if (combo->itemData(last, Qt::UserRole + 1).toBool()) dynamicIndex = last;
    }
    int index = -1;
    for (int i = 0; i < combo->count(); ++i) {
        if (i == dynamicIndex) continue;
        if (combo->itemData(i).toInt() == number) {
            index = i;
            break;
        }
    }
    if (index >= 0) {
        if (dynamicIndex >= 0) combo->removeItem(dynamicIndex);
        combo->setCurrentIndex(index);
    } else {
        const QString text = QStringLiteral("%1. (not in manual)").arg(number);
        if (dynamicIndex >= 0) {
            combo->setItemText(dynamicIndex, text);
            combo->setItemData(dynamicIndex, number, Qt::UserRole);
            combo->setCurrentIndex(dynamicIndex);
        } else {
            combo->addItem(text, number);
            const int added = combo->count() - 1;
            combo->setItemData(added, true, Qt::UserRole + 1);
            combo->setCurrentIndex(added);
        }
    }
    if (combo->currentIndex() >= 0) {
        combo->setToolTip(QStringLiteral("Currently selected tuning:\n%1")
                              .arg(combo->currentText()));
    }
}

void MainWindow::reloadTuningLibrary(bool interactive) {
    const QString path = tuningLibraryPath();
    QString previousName;
    if (ui->tuningLibraryCombo && ui->tuningLibraryCombo->currentIndex() >= 0) {
        const int previousIndex = ui->tuningLibraryCombo->itemData(ui->tuningLibraryCombo->currentIndex()).toInt();
        if (previousIndex >= 0 && previousIndex < tuningLibraryEntries_.size()) {
            previousName = tuningLibraryEntries_.at(previousIndex).name;
        }
    }
    QString error;
    const TuningLibraryLoad load = loadTuningLibrary(path, error);
    tuningLibraryEntries_.clear();
    tuningLibraryWarnings_ = load.warnings;
    if (!error.isEmpty()) {
        refreshTuningLibraryCombo();
        writeReaperTuningsLibrary(tuningLibraryEntries_);
        const QString tip = QStringLiteral("Tuning library file: %1\n\n%2").arg(path, error);
        ui->tuningLibraryHead->setToolTip(tip);
        ui->tuningLibraryCombo->setToolTip(tip);
        if (interactive) {
            QMessageBox::warning(this, QStringLiteral("Tuning Library"), error);
            setStatus(QStringLiteral("Tuning library error: %1").arg(error), true);
        }
        return;
    }

    for (const TuningLibraryConflict &conflict : load.conflicts) {
        const QString key = conflict.name.toLower();
        QVector<int> chosen;
        bool hasChosen = false;
        if (tuningConflictChoices_.contains(key)) {
            chosen = tuningConflictChoices_.value(key);
            hasChosen = true;
        } else if (interactive) {
            QMessageBox box(this);
            box.setWindowTitle(QStringLiteral("Tuning library conflict"));
            box.setText(QStringLiteral("Tuning \"%1\" has different notes and midi_notes:\n\n"
                                       "notes: %2\nmidi_notes: %3\n\nWhich one should be used?")
                            .arg(conflict.name, formatNoteNames(conflict.notesFromNotes),
                                 formatMidiNotes(conflict.notesFromMidi)));
            box.setIcon(QMessageBox::Warning);
            auto *useNotes = box.addButton(QStringLiteral("Use notes"), QMessageBox::AcceptRole);
            auto *useMidi = box.addButton(QStringLiteral("Use midi_notes"), QMessageBox::AcceptRole);
            auto *skip = box.addButton(QStringLiteral("Skip"), QMessageBox::RejectRole);
            box.exec();
            if (box.clickedButton() == useNotes) {
                chosen = conflict.notesFromNotes;
                hasChosen = true;
            } else if (box.clickedButton() == useMidi) {
                chosen = conflict.notesFromMidi;
                hasChosen = true;
            }
            Q_UNUSED(skip);
        }
        if (hasChosen) {
            tuningConflictChoices_.insert(key, chosen);
            TuningLibraryEntry entry;
            entry.name = conflict.name;
            entry.notes = chosen;
            tuningLibraryEntries_.append(entry);
        } else {
            tuningLibraryWarnings_.append(
                QStringLiteral("[%1]: notes and midi_notes differ (skipped)").arg(conflict.name));
        }
    }
    tuningLibraryEntries_ += load.entries;
    refreshTuningLibraryCombo(previousName);
    writeReaperTuningsLibrary(tuningLibraryEntries_);

    QString tip = QStringLiteral("Tuning library: %1 tuning(s)\nEditable file: %2\n"
                                 "Sections: [Name], midi_notes = 0..127, notes = note names (C4 = 60), optional open_tuning = 0..64")
                      .arg(tuningLibraryEntries_.size())
                      .arg(path);
    if (!load.exists) tip += QStringLiteral("\nFile does not exist yet — use Save current…");
    if (load.needsNormalize) tip += QStringLiteral("\nMissing or invalid fields can be completed with Normalize.");
    if (!tuningLibraryWarnings_.isEmpty()) {
        tip += QStringLiteral("\n\nWarnings:\n") + tuningLibraryWarnings_.join(QStringLiteral("\n"));
    }
    ui->tuningLibraryHead->setToolTip(tip);
    ui->tuningLibraryCombo->setToolTip(tip);

    if (interactive) {
        if (!tuningLibraryWarnings_.isEmpty()) {
            QMessageBox::warning(this, QStringLiteral("Tuning Library"),
                                 tuningLibraryWarnings_.join(QStringLiteral("\n")));
        }
        setStatus(load.exists
                      ? QStringLiteral("Tuning library loaded: %1 tuning(s)").arg(tuningLibraryEntries_.size())
                      : QStringLiteral("Tuning library not found: %1").arg(path));
    }
}

void MainWindow::refreshTuningLibraryCombo(const QString &selectName) {
    QComboBox *combo = ui->tuningLibraryCombo;
    if (!combo) return;
    QString wanted = selectName;
    if (wanted.isEmpty() && combo->currentIndex() >= 0) {
        const int idx = combo->itemData(combo->currentIndex()).toInt();
        if (idx >= 0 && idx < tuningLibraryEntries_.size()) wanted = tuningLibraryEntries_.at(idx).name;
    }
    const QSignalBlocker blocker(combo);
    combo->clear();
    int selected = -1;
    for (int i = 0; i < tuningLibraryEntries_.size(); ++i) {
        const TuningLibraryEntry &entry = tuningLibraryEntries_.at(i);
        combo->addItem(QStringLiteral("%1 — %2").arg(entry.name, formatNoteNames(entry.notes)), i);
        QString itemTip = QStringLiteral("%1\nnotes: %2\nmidi_notes: %3")
                              .arg(entry.name, formatNoteNames(entry.notes), formatMidiNotes(entry.notes));
        if (entry.hasOpenTuning) {
            itemTip += QStringLiteral("\nopen_tuning: %1").arg(entry.openTuning);
        }
        combo->setItemData(i, itemTip, Qt::ToolTipRole);
        if (!wanted.isEmpty() && entry.name.compare(wanted, Qt::CaseInsensitive) == 0) selected = i;
    }
    if (tuningLibraryEntries_.isEmpty()) {
        combo->addItem(QStringLiteral("(no tunings in library)"), -1);
        combo->setEnabled(false);
        ui->tuningApplyButton->setEnabled(false);
    } else {
        combo->setEnabled(true);
        ui->tuningApplyButton->setEnabled(true);
        combo->setCurrentIndex(selected >= 0 ? selected : 0);
    }
}

void MainWindow::initPresetList() {
    if (!ui->presetList) return;
    presetInfos_.clear();
    presetInfos_.resize(100);
    const QSignalBlocker blocker(ui->presetList);
    ui->presetList->clear();
    for (int number = 1; number <= 99; ++number) {
        PresetInfo info;
        info.number = number;
        presetInfos_[number] = info;
        auto *item = new QListWidgetItem();
        item->setText(presetRowText(info));
        item->setData(Qt::UserRole, number);
        item->setSizeHint(QSize(0, 40));
        item->setForeground(QColor(QStringLiteral("#6f8192")));
        item->setToolTip(presetTooltip(info));
        ui->presetList->addItem(item);
    }
}

void MainWindow::loadPreset(int number) {
    if (dumpingPresets_) return;
    number = std::clamp(number, 1, 99);
    if (presetSpin_) presetSpin_->setValue(number);
    if (ui->presetList && ui->presetList->count() >= number) {
        const QSignalBlocker blocker(ui->presetList);
        ui->presetList->setCurrentRow(number - 1);
    }
    setStatus(QStringLiteral("Selecting preset %1…").arg(number));
    QMetaObject::invokeMethod(device_, "selectPreset", Qt::QueuedConnection, Q_ARG(int, number));
}

QString MainWindow::presetTuningTitle(const PresetInfo &info) const {
    if (!info.ok) return QString();
    if (!info.openTuning) return QStringLiteral("Standard E");
    if (info.openTuningValue < 0) {
        if (info.customNotes.size() == 6) {
            for (const TuningLibraryEntry &entry : tuningLibraryEntries_) {
                if (entry.notes == info.customNotes) return entry.name;
            }
        }
        return QStringLiteral("Custom tuning %1").arg(-info.openTuningValue);
    }
    if (const OpenTuningEntry *entry = findOpenTuningEntry(info.openTuningValue)) {
        const QString full = QString::fromLatin1(entry->name);
        const int colon = full.indexOf(':');
        if (colon > 0) return full.left(colon).trimmed();
        return full;
    }
    return QStringLiteral("Tuning %1").arg(info.openTuningValue);
}

QString MainWindow::presetTuningNotes(const PresetInfo &info) const {
    if (!info.ok) return QString();
    if (!info.openTuning) return QStringLiteral("E A D G B E");
    if (info.openTuningValue >= 0) {
        if (const OpenTuningEntry *entry = findOpenTuningEntry(info.openTuningValue)) {
            const QString full = QString::fromLatin1(entry->name);
            const int colon = full.indexOf(':');
            if (colon >= 0) {
                const QString notes = full.mid(colon + 1).trimmed();
                if (!notes.isEmpty()) return notes;
            }
        }
    }
    if (info.customNotes.size() == 6) return noteLetters(info.customNotes);
    return QStringLiteral("—");
}

QString MainWindow::presetRowText(const PresetInfo &info) const {
    const QString number = QStringLiteral("%1").arg(info.number, 3, 10, QLatin1Char('0'));
    if (!info.ok) return QStringLiteral("%1  —").arg(number);
    QString line2 = presetTuningNotes(info);
    if (info.patch > 0) line2 += QStringLiteral("  ·  Patch %1").arg(info.patch);
    if (info.midiChannel > 0) line2 += QStringLiteral("  ·  Ch %1").arg(info.midiChannel);
    return QStringLiteral("%1  %2\n%3").arg(number, presetTuningTitle(info), line2);
}

QString MainWindow::presetTooltip(const PresetInfo &info) const {
    if (!info.ok) {
        return QStringLiteral("Preset %1 — not read yet.\nClick to select it and read it from the guitar.")
            .arg(info.number);
    }
    QStringList lines;
    lines << QStringLiteral("Preset %1").arg(info.number);
    lines << QStringLiteral("Tuning: %1 — %2").arg(presetTuningTitle(info), presetTuningNotes(info));
    lines << QStringLiteral("Open Tuning: %1 (number %2)")
                 .arg(info.openTuning ? QStringLiteral("on") : QStringLiteral("off"))
                 .arg(info.openTuningValue);
    lines << QStringLiteral("Patch %1 · MIDI channel %2").arg(info.patch).arg(info.midiChannel);
    lines << QStringLiteral("Guitar sound %1 · Synth sound %2").arg(info.guitarValue).arg(info.synthValue);
    lines << QStringLiteral("Volumes: guitar %1, synth %2, track %3")
                 .arg(info.volumeGuitar)
                 .arg(info.volumeSynth)
                 .arg(info.volumeTrack);
    lines << QStringLiteral("Transpose %1 · Track %2 · Velocity %3")
                 .arg(info.transpose)
                 .arg(info.track)
                 .arg(info.velocity);
    QStringList flags;
    if (info.guitarOn) flags << QStringLiteral("Guitar");
    if (info.synthOn) flags << QStringLiteral("Synth");
    if (info.youRock) flags << QStringLiteral("You Rock");
    if (info.tapMode) flags << QStringLiteral("Tap");
    if (info.slideMode) flags << QStringLiteral("Slide");
    if (info.leftHanded) flags << QStringLiteral("Left-handed");
    lines << QStringLiteral("Modes: %1")
                 .arg(flags.isEmpty() ? QStringLiteral("none") : flags.join(QStringLiteral(", ")));
    return lines.join(QLatin1Char('\n'));
}

void MainWindow::updatePresetListItem(int number) {
    if (!ui->presetList || number < 1 || number > 99 || number >= presetInfos_.size()) return;
    QListWidgetItem *item = ui->presetList->item(number - 1);
    if (!item) return;
    const PresetInfo &info = presetInfos_.at(number);
    item->setText(presetRowText(info));
    item->setToolTip(presetTooltip(info));
    const bool current = presetSpin_ && presetSpin_->value() == number;
    QColor color;
    if (!info.ok) color = QColor(QStringLiteral("#6f8192"));
    else if (current) color = QColor(QStringLiteral("#a9f56f"));
    else color = QColor(QStringLiteral("#dce8f2"));
    item->setForeground(color);
    QFont font = item->font();
    font.setBold(info.ok && current);
    item->setFont(font);
}

void MainWindow::updatePresetFromParams(int fallbackNumber, const QVariantMap &params) {
    const PresetInfo info = makePresetInfo(fallbackNumber, params);
    if (info.number < 1 || info.number > 99) return;
    const int previous = activePreset_;
    if (presetInfos_.size() < 100) presetInfos_.resize(100);
    presetInfos_[info.number] = info;
    activePreset_ = info.number;
    if (previous != activePreset_) updatePresetListItem(previous);
    updatePresetListItem(activePreset_);
    if (ui->presetList && ui->presetList->count() >= activePreset_) {
        const QSignalBlocker blocker(ui->presetList);
        ui->presetList->setCurrentRow(activePreset_ - 1);
        if (QListWidgetItem *item = ui->presetList->item(activePreset_ - 1)) {
            ui->presetList->scrollToItem(item, QAbstractItemView::PositionAtCenter);
        }
    }
}

QString MainWindow::presetCachePath() const {
    return QDir(nrgzConfigDir()).filePath(QStringLiteral("presets.json"));
}

bool MainWindow::loadPresetCache() {
    const QString path = presetCachePath();
    QFile file(path);
    if (!file.exists() || !file.open(QIODevice::ReadOnly)) return false;
    QJsonParseError parseError {};
    const QJsonDocument doc = QJsonDocument::fromJson(file.readAll(), &parseError);
    if (parseError.error != QJsonParseError::NoError || !doc.isObject()) return false;
    const QJsonObject root = doc.object();
    if (root.value(QStringLiteral("format")).toString() !=
            QLatin1String("nobody-rocks-guitar-zero-all-presets") ||
        root.value(QStringLiteral("version")).toInt() != 1 ||
        !root.value(QStringLiteral("presets")).isArray()) {
        return false;
    }
    const QJsonArray presets = root.value(QStringLiteral("presets")).toArray();
    if (presets.isEmpty()) return false;
    if (presetInfos_.size() < 100) presetInfos_.resize(100);
    int loaded = 0;
    for (const QJsonValue &value : presets) {
        if (!value.isObject()) continue;
        const QJsonObject object = value.toObject();
        const int number = object.value(QStringLiteral("preset")).toInt();
        if (number < 1 || number > 99) continue;
        const QVariantMap params = object.value(QStringLiteral("parameters")).toObject().toVariantMap();
        PresetInfo info = makePresetInfo(number, params);
        info.ok = true;
        info.openTuning = object.value(QStringLiteral("open_tuning")).toBool(info.openTuning);
        info.openTuningValue =
            object.value(QStringLiteral("open_tuning_value")).toInt(info.openTuningValue);
        info.patch = object.value(QStringLiteral("patch")).toInt(info.patch);
        info.midiChannel = object.value(QStringLiteral("midi_channel")).toInt(info.midiChannel);
        info.transpose = object.value(QStringLiteral("transpose")).toInt(info.transpose);
        info.customNotes.clear();
        for (const QJsonValue &note : object.value(QStringLiteral("custom_notes")).toArray()) {
            info.customNotes.append(note.toInt());
        }
        info.params = params;
        presetInfos_[number] = info;
        updatePresetListItem(number);
        ++loaded;
    }
    if (loaded > 0 && ui->presetSidebarHead) {
        const QString when = root.value(QStringLiteral("saved_at")).toString();
        QString tip = QStringLiteral("Cached presets: %1\nPress \"Get All Presets…\" to refresh from the guitar.")
                          .arg(QDir::toNativeSeparators(path));
        if (!when.isEmpty()) tip += QStringLiteral("\nSaved: %1").arg(when);
        ui->presetSidebarHead->setToolTip(tip);
    }
    return loaded > 0;
}

void MainWindow::downloadAllPresets() {
    if (dumpingPresets_) return;
    if (!deviceReady_) {
        QMessageBox::warning(this, QStringLiteral("Get All Presets"),
                             QStringLiteral("No device is connected. Press Refresh and try again."));
        return;
    }
    const QString cachePath = presetCachePath();
    QMessageBox warning(this);
    warning.setWindowTitle(QStringLiteral("Get All Presets"));
    warning.setIcon(QMessageBox::Warning);
    warning.setText(QStringLiteral("Read all 99 presets from the guitar?"));
    warning.setInformativeText(QStringLiteral(
        "This will switch through all 99 presets and read their settings one by one.\n"
        "It is a long operation and may take several minutes. Do not disconnect the guitar "
        "or turn it off while reading.\n\n"
        "The result replaces:\n%1\nand is loaded automatically on the next launch until you "
        "run Get All Presets again.\n\nThe currently selected preset will be restored "
        "afterwards. Nothing is written to the guitar.")
        .arg(QDir::toNativeSeparators(cachePath)));
    auto *go = warning.addButton(QStringLiteral("Get All"), QMessageBox::AcceptRole);
    auto *cancel = warning.addButton(QStringLiteral("Cancel"), QMessageBox::RejectRole);
    warning.setDefaultButton(cancel);
    warning.setEscapeButton(cancel);
    warning.exec();
    if (warning.clickedButton() != go) return;

    presetDumpPath_ = cachePath;
    presetDumpRestore_ = presetSpin_->value();
    dumpingPresets_ = true;
    if (ui->presetSidebarHead) ui->presetSidebarHead->setText(QStringLiteral("Presets — 0/99"));
    ui->presetDumpButton->setEnabled(false);
    ui->presetDumpButton->setText(QStringLiteral("Reading…"));
    ui->presetList->setEnabled(false);
    ui->getPresetButton->setEnabled(false);
    ui->refreshButton->setEnabled(false);
    setStatus(QStringLiteral("Reading all presets: 0/99…"));
    QMetaObject::invokeMethod(device_, "dumpAllPresets", Qt::QueuedConnection,
                              Q_ARG(int, presetDumpRestore_));
}

bool MainWindow::savePresetDump(const QString &path, QString &error) const {
    QJsonArray presets;
    for (int number = 1; number <= 99; ++number) {
        if (number >= presetInfos_.size() || !presetInfos_.at(number).ok) {
            error = QStringLiteral("Preset %1 was not read").arg(number);
            return false;
        }
        const PresetInfo &info = presetInfos_.at(number);
        QJsonObject object;
        object.insert(QStringLiteral("preset"), info.number);
        object.insert(QStringLiteral("tuning"), presetTuningTitle(info));
        object.insert(QStringLiteral("tuning_notes"), presetTuningNotes(info));
        object.insert(QStringLiteral("open_tuning"), info.openTuning);
        object.insert(QStringLiteral("open_tuning_value"), info.openTuningValue);
        object.insert(QStringLiteral("transpose"), info.transpose);
        object.insert(QStringLiteral("patch"), info.patch);
        object.insert(QStringLiteral("midi_channel"), info.midiChannel);
        QVariantList custom;
        for (int note : info.customNotes) custom.append(note);
        object.insert(QStringLiteral("custom_notes"), QJsonArray::fromVariantList(custom));
        object.insert(QStringLiteral("parameters"), QJsonObject::fromVariantMap(info.params));
        presets.append(object);
    }
    QJsonObject root;
    root.insert(QStringLiteral("format"), QStringLiteral("nobody-rocks-guitar-zero-all-presets"));
    root.insert(QStringLiteral("version"), 1);
    root.insert(QStringLiteral("scope"), QStringLiteral("all-presets"));
    root.insert(QStringLiteral("scope_note"),
                QStringLiteral("Contains all 99 presets (parameters shown in this panel), not a raw flash image."));
    root.insert(QStringLiteral("saved_at"), QDateTime::currentDateTimeUtc().toString(Qt::ISODate));
    root.insert(QStringLiteral("preset_count"), presets.size());
    root.insert(QStringLiteral("presets"), presets);
    QSaveFile file(path);
    if (!file.open(QIODevice::WriteOnly)) {
        error = QStringLiteral("Cannot open %1 for writing").arg(path);
        return false;
    }
    file.write(QJsonDocument(root).toJson(QJsonDocument::Indented));
    if (!file.commit()) {
        error = QStringLiteral("Cannot write %1").arg(path);
        return false;
    }
    return true;
}

void MainWindow::applySelectedTuning() {
    QComboBox *combo = ui->tuningLibraryCombo;
    if (!combo || combo->currentIndex() < 0) return;
    bool ok = false;
    const int entryIndex = combo->itemData(combo->currentIndex()).toInt(&ok);
    if (!ok || entryIndex < 0 || entryIndex >= tuningLibraryEntries_.size()) return;
    const TuningLibraryEntry entry = tuningLibraryEntries_.at(entryIndex);
    if (entry.notes.size() != 6) return;

    bool outside = false;
    for (int i = 0; i < 6; ++i) {
        if (!isOfficialTuningNote(i, entry.notes.at(i))) {
            outside = true;
            break;
        }
    }
    if (outside && !ui->extendedTuningCheck->isChecked()) {
        const QSignalBlocker blocker(ui->extendedTuningCheck);
        ui->extendedTuningCheck->setChecked(true);
    }

    applying_ = true;
    for (int i = 0; i < tuningSpins_.size() && i < 6; ++i) {
        tuningNotes_[i] = std::clamp(entry.notes.at(i), 0, 127);
        const QSignalBlocker blocker(tuningSpins_.at(i));
        tuningSpins_.at(i)->setValue(tuningNotes_.at(i));
    }
    tuningShift_ = 0;
    {
        const QSignalBlocker blocker(tuningShiftSpin_);
        tuningShiftSpin_->setValue(0);
    }
    applying_ = false;
    updateTuningLabels();
    if (entry.hasOpenTuning && entry.openTuning >= 0 && entry.openTuning <= 64) {
        ui->openTuningValueSpin->setValue(entry.openTuning);
        syncOpenTuningCombo(entry.openTuning);
        updateCurrentPresetTuningCache();
    } else {
        ensureCustomTuningSlots();
        const int fallback = customSlotForValue(ui->openTuningValueSpin->value());
        const int slot = chooseCustomSlotForNotes(tuningNotes_, fallback);
        selectCustomTuningSlot(slot, true);
    }
    ensureOpenTuningEnabled();
    gtdbSuggestedName_.clear();
    setStatus(QStringLiteral("Applied tuning \"%1\" from library").arg(entry.name));
}

void MainWindow::readGtdbLink() {
    const GtdbLinkParse parsed = parseGtdbLink(ui->gtdbLinkEdit->text());
    if (!parsed.ok) {
        setStatus(QStringLiteral("GTDB link error: %1").arg(parsed.error), true);
        QMessageBox::warning(this, QStringLiteral("GTDB link"), parsed.error);
        return;
    }
    const int stringCount = parsed.pitchClasses.size();
    if (stringCount < 6) {
        const QString message =
            QStringLiteral("GTDB link \"%1\" has %2 strings; the YRG-1000 requires 6.")
                .arg(parsed.slug)
                .arg(stringCount);
        setStatus(QStringLiteral("GTDB link error: %1").arg(message), true);
        QMessageBox::warning(this, QStringLiteral("GTDB link"), message);
        return;
    }

    QVector<int> selectedPitchClasses = parsed.pitchClasses;
    QString detail = QStringLiteral("6 strings");
    QString suggestedName = QStringLiteral("GTDB %1").arg(parsed.slug);
    if (stringCount > 6) {
        if (!chooseGtdbStrings(parsed, selectedPitchClasses, detail)) {
            setStatus(QStringLiteral("GTDB link cancelled"));
            return;
        }
        suggestedName = QStringLiteral("GTDB %1 (%2)").arg(parsed.slug, detail);
    }
    const QVector<int> notes = assignGuitarOctaves(selectedPitchClasses);
    if (notes.size() != 6) {
        const QString message = QStringLiteral("Could not choose MIDI octaves for GTDB link \"%1\"").arg(parsed.slug);
        setStatus(QStringLiteral("GTDB link error: %1").arg(message), true);
        QMessageBox::warning(this, QStringLiteral("GTDB link"), message);
        return;
    }
    QString statusText = QStringLiteral("Loaded GTDB \"%1\" (%2): %3 (%4)")
                             .arg(parsed.slug, detail, formatNoteNames(notes), formatMidiNotes(notes));
    if (parsed.ignoredVariation) {
        statusText += QStringLiteral(" — ?variation ignored, octaves auto-selected");
    }
    applyGtdbNotes(notes, statusText, suggestedName);
}

bool MainWindow::chooseGtdbStrings(const GtdbLinkParse &parsed,
                                   QVector<int> &selectedPitchClasses,
                                   QString &selectionLabel) {
    const int count = parsed.pitchClasses.size();
    QDialog dialog(this);
    dialog.setWindowTitle(QStringLiteral("GTDB: choose 6 strings"));
    dialog.setMinimumWidth(420);
    auto *root = new QVBoxLayout(&dialog);
    auto *info = new QLabel(
        QStringLiteral("GTDB link \"%1\" has %2 strings. Choose the 6 strings to use on the "
                       "YRG-1000, from low string to high string:")
            .arg(parsed.slug)
            .arg(count),
        &dialog);
    info->setWordWrap(true);
    root->addWidget(info);

    auto *form = new QFormLayout;
    QVector<QComboBox *> combos;
    for (int i = 0; i < 6; ++i) {
        auto *combo = new QComboBox(&dialog);
        for (int j = 0; j < count; ++j) {
            QString suffix;
            if (j == 0) suffix = QStringLiteral(" (lowest)");
            else if (j == count - 1) suffix = QStringLiteral(" (highest)");
            combo->addItem(QStringLiteral("%1: %2%3").arg(j + 1).arg(parsed.noteNames.at(j), suffix), j);
        }
        combo->setCurrentIndex(count - 6 + i);
        QString role;
        if (i == 0) role = QStringLiteral(" (low)");
        else if (i == 5) role = QStringLiteral(" (high)");
        form->addRow(QStringLiteral("YRG string %1%2").arg(i + 1).arg(role), combo);
        combos.append(combo);
    }
    root->addLayout(form);
    auto *buttons = new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel, &dialog);
    if (QPushButton *okButton = buttons->button(QDialogButtonBox::Ok)) {
        okButton->setText(QStringLiteral("Use strings"));
    }
    connect(buttons, &QDialogButtonBox::accepted, &dialog, &QDialog::accept);
    connect(buttons, &QDialogButtonBox::rejected, &dialog, &QDialog::reject);
    root->addWidget(buttons);

    while (dialog.exec() == QDialog::Accepted) {
        QVector<int> indices;
        for (QComboBox *combo : combos) indices.append(combo->currentData().toInt());
        bool ordered = true;
        for (int i = 1; i < indices.size(); ++i) {
            if (indices.at(i) <= indices.at(i - 1)) {
                ordered = false;
                break;
            }
        }
        if (!ordered) {
            QMessageBox::warning(&dialog, QStringLiteral("GTDB strings"),
                                 QStringLiteral("Choose six different strings in ascending order, from low to high."));
            continue;
        }
        selectedPitchClasses.clear();
        QStringList parts;
        for (int index : indices) {
            selectedPitchClasses.append(parsed.pitchClasses.at(index));
            parts.append(QString::number(index + 1));
        }
        bool contiguous = true;
        for (int i = 1; i < indices.size(); ++i) {
            if (indices.at(i) != indices.at(i - 1) + 1) {
                contiguous = false;
                break;
            }
        }
        if (contiguous) {
            selectionLabel = QStringLiteral("strings %1-%2").arg(indices.first() + 1).arg(indices.last() + 1);
        } else {
            selectionLabel = QStringLiteral("strings %1").arg(parts.join(QStringLiteral(",")));
        }
        return true;
    }
    return false;
}

void MainWindow::applyGtdbNotes(const QVector<int> &notes, const QString &statusText,
                                const QString &suggestedName) {
    if (notes.size() != 6) return;
    bool outside = false;
    for (int i = 0; i < 6; ++i) {
        if (!isOfficialTuningNote(i, notes.at(i))) {
            outside = true;
            break;
        }
    }
    if (outside && !ui->extendedTuningCheck->isChecked()) {
        const QSignalBlocker blocker(ui->extendedTuningCheck);
        ui->extendedTuningCheck->setChecked(true);
    }
    applying_ = true;
    for (int i = 0; i < tuningSpins_.size() && i < 6; ++i) {
        tuningNotes_[i] = std::clamp(notes.at(i), 0, 127);
        const QSignalBlocker blocker(tuningSpins_.at(i));
        tuningSpins_.at(i)->setValue(tuningNotes_.at(i));
    }
    tuningShift_ = 0;
    {
        const QSignalBlocker blocker(tuningShiftSpin_);
        tuningShiftSpin_->setValue(0);
    }
    applying_ = false;
    updateTuningLabels();
    ensureCustomTuningSlots();
    const int fallback = customSlotForValue(ui->openTuningValueSpin->value());
    const int slot = chooseCustomSlotForNotes(tuningNotes_, fallback);
    selectCustomTuningSlot(slot, true);
    ensureOpenTuningEnabled();
    gtdbSuggestedName_ = suggestedName;
    setStatus(statusText);
}

void MainWindow::saveCurrentTuning() {
    const QString path = tuningLibraryPath();
    QString suggested = gtdbSuggestedName_;
    if (suggested.isEmpty() && ui->tuningLibraryCombo && ui->tuningLibraryCombo->currentIndex() >= 0) {
        const int idx = ui->tuningLibraryCombo->itemData(ui->tuningLibraryCombo->currentIndex()).toInt();
        if (idx >= 0 && idx < tuningLibraryEntries_.size()) suggested = tuningLibraryEntries_.at(idx).name;
    }
    bool ok = false;
    const QString name = QInputDialog::getText(this,
                                               QStringLiteral("Save Tuning"),
                                               QStringLiteral("Tuning name:"),
                                               QLineEdit::Normal,
                                               suggested,
                                               &ok)
                             .trimmed();
    if (!ok || name.isEmpty()) return;
    QString error;
    if (!isValidTuningSectionName(name, error)) {
        QMessageBox::warning(this, QStringLiteral("Tuning Library"), error);
        return;
    }
    bool exists = false;
    for (const TuningLibraryEntry &entry : tuningLibraryEntries_) {
        if (entry.name.compare(name, Qt::CaseInsensitive) == 0) {
            exists = true;
            break;
        }
    }
    if (exists) {
        const auto reply = QMessageBox::question(
            this, QStringLiteral("Save Tuning"),
            QStringLiteral("Tuning \"%1\" already exists. Overwrite it?").arg(name));
        if (reply != QMessageBox::Yes) return;
    }
    QVector<int> notes;
    for (int note : tuningNotes_) notes.append(note);
    if (!saveTuningEntry(path, name, notes, error)) {
        QMessageBox::warning(this, QStringLiteral("Tuning Library"), error);
        return;
    }
    tuningConflictChoices_.remove(name.toLower());
    reloadTuningLibrary(false);
    refreshTuningLibraryCombo(name);
    gtdbSuggestedName_.clear();
    setStatus(QStringLiteral("Saved tuning \"%1\" to %2").arg(name, path));
}

void MainWindow::normalizeTuningLibraryFile() {
    const QString path = tuningLibraryPath();
    reloadTuningLibrary(true);
    QString error;
    if (!normalizeTuningLibrary(path, tuningConflictChoices_, error)) {
        QMessageBox::warning(this, QStringLiteral("Tuning Library"), error);
        setStatus(QStringLiteral("Tuning library normalize error: %1").arg(error), true);
        return;
    }
    tuningConflictChoices_.clear();
    reloadTuningLibrary(false);
    setStatus(QStringLiteral("Tuning library normalized: %1").arg(path));
}

void MainWindow::writeScalar(const QString &key, const QVariant &value) {
    QMetaObject::invokeMethod(device_, "writeScalar", Qt::QueuedConnection,
                              Q_ARG(QString, key), Q_ARG(QVariant, value));
    if (key == QLatin1String("transpose") || key == QLatin1String("open_tuning") ||
        key == QLatin1String("open_tuning_value") || key == QLatin1String("midi_channel")) {
        exportTuningState();
    }
}

void MainWindow::refresh() {
    if (refreshing_) return;
    refreshing_ = true;
    setStatus(QStringLiteral("Reading device…"));
    QMetaObject::invokeMethod(device_, "refresh", Qt::QueuedConnection);
}

void MainWindow::setStatus(const QString &text, bool error) {
    if (!statusLabel_) return;
    statusLabel_->setText(text);
    statusLabel_->setStyleSheet(error ? QStringLiteral("color:#e0847a;")
                                      : QStringLiteral("color:#93a9ba;"));
}

void MainWindow::updateChannelList(int channel) {
    if (!channelList_) return;
    static const int mono[4][6] = {
        {1, 2, 3, 4, 5, 6},
        {7, 8, 9, 10, 11, 12},
        {6, 5, 4, 3, 2, 1},
        {12, 11, 10, 9, 8, 7},
    };
    static const char letters[6] = {'E', 'A', 'D', 'G', 'B', 'E'};
    QStringList lines;
    for (int i = 0; i < 6; ++i) {
        const int value = (channel >= 17 && channel <= 20) ? mono[channel - 17][i] : channel;
        lines.append(QStringLiteral("%1: Ch. %2").arg(QChar(letters[i])).arg(value));
    }
    channelList_->setText(lines.join('\n'));
}

void MainWindow::updateTuningLabels() {
    static const char *names[] = {"C", "C#", "D", "D#", "E", "F", "F#", "G", "G#", "A", "A#", "B"};
    for (int i = 0; i < tuningLabels_.size() && i < tuningNotes_.size(); ++i) {
        const int note = ((tuningNotes_.at(i) % 12) + 12) % 12;
        tuningLabels_.at(i)->setText(QString::fromLatin1(names[note]));
    }
    updateTuningRangeHints();
}

void MainWindow::updateTuningRangeHints() {
    int outsideCount = 0;
    for (int i = 0; i < tuningSpins_.size() && i < tuningNotes_.size(); ++i) {
        const bool outOfRange = !isOfficialTuningNote(i, tuningNotes_.at(i));
        if (outOfRange) ++outsideCount;
        SpinBox *spin = tuningSpins_.at(i);
        if (spin->property("outOfRange").toBool() != outOfRange) {
            spin->setProperty("outOfRange", outOfRange);
            spin->style()->unpolish(spin);
            spin->style()->polish(spin);
            spin->update();
        }
    }
    if (!ui->tuningWarningLabel) return;
    if (outsideCount > 0) {
        QString text = QStringLiteral("Extended tuning: %1 string(s) outside official ±12 semitone range")
                           .arg(outsideCount);
        if (!ui->extendedTuningCheck->isChecked()) {
            text += QStringLiteral(" — enable Extended Custom Tuning to edit them");
        }
        ui->tuningWarningLabel->setText(text);
        ui->tuningWarningLabel->setVisible(true);
    } else {
        ui->tuningWarningLabel->clear();
        ui->tuningWarningLabel->setVisible(false);
    }
}

void MainWindow::updateVelocityCaption(const QString &key, int value) {
    auto *label = velocityCaptions_.value(key, nullptr);
    if (!label) return;
    QString name;
    switch (value) {
        case 2: name = QStringLiteral("Soft"); break;
        case 3: name = QStringLiteral("Medium"); break;
        case 4: name = QStringLiteral("Hard"); break;
        default: name = QStringLiteral("Curve %1").arg(value); break;
    }
    label->setText(name);
}

void MainWindow::updateWhammyLimit() {
    if (!slideRangeSpin_ || !whammySpin_) return;
    const int limit = std::max(2, slideRangeSpin_->value());
    whammySpin_->setMaximum(limit);
}

void MainWindow::sendTuning(int slot) {
    QVariantList notes;
    for (int note : tuningNotes_) notes.append(note);
    QMetaObject::invokeMethod(device_, "writeCustomTuning", Qt::QueuedConnection,
                              Q_ARG(int, std::clamp(slot, 0, 8)),
                              Q_ARG(QVariantList, notes));
    exportTuningState();
}

void MainWindow::ensureCustomTuningSlots() {
    QVector<int> standard;
    for (int i = 0; i < 6; ++i) standard.append(kStandardTuningNotes[i]);
    while (customTuningSlots_.size() < 9) customTuningSlots_.append(standard);
    if (customTuningSlots_.size() > 9) customTuningSlots_.resize(9);
    for (int slot = 0; slot < customTuningSlots_.size(); ++slot) {
        if (customTuningSlots_.at(slot).size() < 6) {
            customTuningSlots_[slot] = standard;
        } else if (customTuningSlots_.at(slot).size() > 6) {
            customTuningSlots_[slot].resize(6);
        }
    }
}

int MainWindow::customSlotForValue(int value) const {
    if (value >= -9 && value <= -1) return -value - 1;
    return -1;
}

int MainWindow::chooseCustomSlotForNotes(const QVector<int> &notes, int fallbackSlot) const {
    for (int slot = 0; slot < customTuningSlots_.size(); ++slot) {
        if (customTuningSlots_.at(slot) == notes) return slot;
    }
    QVector<int> standard;
    for (int i = 0; i < 6; ++i) standard.append(kStandardTuningNotes[i]);
    for (int slot = 0; slot < customTuningSlots_.size(); ++slot) {
        if (customTuningSlots_.at(slot) == standard) return slot;
    }
    if (fallbackSlot >= 0 && fallbackSlot < customTuningSlots_.size()) return fallbackSlot;
    return 0;
}

void MainWindow::selectCustomTuningSlot(int slot, bool sendNotes) {
    ensureCustomTuningSlots();
    slot = std::clamp(slot, 0, 8);
    const int value = -slot - 1;
    if (sendNotes) customTuningSlots_[slot] = tuningNotes_;
    if (ui->openTuningValueSpin->value() != value) {
        const QSignalBlocker blocker(ui->openTuningValueSpin);
        ui->openTuningValueSpin->setValue(value);
    }
    syncOpenTuningCombo(value);
    writeScalar(QStringLiteral("open_tuning_value"), value + 128);
    if (sendNotes) sendTuning(slot);
    else exportTuningState();
    updateCurrentPresetTuningCache();
}

void MainWindow::updateCurrentPresetTuningCache() {
    if (!presetSpin_ || presetInfos_.size() < 100) return;
    const int number = std::clamp(presetSpin_->value(), 1, 99);
    PresetInfo &info = presetInfos_[number];
    if (!info.ok) return;
    info.openTuning = ui->openTuningOptionRadio->isChecked();
    info.openTuningValue = ui->openTuningValueSpin->value();
    info.customNotes = tuningNotes_;
    const QVariantMap &params = info.params;
    if (params.contains(QStringLiteral("open_tuning"))) {
        info.params.insert(QStringLiteral("open_tuning"), info.openTuning);
    }
    if (params.contains(QStringLiteral("open_tuning_value"))) {
        info.params.insert(QStringLiteral("open_tuning_value"),
                           info.openTuningValue < 0 ? info.openTuningValue + 128 : info.openTuningValue);
    }
    if (info.params.contains(QStringLiteral("custom_tuning"))) {
        QVariantList notes;
        for (int note : info.customNotes) notes.append(note);
        info.params.insert(QStringLiteral("custom_tuning"), notes);
    }
    updatePresetListItem(number);
}

void MainWindow::exportTuningState() {
    QVector<int> notes;
    const bool openTuning = ui && ui->openTuningOptionRadio &&
                            ui->openTuningOptionRadio->isChecked();
    if (openTuning) {
        const int slot = ui && ui->openTuningValueSpin
                             ? customSlotForValue(ui->openTuningValueSpin->value())
                             : -1;
        if (slot >= 0 && slot < customTuningSlots_.size() &&
            customTuningSlots_.at(slot).size() >= 6) {
            notes = customTuningSlots_.at(slot);
        } else if (tuningNotes_.size() >= 6) {
            notes = tuningNotes_;
        }
    }
    if (notes.size() < 6) {
        for (int i = 0; i < 6; ++i) notes.append(kStandardTuningNotes[i]);
    }
    QVector<int> base;
    base.reserve(6);
    for (int note : notes) base.append(std::clamp(note, 0, 127));
    const int channel = channelSpin_ ? channelSpin_->value() : 0;
    writeReaperStateFile(base, channel);
}

void MainWindow::ensureOpenTuningEnabled() {
    if (!ui->openTuningOptionRadio->isChecked()) {
        const QSignalBlocker blocker(ui->openTuningOptionRadio);
        ui->openTuningOptionRadio->setChecked(true);
    }
    writeScalar(QStringLiteral("open_tuning"), true);
}

void MainWindow::onTuningNoteChanged(int index, int value) {
    if (applying_) return;
    if (index < 0 || index >= tuningNotes_.size()) return;
    if (!ui->extendedTuningCheck->isChecked() && !isOfficialTuningNote(index, value)) {
        if (index < tuningSpins_.size()) {
            QSignalBlocker blocker(tuningSpins_.at(index));
            tuningSpins_.at(index)->setValue(tuningNotes_.at(index));
        }
        updateTuningRangeHints();
        setStatus(QStringLiteral("Outside official ±12 semitone range — enable Extended Custom Tuning"), true);
        return;
    }
    tuningNotes_[index] = value;
    updateTuningLabels();
    ensureCustomTuningSlots();
    int slot = customSlotForValue(ui->openTuningValueSpin->value());
    if (slot < 0) slot = chooseCustomSlotForNotes(tuningNotes_, -1);
    selectCustomTuningSlot(slot, true);
    ensureOpenTuningEnabled();
}

void MainWindow::onTuningShiftChanged(int nextShift) {
    if (applying_) return;
    const int delta = nextShift - tuningShift_;
    if (!ui->extendedTuningCheck->isChecked()) {
        bool allowed = true;
        for (int i = 0; i < tuningNotes_.size() && i < 6; ++i) {
            const int candidate = std::clamp(tuningNotes_.at(i) + delta, 0, 127);
            if (!isOfficialTuningNote(i, candidate)) {
                allowed = false;
                break;
            }
        }
        if (!allowed) {
            QSignalBlocker blocker(tuningShiftSpin_);
            tuningShiftSpin_->setValue(tuningShift_);
            setStatus(QStringLiteral("Shift would leave the official ±12 semitone range — enable Extended Custom Tuning"),
                      true);
            return;
        }
    }
    tuningShift_ = nextShift;
    for (int i = 0; i < tuningSpins_.size(); ++i) {
        tuningNotes_[i] = std::clamp(tuningNotes_.at(i) + delta, 0, 127);
        QSignalBlocker blocker(tuningSpins_[i]);
        tuningSpins_[i]->setValue(tuningNotes_.at(i));
    }
    updateTuningLabels();
    ensureCustomTuningSlots();
    int slot = customSlotForValue(ui->openTuningValueSpin->value());
    if (slot < 0) slot = chooseCustomSlotForNotes(tuningNotes_, -1);
    selectCustomTuningSlot(slot, true);
    ensureOpenTuningEnabled();
}

void MainWindow::applyState(const DeviceState &state) {
    refreshing_ = false;
    if (!state.ok) {
        deviceReady_ = false;
        setStatus(QStringLiteral("Device error: %1")
                      .arg(state.error.isEmpty() ? QStringLiteral("no response") : state.error),
                  true);
        return;
    }
    deviceReady_ = true;
    const QVariantMap &params = state.params;
    const int requestedPreset = presetSpin_->value();
    applying_ = true;

    if (params.contains(QStringLiteral("preset"))) {
        const int reportedPreset = params.value(QStringLiteral("preset")).toInt();
        if (reportedPreset >= 1 && reportedPreset <= 99) presetSpin_->setValue(reportedPreset);
    }
    if (params.contains(QStringLiteral("slide_range"))) {
        slideRangeSpin_->setValue(params.value(QStringLiteral("slide_range")).toInt());
        whammySpin_->setMaximum(std::max(2, slideRangeSpin_->value()));
    }
    for (auto it = spins_.cbegin(); it != spins_.cend(); ++it) {
        if (it.key() == QLatin1String("slide_range") || it.key() == QLatin1String("whammy")) continue;
        if (params.contains(it.key())) {
            int value = params.value(it.key()).toInt();
            if (it.key() == QLatin1String("open_tuning_value") && value >= 119) value -= 128;
            it.value()->setValue(value);
        }
    }
    if (params.contains(QStringLiteral("whammy"))) {
        whammySpin_->setValue(params.value(QStringLiteral("whammy")).toInt());
    }
    for (auto it = checks_.cbegin(); it != checks_.cend(); ++it) {
        if (params.contains(it.key())) it.value()->setChecked(params.value(it.key()).toBool());
    }
    for (auto it = radios_.cbegin(); it != radios_.cend(); ++it) {
        if (params.contains(it.key())) it.value()->setChecked(params.value(it.key()).toBool());
    }
    updateChannelList(params.contains(QStringLiteral("midi_channel"))
                          ? params.value(QStringLiteral("midi_channel")).toInt()
                          : channelSpin_->value());

    if (params.contains(QStringLiteral("string_gain"))) {
        const QVariantList gains = params.value(QStringLiteral("string_gain")).toList();
        for (int i = 0; i < gainSpins_.size() && i < gains.size(); ++i) {
            gainSpins_[i]->setValue(gains.at(i).toInt());
        }
    }
    if (params.contains(QStringLiteral("custom_tuning_slots"))) {
        customTuningSlots_.clear();
        const QVariantList flatSlots = params.value(QStringLiteral("custom_tuning_slots")).toList();
        for (int slot = 0; slot < 9; ++slot) {
            QVector<int> slotNotes;
            for (int i = 0; i < 6; ++i) {
                const int index = slot * 6 + i;
                if (index < flatSlots.size()) {
                    slotNotes.append(std::clamp(flatSlots.at(index).toInt(), 0, 127));
                }
            }
            customTuningSlots_.append(slotNotes);
        }
        ensureCustomTuningSlots();
    }
    if (params.contains(QStringLiteral("custom_tuning"))) {
        const QVariantList notes = params.value(QStringLiteral("custom_tuning")).toList();
        if (notes.size() >= 6) {
            for (int i = 0; i < 6; ++i) {
                tuningNotes_[i] = std::clamp(notes.at(i).toInt(), 0, 127);
                tuningSpins_[i]->setValue(tuningNotes_.at(i));
            }
            tuningShift_ = 0;
            tuningShiftSpin_->setValue(0);
        }
    }
    updateTuningLabels();
    applying_ = false;
    exportTuningState();
    const int reportedPreset = params.contains(QStringLiteral("preset"))
                                   ? params.value(QStringLiteral("preset")).toInt()
                                   : 0;
    const int currentPreset = (reportedPreset >= 1 && reportedPreset <= 99)
                                  ? reportedPreset
                                  : requestedPreset;
    updatePresetFromParams(currentPreset, params);

    setStatus(QStringLiteral("Connected: %1 [%2]").arg(state.deviceName, state.backend));
}

void MainWindow::onWriteResult(const QString &key, bool ok, const QString &error) {
    if (!ok) {
        setStatus(QStringLiteral("Write error (%1): %2").arg(key, error), true);
        refresh();
    }
}

void MainWindow::onGainResult(int sub, bool ok, const QString &error) {
    if (!ok) {
        setStatus(QStringLiteral("Gain write error (%1): %2").arg(sub).arg(error), true);
    }
}

void MainWindow::onTuningResult(bool ok, const QString &error) {
    if (!ok) {
        setStatus(QStringLiteral("Tuning write error: %1").arg(error), true);
    }
}

void MainWindow::onPresetSelected(bool ok, const QString &error) {
    if (!ok) {
        setStatus(QStringLiteral("Preset error: %1").arg(error), true);
        return;
    }
    refresh();
}

void MainWindow::onPresetInfoReady(const PresetInfo &info) {
    if (info.number < 1 || info.number > 99) return;
    if (presetInfos_.size() < 100) presetInfos_.resize(100);
    presetInfos_[info.number] = info;
    updatePresetListItem(info.number);
}

void MainWindow::onPresetDumpProgress(int current, int total) {
    if (!dumpingPresets_) return;
    if (ui->presetSidebarHead) {
        ui->presetSidebarHead->setText(QStringLiteral("Presets — %1/%2").arg(current).arg(total));
    }
    setStatus(QStringLiteral("Reading all presets: %1/%2…").arg(current).arg(total));
}

void MainWindow::onPresetDumpFinished(bool ok, const QString &error, int readCount) {
    dumpingPresets_ = false;
    if (ui->presetSidebarHead) ui->presetSidebarHead->setText(QStringLiteral("Presets (99)"));
    ui->presetDumpButton->setEnabled(true);
    ui->presetDumpButton->setText(QStringLiteral("Get All Presets…"));
    ui->presetList->setEnabled(true);
    ui->getPresetButton->setEnabled(true);
    ui->refreshButton->setEnabled(true);
    if (!ok) {
        setStatus(QStringLiteral("Get all presets failed: %1").arg(error), true);
        QMessageBox::warning(this, QStringLiteral("Get All Presets"),
                             QStringLiteral("Get all presets failed:\n%1\n\nRead %2 of 99 presets. No file was saved.")
                                 .arg(error)
                                 .arg(readCount));
        refresh();
        return;
    }
    QString saveError;
    if (!savePresetDump(presetDumpPath_, saveError)) {
        setStatus(QStringLiteral("Preset backup error: %1").arg(saveError), true);
        QMessageBox::warning(this, QStringLiteral("Get All Presets"),
                             QStringLiteral("Cannot save backup file:\n%1").arg(saveError));
        return;
    }
    const QString nativePath = QDir::toNativeSeparators(presetDumpPath_);
    if (ui->presetSidebarHead) {
        ui->presetSidebarHead->setToolTip(
            QStringLiteral("Cached presets: %1\nPress \"Get All Presets…\" to refresh from the guitar.")
                .arg(nativePath));
    }
    setStatus(QStringLiteral("Got all 99 presets; saved to %1").arg(nativePath));
}

void MainWindow::onSaved(bool ok, const QString &error) {
    if (ok) setStatus(QStringLiteral("Preset saved to guitar"));
    else setStatus(QStringLiteral("Save error: %1").arg(error), true);
}

void MainWindow::onInfoReady(const QString &info) {
    QMessageBox::information(this, QStringLiteral("MIDI Config"), info);
}

QVariantMap MainWindow::currentUiSnapshot() const {
    QVariantMap snapshot;
    for (auto it = spins_.cbegin(); it != spins_.cend(); ++it) {
        snapshot.insert(it.key(), it.value()->value());
    }
    for (auto it = checks_.cbegin(); it != checks_.cend(); ++it) {
        snapshot.insert(it.key(), it.value()->isChecked());
    }
    for (auto it = radios_.cbegin(); it != radios_.cend(); ++it) {
        snapshot.insert(it.key(), it.value()->isChecked());
    }
    snapshot.insert(QStringLiteral("preset"), presetSpin_->value());
    QVariantList gains;
    for (SpinBox *spin : gainSpins_) gains.append(spin->value());
    snapshot.insert(QStringLiteral("string_gain"), gains);
    QVariantList notes;
    for (SpinBox *spin : tuningSpins_) notes.append(spin->value());
    snapshot.insert(QStringLiteral("custom_tuning"), notes);
    return snapshot;
}

void MainWindow::saveStateFile() {
    if (!deviceReady_) {
        QMessageBox::warning(this, QStringLiteral("Save State (1 preset)"),
                             QStringLiteral("No device state has been read yet. Press Refresh and try again."));
        return;
    }
    const int preset = presetSpin_->value();

    QMessageBox scope(this);
    scope.setWindowTitle(QStringLiteral("Save State — Current Preset Only"));
    scope.setIcon(QMessageBox::Information);
    scope.setText(QStringLiteral("Save state of the currently loaded preset %1?").arg(preset));
    scope.setInformativeText(QStringLiteral(
        "This saves only ONE preset (%1 of 99) — the parameters shown in this panel.\n"
        "It is NOT a full device backup: the other 98 presets are not included.")
        .arg(preset));
    auto *choose = scope.addButton(QStringLiteral("Choose File…"), QMessageBox::AcceptRole);
    auto *cancel = scope.addButton(QStringLiteral("Cancel"), QMessageBox::RejectRole);
    scope.setDefaultButton(choose);
    scope.setEscapeButton(cancel);
    scope.exec();
    if (scope.clickedButton() != choose) return;

    const QString defaultDir = QStandardPaths::writableLocation(QStandardPaths::DocumentsLocation);
    const QString defaultPath = QDir(defaultDir).filePath(
        QStringLiteral("nobody-rocks-guitar-zero-preset-%1-state.json").arg(preset));
    const QString path = QFileDialog::getSaveFileName(
        this, QStringLiteral("Save Current Preset State (1 of 99)"), defaultPath,
        QStringLiteral("JSON files (*.json)"));
    if (path.isEmpty()) return;

    QJsonObject root;
    root.insert(QStringLiteral("format"), QStringLiteral("nobody-rocks-guitar-zero-preset-state"));
    root.insert(QStringLiteral("version"), 1);
    root.insert(QStringLiteral("scope"), QStringLiteral("single-preset"));
    root.insert(QStringLiteral("scope_note"),
                QStringLiteral("Contains only one preset (1 of 99), not a full device backup."));
    root.insert(QStringLiteral("preset"), preset);
    root.insert(QStringLiteral("saved_at"), QDateTime::currentDateTimeUtc().toString(Qt::ISODate));
    root.insert(QStringLiteral("parameters"), QJsonObject::fromVariantMap(currentUiSnapshot()));

    QSaveFile file(path);
    if (!file.open(QIODevice::WriteOnly)) {
        QMessageBox::warning(this, QStringLiteral("Save State (1 preset)"),
                             QStringLiteral("Cannot open file for writing:\n%1").arg(path));
        return;
    }
    file.write(QJsonDocument(root).toJson(QJsonDocument::Indented));
    if (!file.commit()) {
        QMessageBox::warning(this, QStringLiteral("Save State (1 preset)"),
                             QStringLiteral("Cannot save state file:\n%1").arg(path));
        return;
    }
    setStatus(QStringLiteral("Saved state for preset %1 (1 of 99) to %2")
                  .arg(preset)
                  .arg(QDir::toNativeSeparators(path)));
}

void MainWindow::loadStateFile() {
    if (!deviceReady_) {
        QMessageBox::warning(this, QStringLiteral("Load State (1 preset)"),
                             QStringLiteral("No device state has been read yet. Press Refresh and try again."));
        return;
    }
    const QString defaultDir = QStandardPaths::writableLocation(QStandardPaths::DocumentsLocation);
    const QString path = QFileDialog::getOpenFileName(
        this, QStringLiteral("Load Preset State (1 of 99)"), defaultDir,
        QStringLiteral("JSON files (*.json)"));
    if (path.isEmpty()) return;

    QFile file(path);
    if (!file.open(QIODevice::ReadOnly)) {
        QMessageBox::warning(this, QStringLiteral("Load State (1 preset)"),
                             QStringLiteral("Cannot open file:\n%1").arg(path));
        return;
    }
    QJsonParseError parseError {};
    const QJsonDocument doc = QJsonDocument::fromJson(file.readAll(), &parseError);
    if (parseError.error != QJsonParseError::NoError || !doc.isObject()) {
        QMessageBox::warning(this, QStringLiteral("Load State (1 preset)"),
                             QStringLiteral("The file is not a valid JSON state file."));
        return;
    }
    const QJsonObject root = doc.object();
    const int filePreset = root.value(QStringLiteral("preset")).toInt(-1);
    if (root.value(QStringLiteral("format")).toString() !=
            QLatin1String("nobody-rocks-guitar-zero-preset-state") ||
        root.value(QStringLiteral("version")).toInt() != 1 ||
        !root.value(QStringLiteral("parameters")).isObject() ||
        filePreset < 1 || filePreset > 99) {
        QMessageBox::warning(this, QStringLiteral("Load State (1 preset)"),
                             QStringLiteral("Unsupported or incomplete state file. No changes were made."));
        return;
    }

    const int currentPreset = presetSpin_->value();
    if (filePreset != currentPreset) {
        QMessageBox::warning(
            this, QStringLiteral("Load State (1 preset)"),
            QStringLiteral("This state file belongs to preset %1, but preset %2 is currently loaded.\n\n"
                           "Load State restores only ONE preset at a time and never switches presets. "
                           "Select preset %1 with Get Preset first. Nothing was written.")
                .arg(filePreset)
                .arg(currentPreset));
        return;
    }

    QMessageBox confirm(this);
    confirm.setWindowTitle(QStringLiteral("Load State — Current Preset Only"));
    confirm.setIcon(QMessageBox::Question);
    confirm.setText(QStringLiteral("Load the saved state into preset %1?").arg(currentPreset));
    confirm.setInformativeText(QStringLiteral(
        "This file contains ONE preset (%1 of 99), not a full device backup. "
        "Only the currently loaded preset %1 will be overwritten; the other 98 presets are not changed.\n\n"
        "Parameter writes are sent to the device working copy. "
        "Use Save Preset afterwards to save this preset.").arg(currentPreset));
    auto *load = confirm.addButton(QStringLiteral("Load State"), QMessageBox::AcceptRole);
    auto *cancel = confirm.addButton(QStringLiteral("Cancel"), QMessageBox::RejectRole);
    confirm.setDefaultButton(cancel);
    confirm.setEscapeButton(cancel);
    confirm.exec();
    if (confirm.clickedButton() != load) return;

    const QVariantMap params = root.value(QStringLiteral("parameters")).toObject().toVariantMap();
    setStatus(QStringLiteral("Loading saved state for preset %1 (1 of 99)…").arg(currentPreset));
    QMetaObject::invokeMethod(device_, "applyParameters", Qt::QueuedConnection,
                              Q_ARG(QVariantMap, params));
}

void MainWindow::confirmResetCurrent() {
    const int preset = presetSpin_->value();
    QMessageBox box(this);
    box.setWindowTitle(QStringLiteral("Reset Current Preset?"));
    box.setIcon(QMessageBox::Warning);
    box.setText(QStringLiteral("Reset the currently loaded preset %1 to factory defaults?").arg(preset));
    box.setInformativeText(QStringLiteral(
        "Only preset %1 (1 of 99) is reset; the other 98 presets are not changed.\n"
        "The original panel describes this as returning performance parameters to factory settings. "
        "This cannot be undone from this application.\n\n"
        "Verified on the emulator; use on real hardware at your own risk.").arg(preset));
    auto *reset = box.addButton(QStringLiteral("Reset Preset"), QMessageBox::DestructiveRole);
    auto *cancel = box.addButton(QStringLiteral("Cancel"), QMessageBox::RejectRole);
    box.setDefaultButton(cancel);
    box.setEscapeButton(cancel);
    box.exec();
    if (box.clickedButton() != reset) return;
    setStatus(QStringLiteral("Resetting preset %1 (1 of 99)…").arg(preset));
    QMetaObject::invokeMethod(device_, "resetCurrentPreset", Qt::QueuedConnection);
}

void MainWindow::confirmResetAll() {
    QMessageBox box(this);
    box.setWindowTitle(QStringLiteral("Reset All Presets?"));
    box.setIcon(QMessageBox::Warning);
    box.setText(QStringLiteral("Reset ALL 99 presets to factory settings?"));
    box.setInformativeText(QStringLiteral(
        "This affects every preset on the device, not just the current one, and it cannot be undone "
        "from this application.\n\n"
        "Verified on the emulator; use on real hardware at your own risk."));
    auto *reset = box.addButton(QStringLiteral("Reset All Presets"), QMessageBox::DestructiveRole);
    auto *cancel = box.addButton(QStringLiteral("Cancel"), QMessageBox::RejectRole);
    box.setDefaultButton(cancel);
    box.setEscapeButton(cancel);
    box.exec();
    if (box.clickedButton() != reset) return;
    setStatus(QStringLiteral("Resetting all 99 presets…"));
    QMetaObject::invokeMethod(device_, "resetAllPresets", Qt::QueuedConnection);
}

void MainWindow::onResetFinished(bool allPresets, bool ok, const QString &error) {
    if (!ok) {
        setStatus(QStringLiteral("Reset error: %1").arg(error), true);
        return;
    }
    setStatus(allPresets ? QStringLiteral("All 99 presets reset to factory settings")
                         : QStringLiteral("Current preset reset to factory defaults (1 of 99)"));
    QTimer::singleShot(150, this, &MainWindow::refresh);
}

void MainWindow::onParametersApplied(bool ok, const QString &error, int appliedCount) {
    if (!ok) {
        setStatus(QStringLiteral("Load State error: %1").arg(error), true);
        refresh();
        return;
    }
    setStatus(QStringLiteral("Loaded state: %1 parameter writes (preset %2, 1 of 99)")
                  .arg(appliedCount)
                  .arg(presetSpin_->value()));
    QTimer::singleShot(100, this, &MainWindow::refresh);
}

void MainWindow::confirmSave() {
    QMessageBox box(this);
    box.setWindowTitle(QStringLiteral("Save preset?"));
    box.setText(QStringLiteral("This saves the selected preset to the guitar's flash memory and overwrites it. Consider Save State to save this single preset to a file (not a full backup)."));
    box.setIcon(QMessageBox::Question);
    auto *save = box.addButton(QStringLiteral("Save"), QMessageBox::AcceptRole);
    box.addButton(QStringLiteral("Cancel"), QMessageBox::RejectRole);
    box.exec();
    if (box.clickedButton() != save) return;
    setStatus(QStringLiteral("Saving preset to guitar…"));
    QMetaObject::invokeMethod(device_, "savePreset", Qt::QueuedConnection);
}

void MainWindow::confirmQuit() {
    QMessageBox box(this);
    box.setWindowTitle(QStringLiteral("Quit Nobody Rocks Guitar Zero?"));
    box.setText(QStringLiteral("Unsaved preset changes will be lost. The device stays connected."));
    box.setIcon(QMessageBox::Question);
    auto *quit = box.addButton(QStringLiteral("Quit"), QMessageBox::AcceptRole);
    box.addButton(QStringLiteral("Cancel"), QMessageBox::RejectRole);
    box.exec();
    if (box.clickedButton() == quit) close();
}
