#include "widgets.h"

#include <QLabel>
#include <QVBoxLayout>

SpinBox::SpinBox(QWidget *parent) : QSpinBox(parent) {
    setAlignment(Qt::AlignCenter);
    setButtonSymbols(QAbstractSpinBox::UpDownArrows);
    setAccelerated(false);
    setKeyboardTracking(false);
}

void SpinBox::setWrappingEnabled(bool wrap) {
    wrap_ = wrap;
    setWrapping(wrap);
}

void SpinBox::stepBy(int steps) {
    if (!wrap_) {
        QSpinBox::stepBy(steps);
        return;
    }
    const int span = maximum() - minimum() + 1;
    if (span <= 0) {
        QSpinBox::stepBy(steps);
        return;
    }
    int next = value() + steps;
    while (next < minimum()) next += span;
    while (next > maximum()) next -= span;
    setValue(next);
}

SpinBox *makeSpin(int min, int max, int value, bool wrap, QWidget *parent) {
    auto *spin = new SpinBox(parent);
    spin->setRange(min, max);
    spin->setValue(value);
    spin->setWrappingEnabled(wrap);
    return spin;
}

Card::Card(const QString &title, QWidget *parent) : QFrame(parent) {
    setObjectName("card");
    setFrameShape(QFrame::NoFrame);
    auto *root = new QVBoxLayout(this);
    root->setContentsMargins(10, 8, 10, 8);
    root->setSpacing(5);
    if (!title.isEmpty()) {
        auto *label = new QLabel(title, this);
        label->setObjectName("cardTitle");
        label->setSizePolicy(QSizePolicy::Preferred, QSizePolicy::Fixed);
        root->addWidget(label, 0, Qt::AlignTop);
    }
    body_ = new QVBoxLayout();
    body_->setContentsMargins(0, 0, 0, 0);
    body_->setSpacing(4);
    root->addLayout(body_);
    root->addStretch();
}
