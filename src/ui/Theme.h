#pragma once

#include <QColor>
#include <QFont>
#include <QPainter>
#include <QRectF>
#include <QString>

namespace rf {
namespace theme {

extern const QColor Background;
extern const QColor BackgroundDeep;
extern const QColor Surface;
extern const QColor SurfaceRaised;
extern const QColor Border;
extern const QColor BorderSoft;
extern const QColor Text;
extern const QColor TextMuted;
extern const QColor Cyan;
extern const QColor Pink;
extern const QColor Amber;
extern const QColor Lime;
extern const QColor Red;

QFont uiFont(int pixelSize = 13, int weight = QFont::Normal);
QFont displayFont(int pixelSize = 24, int weight = QFont::Bold);
QFont monoFont(int pixelSize = 12, int weight = QFont::Normal);
QString styleSheet();

QColor laneColor(int lane);
QColor laneColorSoft(int lane);
QColor withAlpha(const QColor &color, int alpha);

void paintCard(QPainter &painter, const QRectF &rect, qreal radius = 14.0,
               const QColor &fill = Surface, const QColor &border = Border);
void paintGlowLine(QPainter &painter, const QPointF &from, const QPointF &to,
                   const QColor &color, qreal width = 1.5, int layers = 3);
void paintDotGrid(QPainter &painter, const QRectF &rect, const QColor &color, int spacing = 28);

} // namespace theme
} // namespace rf
