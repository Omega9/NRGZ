#include "mainwindow.h"

#include "ui_mainwindow.h"
#include "widgets.h"

#include <QCheckBox>
#include <QCoreApplication>
#include <QCloseEvent>
#include <QDateTime>
#include <QDir>
#include <QFile>
#include <QFileDialog>
#include <QJsonDocument>
#include <QJsonObject>
#include <QJsonParseError>
#include <QLabel>
#include <QMessageBox>
#include <QMetaObject>
#include <QPushButton>
#include <QRadioButton>
#include <QSaveFile>
#include <QSignalBlocker>
#include <QSpinBox>
#include <QStandardPaths>
#include <QThread>
#include <QTimer>

#include <algorithm>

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

    presetSpin_->setWrappingEnabled(true);
    ui->trackSpin->setWrappingEnabled(true);
    channelSpin_->setWrappingEnabled(true);

    gainSpins_ = {ui->gainSpin0, ui->gainSpin1, ui->gainSpin2,
                  ui->gainSpin3, ui->gainSpin4, ui->gainSpin5};
    tuningSpins_ = {ui->tuningSpin0, ui->tuningSpin1, ui->tuningSpin2,
                    ui->tuningSpin3, ui->tuningSpin4, ui->tuningSpin5};
    tuningLabels_ = {ui->tuningNote0, ui->tuningNote1, ui->tuningNote2,
                     ui->tuningNote3, ui->tuningNote4, ui->tuningNote5};
    tuningNotes_.clear();
    for (SpinBox *spin : tuningSpins_) tuningNotes_.append(spin->value());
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

    connect(ui->velocityTableGuitarSpin, qOverload<int>(&QSpinBox::valueChanged), this,
            [this](int value) { updateVelocityCaption(QStringLiteral("velocity_table_guitar"), value); });
    connect(ui->velocityTableSynthSpin, qOverload<int>(&QSpinBox::valueChanged), this,
            [this](int value) { updateVelocityCaption(QStringLiteral("velocity_table_synth"), value); });
    connect(ui->velocityTableMidiSpin, qOverload<int>(&QSpinBox::valueChanged), this,
            [this](int value) { updateVelocityCaption(QStringLiteral("velocity_table_midi"), value); });

    connect(ui->getPresetButton, &QPushButton::clicked, this, [this]() {
        const int number = presetSpin_->value();
        setStatus(QStringLiteral("Selecting preset %1…").arg(number));
        QMetaObject::invokeMethod(device_, "selectPreset", Qt::QueuedConnection, Q_ARG(int, number));
    });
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

void MainWindow::writeScalar(const QString &key, const QVariant &value) {
    QMetaObject::invokeMethod(device_, "writeScalar", Qt::QueuedConnection,
                              Q_ARG(QString, key), Q_ARG(QVariant, value));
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

void MainWindow::sendTuning() {
    QVariantList notes;
    for (int note : tuningNotes_) notes.append(note);
    QMetaObject::invokeMethod(device_, "writeCustomTuning", Qt::QueuedConnection,
                              Q_ARG(QVariantList, notes));
}

void MainWindow::onTuningNoteChanged(int index, int value) {
    if (applying_) return;
    if (index < 0 || index >= tuningNotes_.size()) return;
    tuningNotes_[index] = value;
    updateTuningLabels();
    sendTuning();
}

void MainWindow::onTuningShiftChanged(int nextShift) {
    if (applying_) return;
    const int delta = nextShift - tuningShift_;
    tuningShift_ = nextShift;
    for (int i = 0; i < tuningSpins_.size(); ++i) {
        tuningNotes_[i] = std::clamp(tuningNotes_.at(i) + delta, 0, 127);
        QSignalBlocker blocker(tuningSpins_[i]);
        tuningSpins_[i]->setValue(tuningNotes_.at(i));
    }
    updateTuningLabels();
    sendTuning();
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
    applying_ = true;

    if (params.contains(QStringLiteral("preset"))) {
        presetSpin_->setValue(params.value(QStringLiteral("preset")).toInt());
    }
    if (params.contains(QStringLiteral("slide_range"))) {
        slideRangeSpin_->setValue(params.value(QStringLiteral("slide_range")).toInt());
        whammySpin_->setMaximum(std::max(2, slideRangeSpin_->value()));
    }
    for (auto it = spins_.cbegin(); it != spins_.cend(); ++it) {
        if (it.key() == QLatin1String("slide_range") || it.key() == QLatin1String("whammy")) continue;
        if (params.contains(it.key())) it.value()->setValue(params.value(it.key()).toInt());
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

void MainWindow::onSaved(bool ok, const QString &error) {
    if (ok) setStatus(QStringLiteral("Preset applied"));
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
    box.setText(QStringLiteral("This overwrites the selected preset in RAM. Consider Save State to save this single preset to a file (not a full backup)."));
    box.setIcon(QMessageBox::Question);
    auto *save = box.addButton(QStringLiteral("Save"), QMessageBox::AcceptRole);
    box.addButton(QStringLiteral("Cancel"), QMessageBox::RejectRole);
    box.exec();
    if (box.clickedButton() != save) return;
    setStatus(QStringLiteral("Saving preset…"));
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
