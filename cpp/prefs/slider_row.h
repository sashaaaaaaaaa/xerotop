#pragma once

#include <QString>
#include <QWidget>

class QLabel;
class QSlider;

namespace xerotop {

/// A slider with a live numeric readout, used for the float-valued bar knobs.
class SliderRow : public QWidget {
    Q_OBJECT
public:
    SliderRow(double minimum, double maximum, double step, int decimals,
              QWidget *parent = nullptr);

    double value() const;
    void setValue(double value);

signals:
    void valueChanged(double value);

private:
    int toSlider(double value) const;
    double fromSlider(int value) const;
    void updateReadout();

    QSlider *m_slider;
    QLabel *m_readout;
    double m_minimum;
    double m_step;
    int m_decimals;
};

} // namespace xerotop
