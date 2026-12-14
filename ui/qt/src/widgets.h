#pragma once

#include <QFrame>
#include <QSpinBox>

class QVBoxLayout;

class SpinBox : public QSpinBox {
    Q_OBJECT

public:
    explicit SpinBox(QWidget *parent = nullptr);
    void setWrappingEnabled(bool wrap);

protected:
    void stepBy(int steps) override;

private:
    bool wrap_ = false;
};

SpinBox *makeSpin(int min, int max, int value, bool wrap = false, QWidget *parent = nullptr);

class Card : public QFrame {
    Q_OBJECT

public:
    explicit Card(const QString &title, QWidget *parent = nullptr);
    QVBoxLayout *body() const { return body_; }

private:
    QVBoxLayout *body_ = nullptr;
};
