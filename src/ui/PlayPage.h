#pragma once

#include "../core/Models.h"

#include <QElapsedTimer>
#include <QRectF>
#include <QStringList>
#include <QVector>
#include <QWidget>

class QLabel;
class QPushButton;
class QPainter;
class QKeyEvent;
class QMouseEvent;
class QShowEvent;
class QResizeEvent;
class QTimer;

namespace rf {

class AudioEngine;
class HitSoundPlayer;

enum class Judgment {
    Perfect,
    Great,
    Good,
    Miss
};

class PlayField : public QWidget
{
    Q_OBJECT
public:
    explicit PlayField(QWidget *parent = nullptr);

    void setProject(const Project *project);
    void setPlayhead(qint64 timeMs);
    void setKeyLabels(const QStringList &labels);
    void setLaneDown(int lane, bool down);
    void setCountdown(qint64 milliseconds);
    void setPaused(bool paused);
    void setFinished(bool finished);
    void setCombo(int combo);
    void addJudgment(int lane, Judgment judgment, qint64 atMs);
    void clearEffects();

protected:
    void paintEvent(QPaintEvent *event) override;

private:
    struct HitEffect {
        int lane = 0;
        Judgment judgment = Judgment::Perfect;
        qint64 startMs = 0;
    };

    QRectF laneArea() const;
    void drawBackground(QPainter &painter) const;
    void drawGrid(QPainter &painter, const QRectF &area, qreal laneWidth, qreal judgeY) const;
    void drawNotes(QPainter &painter, const QRectF &area, qreal laneWidth, qreal judgeY) const;
    void drawHitLine(QPainter &painter, const QRectF &area, qreal laneWidth, qreal judgeY) const;
    void drawEffects(QPainter &painter, const QRectF &area, qreal laneWidth, qreal judgeY) const;
    void drawKeyLabels(QPainter &painter, const QRectF &area, qreal laneWidth, qreal judgeY) const;
    void drawOverlays(QPainter &painter) const;

    const Project *m_project = nullptr;
    qint64 m_timeMs = 0;
    qint64 m_countdownMs = 0;
    bool m_paused = false;
    bool m_finished = false;
    bool m_laneDown[4] = {false, false, false, false};
    QStringList m_keyLabels;
    QVector<HitEffect> m_effects;
    int m_combo = 0;
};

class PlayPage : public QWidget
{
    Q_OBJECT
public:
    explicit PlayPage(QWidget *parent = nullptr);

    void start(const Project &project, bool skipSetup = false);
    void stop();

signals:
    void exitRequested();
    void editRequested();

protected:
    void keyPressEvent(QKeyEvent *event) override;
    void keyReleaseEvent(QKeyEvent *event) override;
    void resizeEvent(QResizeEvent *event) override;
    void showEvent(QShowEvent *event) override;
    void mousePressEvent(QMouseEvent *event) override;

private:
    struct RuntimeNote {
        Note note;
        bool hit = false;
        bool missed = false;
    };

    void buildUi();
    void wireAudio();
    void resetRuntime();
    void beginPlayback();
    void restart();
    void togglePause();
    void tick();
    void finish();
    void processMisses(qint64 nowMs);
    void handleLanePressed(int lane);
    void handleLaneReleased(int lane);
    void judgeHit(RuntimeNote &runtime, qint64 nowMs);
    void updateHud();
    void showResult();
    void applyKeys(const QVector<int> &keys);
    void configureKeys();
    void loadKeySettings();
    void saveKeySettings() const;
    qint64 currentTime() const;

    Project m_project;
    QVector<RuntimeNote> m_notes;
    QVector<int> m_keys;
    qint64 m_endTime = 0;
    qint64 m_countdownMs = 0;
    qint64 m_silentBaseMs = 0;
    bool m_active = false;
    bool m_playing = false;
    bool m_paused = false;
    bool m_finished = false;
    bool m_audioOk = false;
    bool m_audioPending = false;
    bool m_audioStarted = false;
    qint64 m_audioStartChartMs = 0;

    int m_perfect = 0;
    int m_great = 0;
    int m_good = 0;
    int m_miss = 0;
    int m_combo = 0;
    int m_maxCombo = 0;
    int m_judged = 0;
    qint64 m_weighted = 0;
    qint64 m_score = 0;

    AudioEngine *m_audio = nullptr;
    HitSoundPlayer *m_hitSound = nullptr;
    PlayField *m_field = nullptr;
    QTimer *m_tickTimer = nullptr;
    QElapsedTimer m_frameClock;
    QElapsedTimer m_silentClock;
    QElapsedTimer m_wallClock;
    qint64 m_wallBaseMs = 0;
    bool m_wallRunning = false;

    QLabel *m_songLabel = nullptr;
    QLabel *m_scoreLabel = nullptr;
    QLabel *m_accLabel = nullptr;
    QLabel *m_comboLabel = nullptr;
    QLabel *m_countsLabel = nullptr;
    QPushButton *m_pauseButton = nullptr;
    QWidget *m_resultOverlay = nullptr;
    QLabel *m_resultRank = nullptr;
    QLabel *m_resultScore = nullptr;
    QLabel *m_resultDetail = nullptr;
    QLabel *m_resultAccuracy = nullptr;
};

} // namespace rf
