#pragma once

#include <QAbstractButton>
#include <QColor>
#include <QString>
#include <QWidget>

class QComboBox;
class QLineEdit;

namespace xerotop {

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

/// The header-button glyph chooser: "none", the curated Nerd Font glyphs, and
/// a "custom" entry for anything else. Labels show the glyph plus its name; the
/// combo carries the Nerd Font itself so the glyph renders even when the UI
/// font does not have it.
class HeaderGlyphPicker : public QWidget {
    Q_OBJECT
public:
    explicit HeaderGlyphPicker(const QString &fontFamily = QStringLiteral("FiraCode Nerd Font Mono"),
                               QWidget *parent = nullptr);

    /// The glyph that would be stored (empty for "none"/custom left blank).
    QString glyph() const;
    void setGlyph(const QString &glyph);

signals:
    void glyphChanged(const QString &glyph);

private:
    QComboBox *m_combo = nullptr;
    QLineEdit *m_custom = nullptr;
    QString m_fontFamily;
};

} // namespace xerotop
