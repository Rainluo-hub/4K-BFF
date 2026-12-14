#include "ChartCanvas.h"

#include "Theme.h"

#include <QAction>
#include <QContextMenuEvent>
#include <QFontMetrics>
#include <QKeyEvent>
#include <QLinearGradient>
#include <QMenu>
#include <QMouseEvent>
#include <QPainter>
#include <QPainterPath>
#include <QWheelEvent>
#include <QtMath>

#include <algorithm>
#include <cmath>

namespace rf {

namespace {
constexpr double kJudgmentRatio = 0.78;
constexpr double kBasePxPerMsPerSpeed = 0.024;
}

ChartCanvas::ChartCanvas(QWidget *parent)
    : QWidget(parent)
{
    setObjectName(QStringLiteral("ChartCanvas"));
    setMouseTracking(true);
    setFocusPolicy(Qt::StrongFocus);
    setMinimumSize(520, 420);
    setAttribute(Qt::WA_OpaquePaintEvent, true);
    setCursor(Qt::ArrowCursor);
}

void ChartCanvas::setProject(Project *project)
{
    m_project = project;
    m_currentMs = 0;
    m_selectedId = -1;
    m_drag = DragMode::None;
    m_hoverId = -1;
    if (m_project) {
        m_scrollSpeed = m_project->chart.scrollSpeed;
        clampCurrent();
    }
    emitSelection();
    update();
}

void ChartCanvas::setCurrentTime(qint64 timeMs)
{
    qint64 clamped = qMax<qint64>(0, timeMs);
    if (m_project) {
        const qint64 maxTime = qMax<qint64>(m_project->chartEndMs(), m_project->chart.lastNoteEndMs())
            + 30000;
        clamped = qMin(clamped, maxTime);
    }
    if (clamped == m_currentMs)
        return;
    m_currentMs = clamped;
    emit currentTimeChanged(m_currentMs);
    update();
}

void ChartCanvas::setScrollSpeed(double speed)
{
    m_scrollSpeed = qBound(0.1, speed, 30.0);
    update();
}

void ChartCanvas::setZoom(double zoom)
{
    const double clamped = qBound(0.2, zoom, 4.0);
    if (qFuzzyCompare(clamped, m_zoom))
        return;
    m_zoom = clamped;
    emit zoomChanged(m_zoom);
    update();
}

void ChartCanvas::zoomBy(double factor)
{
    setZoom(m_zoom * factor);
    emit statusMessage(QStringLiteral("缩放：%1%").arg(qRound(m_zoom * 100)));
}

void ChartCanvas::setSnapDenominator(int denominator)
{
    m_snapDenominator = denominator > 0 ? denominator : 4;
    update();
}

void ChartCanvas::setTool(Tool tool)
{
    m_tool = tool;
    if (tool == Tool::Select)
        setCursor(Qt::ArrowCursor);
    else
        setCursor(Qt::CrossCursor);
    emit toolChanged(int(m_tool));
    update();
}

void ChartCanvas::setWaveform(const Waveform &waveform)
{
    m_waveform = waveform;
    update();
}

void ChartCanvas::clearWaveform()
{
    m_waveform = Waveform();
    update();
}

Note *ChartCanvas::selectedNote()
{
    return m_project ? m_project->chart.findNote(m_selectedId) : nullptr;
}

void ChartCanvas::selectNote(int id)
{
    if (m_selectedId == id)
        return;
    m_selectedId = id;
    emitSelection();
    update();
}

void ChartCanvas::refresh()
{
    clampCurrent();
    if (m_selectedId > 0 && m_project && !m_project->chart.findNote(m_selectedId)) {
        m_selectedId = -1;
        emitSelection();
    }
    update();
}

void ChartCanvas::computeMetrics()
{
    const int h = height();
    m_judgmentY = int(h * kJudgmentRatio);
    const int available = qMax(160, width() - m_leftGutter - 92);
    m_laneWidth = qBound(46, available / 4, 176);
    m_laneLeft = m_leftGutter + qMax(0, (available - m_laneWidth * 4) / 2);
    m_waveLeft = m_laneLeft + m_laneWidth * 4 + 14;
    m_waveWidth = qMin(76, width() - 34 - m_waveLeft);
    if (m_waveWidth < 26)
        m_waveWidth = 0;
    m_miniWidth = 12;
    m_miniLeft = width() - m_miniWidth - 12;
    m_pxPerMs = kBasePxPerMsPerSpeed * qMax(0.1, m_scrollSpeed) * m_zoom;
}

int ChartCanvas::laneAtX(int x) const
{
    if (x < m_laneLeft || x >= m_laneLeft + m_laneWidth * 4)
        return -1;
    return qBound(0, (x - m_laneLeft) / m_laneWidth, 3);
}

qint64 ChartCanvas::timeAtY(int y, bool snap) const
{
    const double raw = double(m_currentMs) + double(m_judgmentY - y) / m_pxPerMs;
    qint64 time = qMax<qint64>(0, qRound64(raw));
    if (snap && m_project)
        time = m_project->chart.snapTime(time, m_snapDenominator);
    return time;
}

double ChartCanvas::yForTime(qint64 timeMs) const
{
    return double(m_judgmentY) - double(timeMs - m_currentMs) * m_pxPerMs;
}

QRectF ChartCanvas::headRect(const Note &note) const
{
    const double x = m_laneLeft + note.lane * m_laneWidth + 7.0;
    const double w = qMax(12.0, m_laneWidth - 14.0);
    const double y = yForTime(note.timeMs);
    return QRectF(x, y - 8.0, w, 16.0);
}

QRectF ChartCanvas::bodyRect(const Note &note) const
{
    if (note.type != NoteType::Hold || note.durationMs <= 0)
        return QRectF();
    const double centerX = m_laneLeft + note.lane * m_laneWidth + m_laneWidth / 2.0;
    const double w = qMax(10.0, qMin(22.0, m_laneWidth * 0.32));
    const double top = yForTime(note.endMs());
    const double bottom = yForTime(note.timeMs);
    return QRectF(centerX - w / 2.0, top, w, qMax(1.0, bottom - top));
}

ChartCanvas::Hit ChartCanvas::hitTest(const QPoint &pos) const
{
    Hit result;
    if (!m_project)
        return result;
    const QVector<Note> &notes = m_project->chart.notes;
    for (int i = notes.size() - 1; i >= 0; --i) {
        const Note &note = notes.at(i);
        if (note.lane != laneAtX(pos.x()))
            continue;
        if (headRect(note).adjusted(-3, -3, 3, 3).contains(pos))
            return {note.id, false, false};
        if (note.type == NoteType::Hold) {
            const double tailY = yForTime(note.endMs());
            if (std::fabs(tailY - pos.y()) <= 7.0) {
                return {note.id, true, false};
            }
            if (bodyRect(note).adjusted(-3, 0, 3, 0).contains(pos))
                return {note.id, false, true};
        }
    }
    return result;
}

Note *ChartCanvas::noteById(int id)
{
    return m_project ? m_project->chart.findNote(id) : nullptr;
}

void ChartCanvas::emitSelection()
{
    emit selectionChanged(m_selectedId);
}

void ChartCanvas::addNoteAt(int lane, qint64 timeMs)
{
    if (!m_project)
        return;
    emit editStarted();
    Note note;
    note.type = m_tool == Tool::Hold ? NoteType::Hold : NoteType::Tap;
    note.lane = lane;
    note.timeMs = timeMs;
    note.durationMs = note.type == NoteType::Hold ? qRound64(m_project->chart.beatMs()) : 0;
    note.speed = 1.0;
    const int id = m_project->chart.addNote(note);
    m_selectedId = id;
    emitSelection();
    emit chartChanged();
    emit statusMessage(note.type == NoteType::Hold
                           ? QStringLiteral("已添加 Hold 音符。拖动尾部调整长度。")
                           : QStringLiteral("已添加 Tap 音符。"));
    update();
}

void ChartCanvas::deleteNote(int id)
{
    if (!m_project || id <= 0)
        return;
    emit editStarted();
    if (m_project->chart.removeNote(id)) {
        if (m_selectedId == id) {
            m_selectedId = -1;
            emitSelection();
        }
        emit chartChanged();
        emit statusMessage(QStringLiteral("已删除音符。"));
        update();
    }
}

void ChartCanvas::duplicateNote(int id)
{
    Note *note = noteById(id);
    if (!note || !m_project)
        return;
    emit editStarted();
    Note copy = *note;
    copy.id = 0;
    const double step = m_project->chart.beatMs() * 4.0 / m_snapDenominator;
    copy.timeMs = qMax<qint64>(0, note->timeMs + qRound64(step));
    const int newId = m_project->chart.addNote(copy);
    m_selectedId = newId;
    emitSelection();
    emit chartChanged();
    emit statusMessage(QStringLiteral("已复制音符。"));
    update();
}

void ChartCanvas::toggleNoteType(int id)
{
    Note *note = noteById(id);
    if (!note || !m_project)
        return;
    emit editStarted();
    if (note->type == NoteType::Tap) {
        note->type = NoteType::Hold;
        note->durationMs = qRound64(m_project->chart.beatMs());
    } else {
        note->type = NoteType::Tap;
        note->durationMs = 0;
    }
    emit chartChanged();
    emit statusMessage(QStringLiteral("已切换音符类型。"));
    update();
}

void ChartCanvas::clampCurrent()
{
    if (!m_project)
        return;
    const qint64 maxTime = qMax<qint64>(m_project->chartEndMs(), m_project->chart.lastNoteEndMs())
        + 30000;
    m_currentMs = qBound<qint64>(0, m_currentMs, maxTime);
}

void ChartCanvas::seekTo(qint64 timeMs, bool fromUser)
{
    qint64 clamped = qMax<qint64>(0, timeMs);
    if (m_project) {
        const qint64 maxTime = qMax<qint64>(m_project->chartEndMs(), m_project->chart.lastNoteEndMs())
            + 30000;
        clamped = qMin(clamped, maxTime);
    }
    if (clamped == m_currentMs)
        return;
    m_currentMs = clamped;
    emit currentTimeChanged(m_currentMs);
    if (fromUser)
        emit userSeeked(m_currentMs);
    update();
}

void ChartCanvas::beginDragEdit()
{
    if (!m_dragEditStarted) {
        m_dragEditStarted = true;
        emit editStarted();
    }
}

void ChartCanvas::updateCursorForPosition(const QPoint &pos)
{
    if (m_tool != Tool::Select) {
        setCursor(Qt::CrossCursor);
        return;
    }
    const Hit hit = hitTest(pos);
    if (hit.id > 0) {
        if (hit.tail)
            setCursor(Qt::SizeVerCursor);
        else if (hit.body)
            setCursor(Qt::SizeAllCursor);
        else
            setCursor(Qt::OpenHandCursor);
    } else {
        setCursor(Qt::ArrowCursor);
    }
}

void ChartCanvas::paintEvent(QPaintEvent *event)
{
    Q_UNUSED(event);
    QPainter painter(this);
    painter.setRenderHint(QPainter::Antialiasing, true);
    painter.setRenderHint(QPainter::TextAntialiasing, true);
    computeMetrics();

    drawBackground(painter);
    if (!m_project) {
        painter.setPen(theme::TextMuted);
        painter.setFont(theme::uiFont(14));
        painter.drawText(rect(), Qt::AlignCenter, QStringLiteral("未加载工程"));
        return;
    }

    drawGrid(painter);
    drawWaveform(painter);
    drawNotes(painter);
    drawPlayhead(painter);
    drawMinimap(painter);
    drawHud(painter);
    drawEmptyHint(painter);

    painter.setPen(QColor(0x53, 0x67, 0x83));
    painter.setFont(theme::uiFont(10));
    painter.drawText(QRect(m_leftGutter, height() - 21, width() - m_leftGutter - 20, 16),
                     Qt::AlignRight | Qt::AlignVCenter,
                     QStringLiteral("滚轮 滚动   ·   Ctrl+滚轮 缩放   ·   Space 播放/暂停   ·   Del 删除"));
}

void ChartCanvas::drawBackground(QPainter &painter)
{
    QLinearGradient gradient(0, 0, 0, height());
    gradient.setColorAt(0.0, QColor(0x08, 0x0E, 0x19));
    gradient.setColorAt(0.55, QColor(0x07, 0x0B, 0x12));
    gradient.setColorAt(1.0, QColor(0x05, 0x08, 0x0E));
    painter.fillRect(rect(), gradient);

    // Lane beds.
    for (int lane = 0; lane < 4; ++lane) {
        const QRect laneRect(m_laneLeft + lane * m_laneWidth, 0, m_laneWidth, height());
        QColor tint = theme::laneColor(lane);
        tint.setAlpha(lane % 2 == 0 ? 9 : 14);
        painter.fillRect(laneRect, tint);
        painter.setPen(QPen(QColor(0x18, 0x27, 0x3B), 1));
        painter.drawLine(laneRect.topLeft(), laneRect.bottomLeft());
    }
    painter.setPen(QPen(QColor(0x24, 0x38, 0x54), 1));
    painter.drawLine(m_laneLeft + m_laneWidth * 4, 0, m_laneLeft + m_laneWidth * 4, height());

    // Hovered lane highlight.
    const int hoverLane = laneAtX(m_mousePos.x());
    if (hoverLane >= 0 && m_tool != Tool::Select && m_drag == DragMode::None) {
        QColor glow = theme::laneColor(hoverLane);
        glow.setAlpha(16);
        painter.fillRect(QRect(m_laneLeft + hoverLane * m_laneWidth, 0, m_laneWidth, height()), glow);
    }

    // Vignette on the sides.
    QLinearGradient leftFade(0, 0, m_laneLeft, 0);
    leftFade.setColorAt(0.0, QColor(0x05, 0x08, 0x0E, 210));
    leftFade.setColorAt(1.0, QColor(0x05, 0x08, 0x0E, 0));
    painter.fillRect(QRect(0, 0, m_laneLeft, height()), leftFade);
}

void ChartCanvas::drawGrid(QPainter &painter)
{
    const Chart &chart = m_project->chart;
    const double beatMs = chart.beatMs();
    const double measureMs = beatMs * 4.0;
    const double top = double(m_currentMs) + double(m_judgmentY) / m_pxPerMs;
    const double bottom = double(m_currentMs) - double(height() - m_judgmentY) / m_pxPerMs;

    painter.save();
    painter.setClipRect(QRect(m_laneLeft, 0, m_laneWidth * 4, height()));

    // Snap grid.
    const double snapStep = beatMs * 4.0 / m_snapDenominator;
    if (snapStep * m_pxPerMs >= 7.0) {
        painter.setPen(QPen(QColor(0x1A, 0x29, 0x3E, 145), 1));
        qint64 first = qMax<qint64>(0, qint64(std::floor(bottom / snapStep)) * qint64(snapStep));
        for (qint64 t = first; double(t) <= top; t += qint64(snapStep)) {
            const int y = qRound(yForTime(t));
            painter.drawLine(m_laneLeft, y, m_laneLeft + m_laneWidth * 4, y);
        }
    }

    // Beat and measure lines.
    const qint64 firstBeat = qMax<qint64>(0, qint64(std::floor(bottom / beatMs)));
    const qint64 lastBeat = qint64(std::ceil(top / beatMs));
    for (qint64 beat = firstBeat; beat <= lastBeat; ++beat) {
        const qint64 t = qRound64(beat * beatMs);
        const int y = qRound(yForTime(t));
        const bool measure = beat % 4 == 0;
        if (measure) {
            painter.setPen(QPen(QColor(0x2C, 0x46, 0x68), 1.2));
            painter.drawLine(m_laneLeft, y, m_laneLeft + m_laneWidth * 4, y);
        } else if (beatMs * m_pxPerMs >= 5.0) {
            painter.setPen(QPen(QColor(0x1C, 0x2D, 0x44, 170), 1));
            painter.drawLine(m_laneLeft, y, m_laneLeft + m_laneWidth * 4, y);
        }
    }
    painter.restore();

    // Bar labels in the left gutter.
    painter.save();
    painter.setClipRect(QRect(0, 0, m_leftGutter, height()));
    const qint64 firstMeasure = qMax<qint64>(0, qint64(std::floor(bottom / measureMs)));
    const qint64 lastMeasure = qint64(std::ceil(top / measureMs));
    for (qint64 measure = firstMeasure; measure <= lastMeasure; ++measure) {
        const qint64 t = qRound64(measure * measureMs);
        const int y = qRound(yForTime(t));
        painter.setPen(QColor(0x76, 0x8B, 0xA8));
        painter.setFont(theme::monoFont(10, QFont::DemiBold));
        painter.drawText(QRect(4, y - 14, m_leftGutter - 12, 12),
                         Qt::AlignRight | Qt::AlignVCenter,
                         QStringLiteral("%1").arg(measure + 1, 3, 10, QLatin1Char('0')));
        painter.setPen(QColor(0x4D, 0x61, 0x7C));
        painter.setFont(theme::monoFont(8));
        painter.drawText(QRect(4, y + 1, m_leftGutter - 12, 10),
                         Qt::AlignRight | Qt::AlignVCenter, formatTimeMs(t, false));
    }
    painter.restore();

    // Chart start marker.
    const double startY = yForTime(0);
    if (startY > -20 && startY < height() + 20) {
        painter.setPen(QPen(theme::withAlpha(theme::Lime, 150), 1, Qt::DashLine));
        painter.drawLine(m_laneLeft, qRound(startY), m_laneLeft + m_laneWidth * 4, qRound(startY));
        painter.setPen(theme::Lime);
        painter.setFont(theme::monoFont(8, QFont::Bold));
        painter.drawText(QPointF(m_laneLeft + 6, startY - 3), QStringLiteral("START"));
    }

    // Chart end marker.
    const double endY = yForTime(chart.endTimeMs);
    if (endY > -20 && endY < height() + 20) {
        painter.setPen(QPen(theme::withAlpha(theme::Pink, 190), 1, Qt::DashLine));
        painter.drawLine(m_laneLeft, qRound(endY), m_laneLeft + m_laneWidth * 4, qRound(endY));
        const QString label = QStringLiteral("END  %1").arg(formatTimeMs(chart.endTimeMs, false));
        painter.setFont(theme::monoFont(9, QFont::Bold));
        QFontMetrics metrics(theme::monoFont(9, QFont::Bold));
        const int w = metrics.horizontalAdvance(label) + 14;
        const QRectF pill(m_laneLeft + m_laneWidth * 4 - w, endY - 9, w, 18);
        painter.setPen(Qt::NoPen);
        painter.setBrush(QColor(0x3A, 0x15, 0x2B, 220));
        painter.drawRoundedRect(pill, 5, 5);
        painter.setPen(theme::Pink);
        painter.drawText(pill, Qt::AlignCenter, label);
    }
}

void ChartCanvas::drawWaveform(QPainter &painter)
{
    if (m_waveWidth <= 0)
        return;
    const QRect panel(m_waveLeft, 8, m_waveWidth, height() - 16);
    painter.setPen(Qt::NoPen);
    painter.setBrush(QColor(0x0A, 0x14, 0x22, 190));
    painter.drawRoundedRect(panel, 6, 6);
    painter.setPen(QPen(QColor(0x1D, 0x2D, 0x44), 1));
    painter.drawRoundedRect(panel, 6, 6);

    painter.setPen(QColor(0x5D, 0x72, 0x90));
    painter.setFont(theme::uiFont(8));
    painter.drawText(QRect(panel.left(), 12, panel.width(), 12), Qt::AlignCenter,
                     QStringLiteral("WAVE"));

    if (!m_waveform.valid) {
        painter.save();
        painter.translate(panel.center());
        painter.rotate(-90);
        painter.setPen(QColor(0x44, 0x56, 0x70));
        painter.setFont(theme::uiFont(9));
        painter.drawText(QRect(-panel.height() / 2, -10, panel.height(), 20), Qt::AlignCenter,
                         QStringLiteral("导入 WAV 显示波形"));
        painter.restore();
        return;
    }

    painter.save();
    painter.setClipRect(panel.adjusted(1, 24, -1, -1));
    const double duration = qMax<double>(1.0, double(m_waveform.durationMs));
    const int top = panel.top() + 24;
    for (int y = top; y <= panel.bottom(); ++y) {
        const qint64 chartTime = qRound64(double(m_currentMs)
                                          + double(m_judgmentY - y) / m_pxPerMs);
        const qint64 musicTime = chartTime + m_project->audioOffsetMs;
        if (musicTime < 0 || musicTime > m_waveform.durationMs)
            continue;
        const double ratio = double(musicTime) / duration;
        const float peak = m_waveform.at(ratio);
        if (peak <= 0.0f)
            continue;
        const int width = int(peak * (panel.width() - 8));
        QColor color = theme::Cyan;
        color.setAlpha(70 + int(peak * 90));
        painter.setPen(QPen(color, 1));
        painter.drawLine(panel.right() - 4 - width, y, panel.right() - 4, y);
    }
    painter.restore();

    const double chartStartY = yForTime(-m_project->audioOffsetMs);
    if (chartStartY >= panel.top() && chartStartY <= panel.bottom()) {
        painter.setPen(QPen(theme::withAlpha(theme::Cyan, 120), 1, Qt::DashLine));
        painter.drawLine(panel.left(), qRound(chartStartY), panel.right(), qRound(chartStartY));
    }
}

void ChartCanvas::drawNotes(QPainter &painter)
{
    const double top = double(m_currentMs) + double(m_judgmentY) / m_pxPerMs;
    const double bottom = double(m_currentMs) - double(height() - m_judgmentY) / m_pxPerMs;
    const qint64 chartEnd = m_project->chart.endTimeMs;

    painter.save();
    painter.setClipRect(QRect(m_laneLeft, 0, m_laneWidth * 4, height()));
    for (const Note &note : m_project->chart.notes) {
        if (double(note.endMs()) < bottom - 40 || double(note.timeMs) > top + 40)
            continue;

        const QColor base = theme::laneColor(note.lane);
        const bool selected = note.id == m_selectedId;
        const bool hovered = note.id == m_hoverId;
        const bool outside = note.timeMs > chartEnd || note.endMs() > chartEnd;
        QColor color = base;
        if (outside)
            color = theme::Amber;
        if (outside)
            color.setAlpha(130);

        // Hold body.
        if (note.type == NoteType::Hold) {
            const QRectF body = bodyRect(note);
            const QRectF head = headRect(note);
            QLinearGradient bodyGradient(body.bottomLeft(), body.topLeft());
            QColor bright = color;
            bright.setAlpha(selected ? 220 : 165);
            QColor faded = color;
            faded.setAlpha(30);
            bodyGradient.setColorAt(0.0, bright);
            bodyGradient.setColorAt(1.0, faded);
            painter.setPen(Qt::NoPen);
            painter.setBrush(bodyGradient);
            painter.drawRoundedRect(body, body.width() / 2.0, body.width() / 2.0);

            const double tailY = yForTime(note.endMs());
            QColor tailCap = color.lighter(150);
            tailCap.setAlpha(selected ? 255 : 230);
            painter.setPen(QPen(color.lighter(175), 1.0));
            painter.setBrush(tailCap);
            painter.drawRoundedRect(QRectF(head.left() + 1, tailY - 2.5, head.width() - 2, 5), 2.5,
                                    2.5);
            if (selected) {
                painter.setPen(QPen(QColor(0xFF, 0xFF, 0xFF, 210), 1.4));
                painter.setBrush(Qt::NoBrush);
                painter.drawRoundedRect(body.adjusted(-2, -2, 2, 2), body.width() / 2.0 + 2,
                                        body.width() / 2.0 + 2);
            }
        }

        // Head / tap note.
        const QRectF head = headRect(note);
        if (selected) {
            painter.setPen(Qt::NoPen);
            QColor glow = base;
            glow.setAlpha(70);
            painter.setBrush(glow);
            painter.drawRoundedRect(head.adjusted(-5, -5, 5, 5), 9, 9);
        }
        QLinearGradient headGradient(head.topLeft(), head.bottomLeft());
        QColor headTop = color.lighter(hovered || selected ? 135 : 118);
        headTop.setAlpha(color.alpha());
        QColor headBottom = color.darker(112);
        headBottom.setAlpha(color.alpha());
        headGradient.setColorAt(0.0, headTop);
        headGradient.setColorAt(1.0, headBottom);
        painter.setPen(QPen(color.lighter(140), selected ? 2.0 : 1.0));
        painter.setBrush(headGradient);
        painter.drawRoundedRect(head, 5, 5);

        painter.setPen(QPen(QColor(255, 255, 255, 160), 1));
        painter.drawLine(QPointF(head.left() + 4, head.top() + 2.5),
                         QPointF(head.right() - 4, head.top() + 2.5));

        const bool customSpeed = std::fabs(note.speed - 1.0) > 0.001;
        if ((customSpeed || note.type == NoteType::Hold) && m_laneWidth >= 82) {
            QString badge;
            if (note.type == NoteType::Hold) {
                badge = customSpeed ? QStringLiteral("H ×%1").arg(note.speed, 0, 'f', 2)
                                    : QStringLiteral("H");
            } else {
                badge = QStringLiteral("×%1").arg(note.speed, 0, 'f', 2);
            }
            painter.setPen(QColor(0x05, 0x0B, 0x12, 230));
            painter.setFont(theme::monoFont(8, QFont::Bold));
            painter.drawText(head.adjusted(0, 0, -5, 0), Qt::AlignRight | Qt::AlignVCenter, badge);
        }

        if (outside) {
            painter.setPen(QPen(theme::Amber, 1, Qt::DashLine));
            painter.setBrush(Qt::NoBrush);
            painter.drawRoundedRect(head.adjusted(-1, -1, 1, 1), 6, 6);
        }
    }
    painter.restore();
}

void ChartCanvas::drawPlayhead(QPainter &painter)
{
    const int y = m_judgmentY;
    painter.save();
    theme::paintGlowLine(painter, QPointF(m_laneLeft - 10, y),
                         QPointF(m_laneLeft + m_laneWidth * 4 + 10, y), theme::Cyan, 1.6, 3);
    painter.setPen(Qt::NoPen);
    painter.setBrush(theme::Cyan);
    QPolygonF arrow;
    arrow << QPointF(m_laneLeft - 10, y - 6) << QPointF(m_laneLeft - 2, y)
          << QPointF(m_laneLeft - 10, y + 6);
    painter.drawPolygon(arrow);
    painter.restore();
}

void ChartCanvas::drawMinimap(QPainter &painter)
{
    const QRectF panel(m_miniLeft, 8, m_miniWidth, height() - 16);
    painter.setPen(Qt::NoPen);
    painter.setBrush(QColor(0x0A, 0x13, 0x20, 210));
    painter.drawRoundedRect(panel, 6, 6);

    const qint64 total = qMax<qint64>(1000, qMax(m_project->chartEndMs(),
                                                 m_project->chart.lastNoteEndMs()));
    const auto yFor = [&](qint64 t) {
        return panel.top() + double(qBound<qint64>(0, t, total)) / double(total) * panel.height();
    };

    for (const Note &note : m_project->chart.notes) {
        const int y = qRound(yFor(note.timeMs));
        QColor color = theme::laneColor(note.lane);
        color.setAlpha(180);
        painter.setPen(QPen(color, 2));
        painter.drawLine(QPointF(panel.left() + 3, y), QPointF(panel.right() - 3, y));
    }

    const double endY = yFor(m_project->chart.endTimeMs);
    painter.setPen(QPen(theme::Pink, 1));
    painter.drawLine(QPointF(panel.left(), endY), QPointF(panel.right(), endY));

    const double viewTop = yFor(qRound64(double(m_currentMs) + double(m_judgmentY) / m_pxPerMs));
    const double viewBottom = yFor(qRound64(double(m_currentMs)
                                            - double(height() - m_judgmentY) / m_pxPerMs));
    QRectF window(panel.left() - 1, qMin(viewTop, viewBottom), panel.width() + 2,
                  qMax(3.0, std::fabs(viewBottom - viewTop)));
    painter.setPen(QPen(theme::withAlpha(theme::Cyan, 120), 1));
    painter.setBrush(QColor(0x22, 0xD3, 0xEE, 22));
    painter.drawRoundedRect(window, 3, 3);

    const double playY = yFor(m_currentMs);
    painter.setPen(QPen(theme::Cyan, 1.4));
    painter.drawLine(QPointF(panel.left() - 2, playY), QPointF(panel.right() + 2, playY));
}

void ChartCanvas::drawHud(QPainter &painter)
{
    const QRectF panel(m_leftGutter + 4, 58, 292, 48);
    painter.setPen(Qt::NoPen);
    painter.setBrush(QColor(0x08, 0x12, 0x1F, 205));
    painter.drawRoundedRect(panel, 8, 8);
    painter.setPen(QPen(QColor(0x1E, 0x33, 0x4C), 1));
    painter.drawRoundedRect(panel, 8, 8);

    painter.setPen(theme::Text);
    painter.setFont(theme::monoFont(17, QFont::Bold));
    painter.drawText(QRectF(panel.left() + 12, panel.top() + 5, 120, 22),
                     Qt::AlignLeft | Qt::AlignVCenter, formatTimeMs(m_currentMs, true));

    const double beatMs = m_project->chart.beatMs();
    const qint64 measure = qint64(m_currentMs / (beatMs * 4.0));
    const int beat = int((m_currentMs - measure * beatMs * 4.0) / beatMs);
    painter.setPen(theme::TextMuted);
    painter.setFont(theme::monoFont(9));
    painter.drawText(QRectF(panel.left() + 12, panel.top() + 27, 130, 14),
                     Qt::AlignLeft | Qt::AlignVCenter,
                     QStringLiteral("BAR %1  BEAT %2")
                         .arg(measure + 1, 3, 10, QLatin1Char('0'))
                         .arg(beat + 1));

    painter.setPen(theme::Cyan);
    painter.setFont(theme::monoFont(9, QFont::DemiBold));
    painter.drawText(QRectF(panel.left() + 140, panel.top() + 27, 140, 14),
                     Qt::AlignLeft | Qt::AlignVCenter,
                     QStringLiteral("%1 BPM  ·  ×%2")
                         .arg(m_project->chart.bpm, 0, 'f', 1)
                         .arg(m_scrollSpeed, 0, 'f', 1));

    painter.setPen(QColor(0x6C, 0x81, 0x9E));
    painter.setFont(theme::uiFont(9));
    const QString snap = QStringLiteral("SNAP 1/%1").arg(m_snapDenominator);
    painter.drawText(QRectF(panel.left() + 140, panel.top() + 8, 145, 14),
                     Qt::AlignLeft | Qt::AlignVCenter,
                     QStringLiteral("%1  ·  %2%").arg(snap).arg(qRound(m_zoom * 100)));

    // Selection badge.
    if (Note *note = selectedNote()) {
        const QRectF badge(panel.right() + 10, panel.top(), 180, 22);
        painter.setPen(Qt::NoPen);
        painter.setBrush(QColor(0x22, 0xD3, 0xEE, 34));
        painter.drawRoundedRect(badge, 6, 6);
        painter.setPen(theme::Cyan);
        painter.setFont(theme::uiFont(10, QFont::DemiBold));
        painter.drawText(badge.adjusted(8, 0, -6, 0), Qt::AlignLeft | Qt::AlignVCenter,
                         QStringLiteral("已选中 %1 #%2")
                             .arg(note->type == NoteType::Hold ? QStringLiteral("Hold")
                                                               : QStringLiteral("Tap"))
                             .arg(note->id));
    }
}

void ChartCanvas::drawEmptyHint(QPainter &painter)
{
    if (!m_project || !m_project->chart.notes.isEmpty())
        return;
    const QRectF box(m_laneLeft, height() * 0.30, m_laneWidth * 4, 92);
    painter.setPen(Qt::NoPen);
    painter.setBrush(QColor(0x0B, 0x16, 0x25, 190));
    painter.drawRoundedRect(box, 12, 12);
    painter.setPen(QPen(QColor(0x1F, 0x33, 0x4A), 1, Qt::DashLine));
    painter.drawRoundedRect(box, 12, 12);
    painter.setPen(theme::TextMuted);
    painter.setFont(theme::uiFont(14, QFont::DemiBold));
    painter.drawText(box.adjusted(0, 18, 0, 0), Qt::AlignHCenter | Qt::AlignTop,
                     QStringLiteral("选择 Tap 或 Hold 工具，在轨道上点击写谱"));
    painter.setFont(theme::uiFont(10));
    painter.setPen(QColor(0x66, 0x7C, 0x99));
    painter.drawText(box.adjusted(0, 48, 0, 0), Qt::AlignHCenter | Qt::AlignTop,
                     QStringLiteral("空格播放试听 · 拖动音符调整时间 · 右键删除"));
}

void ChartCanvas::mousePressEvent(QMouseEvent *event)
{
    setFocus(Qt::MouseFocusReason);
    m_mousePos = event->pos();
    computeMetrics();
    if (!m_project)
        return;

    if (event->button() == Qt::LeftButton) {
        const QRectF mini(m_miniLeft, 8, m_miniWidth, height() - 16);
        if (mini.adjusted(-4, 0, 4, 0).contains(event->pos())) {
            m_drag = DragMode::Minimap;
            const qint64 total = qMax<qint64>(1000, qMax(m_project->chartEndMs(),
                                                         m_project->chart.lastNoteEndMs()));
            const double ratio = (event->pos().y() - mini.top()) / mini.height();
            seekTo(qRound64(ratio * total), true);
            return;
        }
        if (m_waveWidth > 0 && event->pos().x() >= m_waveLeft
            && event->pos().x() <= m_waveLeft + m_waveWidth) {
            seekTo(timeAtY(event->pos().y(), true), true);
            return;
        }
        if (event->pos().x() < m_laneLeft || event->pos().x() >= m_laneLeft + m_laneWidth * 4) {
            seekTo(timeAtY(event->pos().y(), false), true);
            return;
        }

        const int lane = laneAtX(event->pos().x());
        const Hit hit = hitTest(event->pos());
        if (hit.id > 0) {
            m_selectedId = hit.id;
            emitSelection();
            m_drag = hit.tail ? DragMode::Resize : DragMode::Move;
            m_dragOrig = *noteById(hit.id);
            m_pressPos = event->pos();
            m_dragEditStarted = false;
            update();
        } else if (m_tool == Tool::Tap || m_tool == Tool::Hold) {
            if (lane >= 0)
                addNoteAt(lane, timeAtY(event->pos().y(), true));
        } else {
            m_selectedId = -1;
            emitSelection();
            m_drag = DragMode::Scrub;
            m_dragStartCurrent = m_currentMs;
            m_pressPos = event->pos();
        }
    } else if (event->button() == Qt::RightButton) {
        const Hit hit = hitTest(event->pos());
        if (hit.id > 0)
            deleteNote(hit.id);
    }
    update();
}

void ChartCanvas::mouseMoveEvent(QMouseEvent *event)
{
    m_mousePos = event->pos();
    if (m_drag == DragMode::None) {
        const Hit hit = hitTest(event->pos());
        if (hit.id != m_hoverId) {
            m_hoverId = hit.id;
            update();
        }
        updateCursorForPosition(event->pos());
        return;
    }

    if (m_drag == DragMode::Move || m_drag == DragMode::Resize) {
        Note *note = noteById(m_dragOrig.id);
        if (!note)
            return;
        const double deltaMs = double(m_pressPos.y() - event->pos().y()) / m_pxPerMs;
        if (m_drag == DragMode::Move) {
            const qint64 newTime = m_project->chart.snapTime(
                qMax<qint64>(0, m_dragOrig.timeMs + qRound64(deltaMs)), m_snapDenominator);
            const int laneDelta = qRound(double(event->pos().x() - m_pressPos.x())
                                         / double(m_laneWidth));
            const int newLane = qBound(0, m_dragOrig.lane + laneDelta, 3);
            if (newTime == note->timeMs && newLane == note->lane)
                return;
            beginDragEdit();
            note->timeMs = newTime;
            note->lane = newLane;
        } else {
            const qint64 newEnd = m_project->chart.snapTime(
                qMax<qint64>(note->timeMs + 50, m_dragOrig.endMs() + qRound64(deltaMs)),
                m_snapDenominator);
            const qint64 newDuration = qMax<qint64>(50, newEnd - note->timeMs);
            if (newDuration == note->durationMs)
                return;
            beginDragEdit();
            note->durationMs = newDuration;
        }
        emit chartChanged();
        update();
    } else if (m_drag == DragMode::Scrub) {
        const qint64 newCurrent = m_dragStartCurrent
            + qRound64(double(event->pos().y() - m_pressPos.y()) / m_pxPerMs);
        qint64 clamped = qMax<qint64>(0, newCurrent);
        const qint64 maxTime = qMax<qint64>(m_project->chartEndMs(),
                                            m_project->chart.lastNoteEndMs())
            + 30000;
        clamped = qMin(clamped, maxTime);
        if (clamped != m_currentMs) {
            m_currentMs = clamped;
            emit currentTimeChanged(m_currentMs);
            emit userSeeked(m_currentMs);
            update();
        }
    } else if (m_drag == DragMode::Minimap) {
        const QRectF mini(m_miniLeft, 8, m_miniWidth, height() - 16);
        const qint64 total = qMax<qint64>(1000, qMax(m_project->chartEndMs(),
                                                     m_project->chart.lastNoteEndMs()));
        const double ratio = qBound(0.0, (event->pos().y() - mini.top()) / mini.height(), 1.0);
        seekTo(qRound64(ratio * total), true);
    }
}

void ChartCanvas::mouseReleaseEvent(QMouseEvent *event)
{
    Q_UNUSED(event);
    m_drag = DragMode::None;
    m_dragEditStarted = false;
    updateCursorForPosition(event->pos());
    update();
}

void ChartCanvas::mouseDoubleClickEvent(QMouseEvent *event)
{
    if (event->button() != Qt::LeftButton || !m_project)
        return;
    const Hit hit = hitTest(event->pos());
    if (hit.id > 0) {
        selectNote(hit.id);
        emit statusMessage(QStringLiteral("拖动音符调整时间与轨道；拖动 Hold 尾部调整长度。"));
    }
}

void ChartCanvas::wheelEvent(QWheelEvent *event)
{
    if (!m_project) {
        QWidget::wheelEvent(event);
        return;
    }
    const double steps = event->angleDelta().y() / 120.0;
    if (event->modifiers() & Qt::ControlModifier) {
        const double before = m_zoom;
        setZoom(m_zoom * std::pow(1.15, steps));
        if (!qFuzzyCompare(before, m_zoom))
            emit statusMessage(QStringLiteral("缩放：%1%").arg(qRound(m_zoom * 100)));
    } else {
        const qint64 delta = qRound64(steps * 80.0 / m_pxPerMs);
        qint64 newCurrent = qMax<qint64>(0, m_currentMs + delta);
        const qint64 maxTime = qMax<qint64>(m_project->chartEndMs(),
                                            m_project->chart.lastNoteEndMs())
            + 30000;
        newCurrent = qMin(newCurrent, maxTime);
        if (newCurrent != m_currentMs) {
            m_currentMs = newCurrent;
            emit currentTimeChanged(m_currentMs);
            emit userSeeked(m_currentMs);
            update();
        }
    }
    event->accept();
}

void ChartCanvas::keyPressEvent(QKeyEvent *event)
{
    if (!m_project) {
        QWidget::keyPressEvent(event);
        return;
    }
    const double beatMs = m_project->chart.beatMs();
    switch (event->key()) {
    case Qt::Key_Delete:
    case Qt::Key_Backspace:
        if (m_selectedId > 0)
            deleteNote(m_selectedId);
        break;
    case Qt::Key_Space:
        emit playPauseRequested();
        break;
    case Qt::Key_Escape:
        m_selectedId = -1;
        emitSelection();
        update();
        break;
    case Qt::Key_Left:
        seekTo(m_currentMs - 1000, true);
        break;
    case Qt::Key_Right:
        seekTo(m_currentMs + 1000, true);
        break;
    case Qt::Key_Up:
        seekTo(m_currentMs + qRound64(beatMs), true);
        break;
    case Qt::Key_Down:
        seekTo(m_currentMs - qRound64(beatMs), true);
        break;
    case Qt::Key_PageUp:
        seekTo(m_currentMs + qRound64(beatMs * 4), true);
        break;
    case Qt::Key_PageDown:
        seekTo(m_currentMs - qRound64(beatMs * 4), true);
        break;
    case Qt::Key_Home:
        seekTo(0, true);
        break;
    case Qt::Key_End:
        seekTo(m_project->chartEndMs(), true);
        break;
    case Qt::Key_1:
    case Qt::Key_V:
        setTool(Tool::Select);
        emit statusMessage(QStringLiteral("工具：选择"));
        break;
    case Qt::Key_2:
        setTool(Tool::Tap);
        emit statusMessage(QStringLiteral("工具：Tap"));
        break;
    case Qt::Key_3:
        setTool(Tool::Hold);
        emit statusMessage(QStringLiteral("工具：Hold"));
        break;
    default:
        QWidget::keyPressEvent(event);
        break;
    }
}

void ChartCanvas::contextMenuEvent(QContextMenuEvent *event)
{
    if (!m_project)
        return;
    computeMetrics();
    QMenu menu(this);
    menu.setStyleSheet(theme::styleSheet());
    const Hit hit = hitTest(event->pos());
    if (hit.id > 0) {
        selectNote(hit.id);
        QAction *deleteAction = menu.addAction(QStringLiteral("删除音符"));
        QAction *duplicateAction = menu.addAction(QStringLiteral("复制音符"));
        menu.addSeparator();
        QAction *toggleAction = menu.addAction(QStringLiteral("切换 Tap / Hold"));
        QAction *chosen = menu.exec(event->globalPos());
        if (chosen == deleteAction)
            deleteNote(hit.id);
        else if (chosen == duplicateAction)
            duplicateNote(hit.id);
        else if (chosen == toggleAction)
            toggleNoteType(hit.id);
    } else {
        const int lane = laneAtX(event->pos().x());
        if (lane < 0)
            return;
        const qint64 time = timeAtY(event->pos().y(), true);
        QAction *tapAction = menu.addAction(QStringLiteral("在此添加 Tap"));
        QAction *holdAction = menu.addAction(QStringLiteral("在此添加 Hold"));
        QAction *chosen = menu.exec(event->globalPos());
        if (chosen == tapAction) {
            const Tool old = m_tool;
            m_tool = Tool::Tap;
            addNoteAt(lane, time);
            m_tool = old;
        } else if (chosen == holdAction) {
            const Tool old = m_tool;
            m_tool = Tool::Hold;
            addNoteAt(lane, time);
            m_tool = old;
        }
    }
}

void ChartCanvas::leaveEvent(QEvent *event)
{
    Q_UNUSED(event);
    if (m_hoverId != -1) {
        m_hoverId = -1;
        update();
    }
}

} // namespace rf
