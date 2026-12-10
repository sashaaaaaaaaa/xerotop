#pragma once

#include <QAbstractButton>
#include <QColor>
#include <QString>
#include <QWidget>
#include <vector>

#include "page.h"

class QComboBox;
class QGridLayout;
class QLabel;
class QLineEdit;
class QPushButton;
class QSpinBox;

namespace xerotop {

class SliderRow;

/// A colour swatch that is painted itself instead of being styled. Kvantum and
/// Breeze re-style button backgrounds, which would make a styled button lie
/// about the colour it represents; drawing the fill in `paintEvent` cannot.
class ColorSwatch : public QAbstractButton {
    Q_OBJECT
public:
    explicit ColorSwatch(const QColor &color, QWidget *parent = nullptr);

    QColor color() const { return m_color; }
    void setColor(const QColor &color);

signals:
    void picked(const QColor &color);

protected:
    void paintEvent(QPaintEvent *event) override;
    QSize sizeHint() const override;

private:
    QColor m_color;
};

/// Fonts, palette, graph background and theme selection. Palette edits change
/// the active theme document; a theme pick resolves a file through Rust and
/// merges the panel-colour bundle it carries into the config.
class ThemePage : public PrefsPage {
    Q_OBJECT
public:
    explicit ThemePage(PrefsWindow *window, QWidget *parent = nullptr);

    void reload() override;

private:
    void refreshNames();
    void chooseFont();
    void saveTheme(bool withPanels);

    QComboBox *m_selector = nullptr;
    QLabel *m_font = nullptr;
    QPushButton *m_fontButton = nullptr;
    QSpinBox *m_small = nullptr;
    QSpinBox *m_normal = nullptr;
    QSpinBox *m_large = nullptr;
    QGridLayout *m_grid = nullptr;
    std::vector<ColorSwatch *> m_swatches;
    SliderRow *m_graphOpacity = nullptr;
    QLineEdit *m_name = nullptr;
};

} // namespace xerotop
