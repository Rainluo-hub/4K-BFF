#include "Theme.h"

#include <QApplication>
#include <QFontDatabase>
#include <QLinearGradient>
#include <QPainterPath>
#include <QStyleFactory>

namespace rf {
namespace theme {

const QColor Background(0x07, 0x0B, 0x12);
const QColor BackgroundDeep(0x04, 0x07, 0x0C);
const QColor Surface(0x0D, 0x16, 0x25);
const QColor SurfaceRaised(0x12, 0x1E, 0x31);
const QColor Border(0x21, 0x31, 0x4A);
const QColor BorderSoft(0x17, 0x24, 0x38);
const QColor Text(0xE8, 0xEF, 0xF9);
const QColor TextMuted(0x8C, 0xA0, 0xBD);
const QColor Cyan(0x22, 0xD3, 0xEE);
const QColor Pink(0xF4, 0x72, 0xB6);
const QColor Amber(0xFB, 0xBF, 0x24);
const QColor Lime(0xA3, 0xE6, 0x35);
const QColor Red(0xFB, 0x71, 0x85);

QFont uiFont(int pixelSize, int weight)
{
    QFont font(QStringLiteral("Microsoft YaHei UI"));
    if (!QFontDatabase().families().contains(font.family()))
        font = QFont(QStringLiteral("Segoe UI"));
    font.setPixelSize(pixelSize);
    font.setWeight(weight);
    font.setStyleStrategy(QFont::PreferAntialias);
    return font;
}

QFont displayFont(int pixelSize, int weight)
{
    QFont font = uiFont(pixelSize, weight);
    font.setLetterSpacing(QFont::AbsoluteSpacing, 0.6);
    return font;
}

QFont monoFont(int pixelSize, int weight)
{
    QFont font(QStringLiteral("Consolas"));
    if (!QFontDatabase().families().contains(font.family()))
        font = QFontDatabase::systemFont(QFontDatabase::FixedFont);
    font.setPixelSize(pixelSize);
    font.setWeight(weight);
    return font;
}

QColor laneColor(int lane)
{
    switch (lane) {
    case 0:
        return QColor(0x22, 0xD3, 0xEE);
    case 1:
        return QColor(0x60, 0xA5, 0xFA);
    case 2:
        return QColor(0xC0, 0x84, 0xFC);
    default:
        return QColor(0xF4, 0x72, 0xB6);
    }
}

QColor laneColorSoft(int lane)
{
    return withAlpha(laneColor(lane), 46);
}

QColor withAlpha(const QColor &color, int alpha)
{
    QColor copy = color;
    copy.setAlpha(qBound(0, alpha, 255));
    return copy;
}

void paintCard(QPainter &painter, const QRectF &rect, qreal radius, const QColor &fill,
               const QColor &border)
{
    painter.save();
    painter.setRenderHint(QPainter::Antialiasing, true);
    QPainterPath path;
    path.addRoundedRect(rect, radius, radius);
    painter.fillPath(path, fill);
    painter.setPen(QPen(border, 1.0));
    painter.drawPath(path);
    painter.restore();
}

void paintGlowLine(QPainter &painter, const QPointF &from, const QPointF &to, const QColor &color,
                   qreal width, int layers)
{
    painter.save();
    painter.setRenderHint(QPainter::Antialiasing, true);
    painter.setBrush(Qt::NoBrush);
    for (int i = layers; i >= 1; --i) {
        QColor glow = color;
        glow.setAlpha(38 + (layers - i) * 18);
        painter.setPen(QPen(glow, width + i * 2.4, Qt::SolidLine, Qt::RoundCap));
        painter.drawLine(from, to);
    }
    painter.setPen(QPen(color, width, Qt::SolidLine, Qt::RoundCap));
    painter.drawLine(from, to);
    painter.restore();
}

void paintDotGrid(QPainter &painter, const QRectF &rect, const QColor &color, int spacing)
{
    painter.save();
    painter.setPen(Qt::NoPen);
    painter.setBrush(color);
    const int startX = int(rect.left()) - int(rect.left()) % spacing;
    const int startY = int(rect.top()) - int(rect.top()) % spacing;
    for (int x = startX; x <= int(rect.right()); x += spacing) {
        for (int y = startY; y <= int(rect.bottom()); y += spacing) {
            if (!rect.contains(x, y))
                continue;
            painter.drawEllipse(QPointF(x, y), 1.0, 1.0);
        }
    }
    painter.restore();
}

QString styleSheet()
{
    return QStringLiteral(R"(
* {
    outline: none;
}
QWidget {
    color: #E8EFF9;
    font-family: "Microsoft YaHei UI", "Segoe UI";
    font-size: 13px;
}
QMainWindow, QDialog {
    background-color: #070B12;
}
QWidget#Page {
    background-color: #070B12;
}
QWidget#Card {
    background-color: #0D1625;
    border: 1px solid #21314A;
    border-radius: 14px;
}
QFrame#ProjectCard {
    background-color: #0D1625;
    border: 1px solid #21314A;
    border-radius: 12px;
}
QFrame#ProjectCard:hover {
    background-color: #101E32;
    border-color: #2C4768;
}
QLabel {
    background: transparent;
}
QLabel#h1 {
    font-size: 28px;
    font-weight: 700;
    color: #F4F8FF;
}
QLabel#h2 {
    font-size: 18px;
    font-weight: 700;
    color: #F4F8FF;
}
QLabel#h3 {
    font-size: 14px;
    font-weight: 600;
    color: #DCE7F7;
}
QLabel#muted {
    color: #8CA0BD;
}
QLabel#tiny {
    color: #7C90AC;
    font-size: 11px;
}
QLabel#value {
    color: #22D3EE;
    font-family: Consolas, "Microsoft YaHei UI";
    font-weight: 600;
}
QLabel#accent {
    color: #22D3EE;
    font-weight: 600;
}
QLabel#danger {
    color: #FB7185;
}
QLabel#pill {
    background-color: #122033;
    border: 1px solid #21314A;
    border-radius: 10px;
    padding: 3px 10px;
    color: #8CA0BD;
    font-size: 11px;
}
QPushButton {
    background-color: #122033;
    border: 1px solid #263852;
    border-radius: 8px;
    color: #DCE7F7;
    padding: 8px 16px;
    min-height: 18px;
    font-weight: 500;
}
QPushButton:hover {
    background-color: #172941;
    border-color: #3A5578;
    color: #FFFFFF;
}
QPushButton:pressed {
    background-color: #0C1725;
}
QPushButton:disabled {
    background-color: #0B1320;
    border-color: #172437;
    color: #556986;
}
QPushButton#primary {
    background-color: #22D3EE;
    border: 1px solid #22D3EE;
    color: #041018;
    font-weight: 700;
}
QPushButton#primary:hover {
    background-color: #67E8F9;
    border-color: #67E8F9;
}
QPushButton#primary:pressed {
    background-color: #0EA5B7;
}
QPushButton#secondary {
    background-color: #1B2740;
    border-color: #2B405F;
}
QPushButton#danger {
    background-color: #2A1220;
    border-color: #6D2846;
    color: #FDA4C7;
}
QPushButton#danger:hover {
    background-color: #3B172B;
    border-color: #F472B6;
    color: #FFFFFF;
}
QPushButton#ghost {
    background: transparent;
    border-color: #1D2C42;
    color: #8CA0BD;
}
QPushButton#ghost:hover {
    background-color: #101B2C;
    border-color: #31486A;
    color: #E8EFF9;
}
QPushButton#lane {
    padding: 7px 6px;
    border-radius: 6px;
}
QToolButton {
    background: transparent;
    border: 1px solid transparent;
    border-radius: 7px;
    padding: 5px;
    color: #8CA0BD;
}
QToolButton:hover {
    background-color: #122033;
    border-color: #263852;
    color: #E8EFF9;
}
QToolButton:checked {
    background-color: #113243;
    border-color: #22D3EE;
    color: #22D3EE;
}
QLineEdit, QPlainTextEdit, QTextEdit {
    background-color: #0A1220;
    border: 1px solid #23324A;
    border-radius: 7px;
    padding: 6px 8px;
    selection-background-color: #155E75;
    selection-color: #FFFFFF;
}
QLineEdit:focus, QPlainTextEdit:focus, QTextEdit:focus {
    border-color: #22D3EE;
}
QLineEdit:disabled {
    color: #5A6E8A;
}
QComboBox, QSpinBox, QDoubleSpinBox {
    background-color: #0A1220;
    border: 1px solid #23324A;
    border-radius: 7px;
    padding: 5px 8px;
    min-height: 22px;
}
QComboBox:hover, QSpinBox:hover, QDoubleSpinBox:hover {
    border-color: #355070;
}
QComboBox:focus, QSpinBox:focus, QDoubleSpinBox:focus {
    border-color: #22D3EE;
}
QComboBox::drop-down {
    border: none;
    width: 20px;
}
QComboBox QAbstractItemView {
    background-color: #0D1828;
    border: 1px solid #2A3F5E;
    selection-background-color: #15414F;
    selection-color: #FFFFFF;
    padding: 4px;
}
QSpinBox::up-button, QDoubleSpinBox::up-button,
QSpinBox::down-button, QDoubleSpinBox::down-button {
    background-color: #152239;
    border: none;
    width: 16px;
}
QSlider::groove:horizontal {
    height: 4px;
    background-color: #1B2A41;
    border-radius: 2px;
}
QSlider::sub-page:horizontal {
    background-color: #22D3EE;
    border-radius: 2px;
}
QSlider::handle:horizontal {
    width: 14px;
    margin: -6px 0;
    border-radius: 7px;
    background-color: #E8EFF9;
    border: 2px solid #22D3EE;
}
QSlider::handle:horizontal:hover {
    background-color: #FFFFFF;
}
QCheckBox, QRadioButton {
    spacing: 7px;
    color: #B8C7DB;
}
QCheckBox::indicator, QRadioButton::indicator {
    width: 15px;
    height: 15px;
    border-radius: 4px;
    border: 1px solid #2C405E;
    background-color: #0A1220;
}
QCheckBox::indicator:checked {
    background-color: #22D3EE;
    border-color: #22D3EE;
}
QGroupBox {
    border: 1px solid #1E2D45;
    border-radius: 10px;
    margin-top: 14px;
    padding-top: 8px;
    font-weight: 600;
}
QGroupBox::title {
    subcontrol-origin: margin;
    left: 12px;
    padding: 0 5px;
    color: #8CA0BD;
}
QListWidget, QListView, QTreeWidget {
    background-color: transparent;
    border: none;
    outline: none;
}
QListWidget::item {
    border-radius: 10px;
    padding: 0px;
    margin: 3px 2px;
}
QListWidget::item:hover {
    background-color: #101B2C;
}
QListWidget::item:selected {
    background-color: #102A3A;
    border: 1px solid #1F6474;
}
QScrollBar:vertical {
    background: transparent;
    width: 9px;
    margin: 2px;
}
QScrollBar::handle:vertical {
    background: #2A3B55;
    border-radius: 4px;
    min-height: 30px;
}
QScrollBar::handle:vertical:hover {
    background: #22D3EE;
}
QScrollBar::add-line:vertical, QScrollBar::sub-line:vertical {
    height: 0px;
}
QScrollBar::add-page:vertical, QScrollBar::sub-page:vertical {
    background: transparent;
}
QScrollBar:horizontal {
    background: transparent;
    height: 9px;
    margin: 2px;
}
QScrollBar::handle:horizontal {
    background: #2A3B55;
    border-radius: 4px;
    min-width: 30px;
}
QScrollBar::handle:horizontal:hover {
    background: #22D3EE;
}
QScrollBar::add-line:horizontal, QScrollBar::sub-line:horizontal {
    width: 0px;
}
QScrollBar::add-page:horizontal, QScrollBar::sub-page:horizontal {
    background: transparent;
}
QSplitter::handle {
    background-color: #101B2C;
}
QSplitter::handle:hover {
    background-color: #1D324A;
}
QToolTip {
    background-color: #101B2C;
    color: #E8EFF9;
    border: 1px solid #2A3F5E;
    padding: 5px 8px;
    border-radius: 5px;
}
QMenu {
    background-color: #0D1828;
    border: 1px solid #2A3F5E;
    padding: 6px;
}
QMenu::item {
    padding: 6px 26px 6px 14px;
    border-radius: 5px;
}
QMenu::item:selected {
    background-color: #15414F;
}
QMenu::separator {
    height: 1px;
    background: #23324A;
    margin: 5px 8px;
}
QTabWidget::pane {
    border: 1px solid #1E2D45;
    border-radius: 8px;
}
QTabBar::tab {
    background: #0D1625;
    border: 1px solid #1E2D45;
    padding: 6px 14px;
    margin-right: 3px;
    border-top-left-radius: 6px;
    border-top-right-radius: 6px;
    color: #8CA0BD;
}
QTabBar::tab:selected {
    background: #122033;
    color: #22D3EE;
    border-color: #2A3F5E;
}
QProgressBar {
    background-color: #0A1220;
    border: 1px solid #1E2D45;
    border-radius: 4px;
    text-align: center;
    color: #E8EFF9;
    font-size: 10px;
}
QProgressBar::chunk {
    background-color: #22D3EE;
    border-radius: 3px;
}
QScrollArea {
    background: transparent;
    border: none;
}
QScrollArea > QWidget > QWidget {
    background: transparent;
}
QMessageBox {
    background-color: #0A1220;
}
QMessageBox QLabel {
    color: #DCE7F7;
}
)");
}

} // namespace theme
} // namespace rf
