#pragma once

#include "../core/Models.h"
#include "../audio/AudioEngine.h"

#include <QWidget>

namespace rf {

class ChartCanvas : public QWidget
{
    Q_OBJECT
public:
    enum class Tool { Select, Tap, Hold };

    explicit ChartCanvas(QWidget *parent = nullptr);

    void setProject(Project *project);
    Project *project() const { return m_project; }

    void setCurrentTime(qint64 timeMs);
    qint64 currentTime() const { return m_currentMs; }

    void setScrollSpeed(double speed);
    double scrollSpeed() const { return m_scrollSpeed; }

    void setZoom(double zoom);
    double zoom() const { return m_zoom; }
    void zoomBy(double factor);

    void setSnapDenominator(int denominator);
    int snapDenominator() const { return m_snapDenominator; }

    void setTool(Tool tool);
    Tool tool() const { return m_tool; }

    void setWaveform(const Waveform &waveform);
    void clearWaveform();

    int selectedNoteId() const { return m_selectedId; }
    Note *selectedNote();
    void selectNote(int id);
    void refresh();

signals:
    void editStarted();
    void chartChanged();
    void currentTimeChanged(qint64 timeMs);
    void userSeeked(qint64 timeMs);
    void selectionChanged(int noteId);
    void playPauseRequested();
    void statusMessage(const QString &message);
    void zoomChanged(double zoom);
    void toolChanged(int tool);

protected:
    void paintEvent(QPaintEvent *event) override;
    void mousePressEvent(QMouseEvent *event) override;
    void mouseMoveEvent(QMouseEvent *event) override;
    void mouseReleaseEvent(QMouseEvent *event) override;
    void mouseDoubleClickEvent(QMouseEvent *event) override;
    void wheelEvent(QWheelEvent *event) override;
    void keyPressEvent(QKeyEvent *event) override;
    void contextMenuEvent(QContextMenuEvent *event) override;
    void leaveEvent(QEvent *event) override;

private:
    enum class DragMode { None, Move, Resize, Scrub, Minimap };

    struct Hit {
        int id = -1;
        bool tail = false;
        bool body = false;
    };

    void computeMetrics();
    int laneAtX(int x) const;
    qint64 timeAtY(int y, bool snap) const;
    double yForTime(qint64 timeMs) const;
    QRectF headRect(const Note &note) const;
    QRectF bodyRect(const Note &note) const;
    Hit hitTest(const QPoint &pos) const;
    Note *noteById(int id);
    void emitSelection();
    void addNoteAt(int lane, qint64 timeMs);
    void deleteNote(int id);
    void duplicateNote(int id);
    void toggleNoteType(int id);
    void clampCurrent();
    void seekTo(qint64 timeMs, bool fromUser);
    void beginDragEdit();
    void updateCursorForPosition(const QPoint &pos);

    void drawBackground(QPainter &painter);
    void drawGrid(QPainter &painter);
    void drawWaveform(QPainter &painter);
    void drawNotes(QPainter &painter);
    void drawPlayhead(QPainter &painter);
    void drawMinimap(QPainter &painter);
    void drawHud(QPainter &painter);
    void drawEmptyHint(QPainter &painter);

    Project *m_project = nullptr;
    Waveform m_waveform;
    qint64 m_currentMs = 0;
    double m_scrollSpeed = 5.0;
    double m_zoom = 1.0;
    int m_snapDenominator = 4;
    Tool m_tool = Tool::Select;
    int m_selectedId = -1;

    int m_leftGutter = 50;
    int m_laneWidth = 120;
    int m_laneLeft = 0;
    int m_judgmentY = 0;
    int m_waveLeft = 0;
    int m_waveWidth = 0;
    int m_miniLeft = 0;
    int m_miniWidth = 14;
    double m_pxPerMs = 0.12;

    DragMode m_drag = DragMode::None;
    QPoint m_pressPos;
    qint64 m_dragStartCurrent = 0;
    Note m_dragOrig;
    bool m_dragEditStarted = false;
    bool m_minimapDragging = false;

    int m_hoverId = -1;
    QPoint m_mousePos;
};

} // namespace rf
