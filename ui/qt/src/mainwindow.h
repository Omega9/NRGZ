#pragma once

#include <QHash>
#include <QMainWindow>
#include <QVector>
#include <QVariantList>

#include "device.h"
#include "tuninglibrary.h"

class QCheckBox;
class QLabel;
class QPushButton;
class QRadioButton;
class QThread;
class SpinBox;

namespace Ui {
class MainWindow;
}

class MainWindow : public QMainWindow {
    Q_OBJECT

public:
    explicit MainWindow(const QString &preferredPort = QString(), QWidget *parent = nullptr);
    ~MainWindow() override;

protected:
    void closeEvent(QCloseEvent *event) override;

private slots:
    void applyState(const DeviceState &state);
    void onWriteResult(const QString &key, bool ok, const QString &error);
    void onGainResult(int sub, bool ok, const QString &error);
    void onTuningResult(bool ok, const QString &error);
    void onPresetSelected(bool ok, const QString &error);
    void onPresetInfoReady(const PresetInfo &info);
    void onPresetDumpProgress(int current, int total);
    void onPresetDumpFinished(bool ok, const QString &error, int readCount);
    void onSaved(bool ok, const QString &error);
    void onResetFinished(bool allPresets, bool ok, const QString &error);
    void onParametersApplied(bool ok, const QString &error, int appliedCount);
    void onInfoReady(const QString &info);
    void onTuningNoteChanged(int index, int value);
    void onTuningShiftChanged(int nextShift);

private:
    void initializeUi();
    void connectDevice();

    void bindSpin(const QString &key, SpinBox *spin);
    void bindCheck(const QString &key, QCheckBox *check);
    void bindRadio(const QString &key, QRadioButton *radio);
    void populateOpenTuningList();
    void syncOpenTuningCombo(int number);
    void reloadTuningLibrary(bool interactive = false);
    void refreshTuningLibraryCombo(const QString &selectName = QString());
    void initPresetList();
    void loadPreset(int number);
    void updatePresetFromParams(int fallbackNumber, const QVariantMap &params);
    void updatePresetListItem(int number);
    QString presetTuningTitle(const PresetInfo &info) const;
    QString presetTuningNotes(const PresetInfo &info) const;
    QString presetRowText(const PresetInfo &info) const;
    QString presetTooltip(const PresetInfo &info) const;
    QString presetCachePath() const;
    bool loadPresetCache();
    void downloadAllPresets();
    bool savePresetDump(const QString &path, QString &error) const;
    void applySelectedTuning();
    void readGtdbLink();
    bool chooseGtdbStrings(const GtdbLinkParse &parsed, QVector<int> &selectedPitchClasses,
                           QString &selectionLabel);
    void applyGtdbNotes(const QVector<int> &notes, const QString &statusText,
                        const QString &suggestedName);
    void saveCurrentTuning();
    void normalizeTuningLibraryFile();
    void writeScalar(const QString &key, const QVariant &value);
    void refresh();
    void setStatus(const QString &text, bool error = false);
    void updateChannelList(int channel);
    void updateTuningLabels();
    void updateTuningRangeHints();
    void updateVelocityCaption(const QString &key, int value);
    void updateWhammyLimit();
    void sendTuning(int slot);
    void exportTuningState();
    void ensureCustomTuningSlots();
    int customSlotForValue(int value) const;
    int chooseCustomSlotForNotes(const QVector<int> &notes, int fallbackSlot) const;
    void selectCustomTuningSlot(int slot, bool sendNotes);
    void updateCurrentPresetTuningCache();
    void ensureOpenTuningEnabled();
    void confirmSave();
    void confirmQuit();
    void confirmResetCurrent();
    void confirmResetAll();
    void saveStateFile();
    void loadStateFile();
    QVariantMap currentUiSnapshot() const;

    Ui::MainWindow *ui = nullptr;
    QThread *deviceThread_ = nullptr;
    YrgDevice *device_ = nullptr;

    QHash<QString, SpinBox *> spins_;
    QHash<QString, QCheckBox *> checks_;
    QHash<QString, QRadioButton *> radios_;
    QHash<QString, QLabel *> velocityCaptions_;

    SpinBox *presetSpin_ = nullptr;
    SpinBox *channelSpin_ = nullptr;
    SpinBox *slideRangeSpin_ = nullptr;
    SpinBox *whammySpin_ = nullptr;
    SpinBox *tuningShiftSpin_ = nullptr;
    QVector<SpinBox *> gainSpins_;
    QVector<SpinBox *> tuningSpins_;
    QVector<QLabel *> tuningLabels_;

    QLabel *channelList_ = nullptr;
    QLabel *statusLabel_ = nullptr;

    QString preferredPort_;
    bool applying_ = false;
    bool refreshing_ = false;
    bool deviceReady_ = false;
    QVector<int> tuningNotes_;
    QVector<QVector<int>> customTuningSlots_;
    int tuningShift_ = 0;
    QVector<TuningLibraryEntry> tuningLibraryEntries_;
    QHash<QString, QVector<int>> tuningConflictChoices_;
    QStringList tuningLibraryWarnings_;
    QString gtdbSuggestedName_;

    QVector<PresetInfo> presetInfos_;
    int activePreset_ = 1;
    bool dumpingPresets_ = false;
    QString presetDumpPath_;
    int presetDumpRestore_ = 1;
};
