#pragma once

#include <QString>
#include <QWidget>

#include "xerotop-prefs-core/src/lib.rs.h"

class QLabel;
class QSlider;

namespace xerotop {

/// `rust::String` -> `QString` without a lossy copy through `std::string` twice.
inline QString qs(const rust::String &s) {
    return QString::fromUtf8(s.data(), static_cast<qsizetype>(s.size()));
}

inline QString qs(const rust::Str &s) {
    return QString::fromUtf8(s.data(), static_cast<qsizetype>(s.size()));
}

/// A slider with a live numeric readout, used for the float-valued bar knobs.
/// (A plain QSlider has no value label; a QDoubleSpinBox would not read as a
/// slider. Keeping both in one widget matches the GTK prefs' Scale.)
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
