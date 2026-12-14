#pragma once

#include <QObject>
#include <QVariantList>
#include <QVariantMap>
#include <memory>

struct DeviceState {
    bool ok = false;
    QString error;
    QString deviceName;
    QString devicePath;
    QString backend;
    QVariantMap params;
};

Q_DECLARE_METATYPE(DeviceState)

class YrgDevice : public QObject {
    Q_OBJECT

public:
    explicit YrgDevice(const QString &preferredPort = QString(), QObject *parent = nullptr);
    ~YrgDevice() override;

public slots:
    void refresh();
    void writeScalar(const QString &key, const QVariant &value);
    void writeStringGain(int sub, int value);
    void writeCustomTuning(const QVariantList &notes);
    void selectPreset(int number);
    void savePreset();
    void resetCurrentPreset();
    void resetAllPresets();
    void applyParameters(const QVariantMap &params);
    void requestInfo();
    void shutdown();

signals:
    void stateReady(const DeviceState &state);
    void writeResult(const QString &key, bool ok, const QString &error);
    void gainResult(int sub, bool ok, const QString &error);
    void tuningResult(bool ok, const QString &error);
    void presetSelected(bool ok, const QString &error);
    void saved(bool ok, const QString &error);
    void resetFinished(bool allPresets, bool ok, const QString &error);
    void parametersApplied(bool ok, const QString &error, int appliedCount);
    void infoReady(const QString &info);

private:
    struct Impl;
    std::unique_ptr<Impl> d;
};
