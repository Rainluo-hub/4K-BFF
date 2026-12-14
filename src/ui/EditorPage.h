#pragma once

#include "../core/Models.h"
#include "../audio/AudioEngine.h"

#include <QElapsedTimer>
#include <QVector>
#include <QWidget>

class QButtonGroup;
class QComboBox;
class QDoubleSpinBox;
class QLabel;
class QLineEdit;
class QPushButton;
class QSlider;
class QStackedWidget;
class QTimer;
class QToolButton;
class QVBoxLayout;

namespace rf {

class ChartCanvas;

class EditorPage : public QWidget
{
    Q_OBJECT
public:
    explicit EditorPage(QWidget *parent = nullptr);

    bool loadProject(const QString &folderPath, QString *error = nullptr);
    bool maybeSave();
    bool saveProject(bool showFeedback = true);
    void shutdown();
    void unloadProject();
    Project *project() { return &m_project; }
    bool isLoaded() const { return m_loaded; }

signals:
    void backRequested();
    void playRequested(const Project &project);

protected:
    void resizeEvent(QResizeEvent *event) override;

private:
    void buildUi();
    QWidget *buildToolbar();
    QWidget *buildInspector();
    QWidget *makeSection(const QString &title, QVBoxLayout **content, const QString &hint = QString());
    void wireCanvas();
    void wireInspector();
    void updateAllControls();
    void updateAudioLabels();
    void updateStats();
    void updateNotePanel();
    void updateSaveState();
    void updateUndoButtons();
    void updatePlayButton();
    void markDirty();
    void pushUndo();
    void undo();
    void redo();
    void showStatus(const QString &message);

    void onSelectionChanged(int id);
    void onChartChanged();
    void onUserSeek(qint64 timeMs);
    void onNameEdited();
    void importAudio();
    void removeAudio();
    void chooseAudio();
    void loadAudioPreview();
    void setEndToMusicEnd();
    void beginInspectorEdit();
    void applyNoteChanges();
    void deleteSelectedNote();
    void alignNoteToPlayhead();
    void startPlayback();
    void stopPlayback(bool atEnd = false);
    void togglePlayback();
    void tickPlayback();
    void chooseChartEnd();

    Project m_project;
    QString m_folderPath;
    bool m_loaded = false;
    bool m_ignoreInspector = false;
    bool m_autoEndAfterAudio = false;
    bool m_restoring = false;

    ChartCanvas *m_canvas = nullptr;
    AudioEngine *m_audio = nullptr;
    QTimer *m_tickTimer = nullptr;
    QTimer *m_statusTimer = nullptr;
    QElapsedTimer m_silentClock;
    qint64 m_silentBaseMs = 0;
    bool m_audioPending = false;
    qint64 m_pendingBaseMs = 0;
    QElapsedTimer m_pendingClock;
    bool m_playing = false;
    Waveform m_waveform;

    QLineEdit *m_nameEdit = nullptr;
    QLabel *m_saveState = nullptr;
    QLabel *m_topStats = nullptr;
    QLabel *m_timeLabel = nullptr;
    QLabel *m_statusLabel = nullptr;
    QPushButton *m_saveButton = nullptr;
    QPushButton *m_playModeButton = nullptr;
    QPushButton *m_previewButton = nullptr;
    QPushButton *m_backButton = nullptr;
    QPushButton *m_undoButton = nullptr;
    QPushButton *m_redoButton = nullptr;
    QButtonGroup *m_toolGroup = nullptr;
    QComboBox *m_snapCombo = nullptr;
    QLabel *m_zoomLabel = nullptr;

    QLabel *m_audioName = nullptr;
    QLabel *m_audioMeta = nullptr;
    QPushButton *m_audioButton = nullptr;
    QPushButton *m_audioClearButton = nullptr;
    QDoubleSpinBox *m_audioOffsetSpin = nullptr;
    QLabel *m_audioOffsetHint = nullptr;

    QDoubleSpinBox *m_bpmSpin = nullptr;
    QDoubleSpinBox *m_speedSpin = nullptr;
    QSlider *m_speedSlider = nullptr;
    QDoubleSpinBox *m_endSpin = nullptr;
    QPushButton *m_endFromAudioButton = nullptr;
    QLabel *m_barCountLabel = nullptr;

    QWidget *m_noteCard = nullptr;
    QStackedWidget *m_noteStack = nullptr;
    QLabel *m_noteTitle = nullptr;
    QComboBox *m_noteTypeCombo = nullptr;
    QComboBox *m_noteLaneCombo = nullptr;
    QDoubleSpinBox *m_noteTimeSpin = nullptr;
    QDoubleSpinBox *m_noteDurationSpin = nullptr;
    QDoubleSpinBox *m_noteSpeedSpin = nullptr;
    QSlider *m_noteSpeedSlider = nullptr;
    QPushButton *m_noteDeleteButton = nullptr;
    QPushButton *m_noteAlignButton = nullptr;

    QLabel *m_tapCountLabel = nullptr;
    QLabel *m_holdCountLabel = nullptr;
    QLabel *m_lastEndLabel = nullptr;
    QLabel *m_densityLabel = nullptr;

    QVector<Chart> m_undoStack;
    QVector<Chart> m_redoStack;
};

} // namespace rf
