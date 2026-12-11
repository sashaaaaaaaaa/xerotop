#include "slider_row.h"

#include <QHBoxLayout>
#include <QLabel>
#include <QSignalBlocker>
#include <QSlider>
#include <algorithm>
#include <cmath>

namespace xerotop {

SliderRow::SliderRow(double minimum, double maximum, double step, int decimals, QWidget *parent)
    : QWidget(parent),
      m_slider(new QSlider(Qt::Horizontal, this)),
      m_readout(new QLabel(this)),
      m_minimum(minimum),
      m_step(step > 0.0 ? step : 1.0),
      m_decimals(decimals) {
    const int ticks = static_cast<int>(std::lround((maximum - minimum) / m_step));
    m_slider->setRange(0, ticks > 0 ? ticks : 1);
    m_slider->setSingleStep(1);
    m_slider->setPageStep(std::max(1, ticks / 10));

    m_readout->setMinimumWidth(48);
    m_readout->setAlignment(Qt::AlignRight | Qt::AlignVCenter);
    m_readout->setTextInteractionFlags(Qt::TextSelectableByMouse);

    auto *layout = new QHBoxLayout(this);
    layout->setContentsMargins(0, 0, 0, 0);
    layout->addWidget(m_slider, 1);
    layout->addWidget(m_readout);

    connect(m_slider, &QSlider::valueChanged, this, [this](int) {
        updateReadout();
        emit valueChanged(value());
    });
    updateReadout();
}

int SliderRow::toSlider(double value) const {
    return static_cast<int>(std::lround((value - m_minimum) / m_step));
}

double SliderRow::fromSlider(int value) const {
    return m_minimum + value * m_step;
}

double SliderRow::value() const {
    return fromSlider(m_slider->value());
}

void SliderRow::setValue(double value) {
    const QSignalBlocker blocker(m_slider);
    m_slider->setValue(toSlider(value));
    updateReadout();
}

void SliderRow::updateReadout() {
    m_readout->setText(QString::number(value(), 'f', m_decimals));
}

} // namespace xerotop
