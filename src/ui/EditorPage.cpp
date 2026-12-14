#include "EditorPage.h"

#include "ChartCanvas.h"
#include "Theme.h"
#include "../core/ProjectManager.h"

#include <QApplication>
#include <QButtonGroup>
#include <QComboBox>
#include <QDateTime>
#include <QDir>
#include <QDoubleSpinBox>
#include <QFileDialog>
#include <QFileInfo>
#include <QFormLayout>
#include <QFrame>
#include <QGridLayout>
#include <QHBoxLayout>
#include <QLabel>
#include <QLineEdit>
#include <QMessageBox>
#include <QPushButton>
#include <QScrollArea>
#include <QShortcut>
#include <QSignalBlocker>
#include <QSlider>
#include <QStackedWidget>
#include <QStyle>
#include <QTimer>
#include <QToolButton>
#include <QVBoxLayout>

#include <cmath>

namespace rf {

namespace {

QLabel *mutedLabel(const QString &text, QWidget *parent, const QString &objectName = QStringLiteral("muted"))
{
    auto *label = new QLabel(text, parent);
    label->setObjectName(objectName);
    return label;
}

void addFormRow(QFormLayout *form, const QString &text, QWidget *field)
{
    auto *label = new QLabel(text);
    label->setObjectName(QStringLiteral("muted"));
    form->addRow(label, field);
}

QFrame *verticalSeparator(QWidget *parent)
{
    auto *line = new QFrame(parent);
    line->setFixedSize(1, 24);
    line->setStyleSheet(QStringLiteral("background:#22324A;"));
    return line;
}

} // namespace

EditorPage::EditorPage(QWidget *parent)
    : QWidget(parent)
{
    setObjectName(QStringLiteral("Page"));
    m_audio = new AudioEngine(this);
    m_tickTimer = new QTimer(this);
    m_tickTimer->setInterval(16);
    m_statusTimer = new QTimer(this);
    m_statusTimer->setSingleShot(true);
    m_statusTimer->setInterval(4200);

    buildUi();
    wireCanvas();
    wireInspector();

    connect(m_tickTimer, &QTimer::timeout, this, &EditorPage::tickPlayback);
    connect(m_statusTimer, &QTimer::timeout, this, [this]() { m_statusLabel->clear(); });
    connect(m_audio, &AudioEngine::durationChanged, this, [this](qint64 duration) {
        if (!m_loaded || duration <= 0)
            return;
        if (m_project.audioDurationMs != duration) {
            m_project.audioDurationMs = duration;
            updateAudioLabels();
            updateStats();
        }
        if (m_autoEndAfterAudio && m_project.chart.notes.isEmpty()) {
            m_autoEndAfterAudio = false;
            m_project.chart.endTimeMs = qMax<qint64>(1000, duration - m_project.audioOffsetMs);
            m_ignoreInspector = true;
            m_endSpin->setValue(m_project.chart.endTimeMs / 1000.0);
            m_ignoreInspector = false;
            m_canvas->refresh();
            markDirty();
        }
    });
    connect(m_audio, &AudioEngine::errorOccurred, this, [this](const QString &message) {
        showStatus(message);
    });
    connect(m_audio, &AudioEngine::mediaFinished, this, [this]() {
        if (m_playing)
            stopPlayback(true);
    });

    auto *saveShortcut = new QShortcut(QKeySequence::Save, this);
    connect(saveShortcut, &QShortcut::activated, this, [this]() { saveProject(true); });
    auto *undoShortcut = new QShortcut(QKeySequence::Undo, this);
    connect(undoShortcut, &QShortcut::activated, this, &EditorPage::undo);
    auto *redoShortcut = new QShortcut(QKeySequence::Redo, this);
    connect(redoShortcut, &QShortcut::activated, this, &EditorPage::redo);
}

void EditorPage::buildUi()
{
    auto *root = new QVBoxLayout(this);
    root->setContentsMargins(18, 12, 18, 14);
    root->setSpacing(10);

    // Top project bar.
    auto *top = new QFrame(this);
    top->setObjectName(QStringLiteral("Card"));
    top->setFixedHeight(62);
    auto *topLayout = new QHBoxLayout(top);
    topLayout->setContentsMargins(14, 8, 14, 8);
    topLayout->setSpacing(10);

    m_backButton = new QPushButton(QStringLiteral("←  工程列表"), top);
    m_backButton->setObjectName(QStringLiteral("ghost"));
    m_backButton->setCursor(Qt::PointingHandCursor);
    topLayout->addWidget(m_backButton);
    topLayout->addWidget(verticalSeparator(top));

    auto *nameBox = new QVBoxLayout;
    nameBox->setSpacing(0);
    auto *nameCaption = mutedLabel(QStringLiteral("工程名称"), top, QStringLiteral("tiny"));
    nameBox->addWidget(nameCaption);
    m_nameEdit = new QLineEdit(top);
    m_nameEdit->setText(QStringLiteral("未命名工程"));
    m_nameEdit->setMaxLength(80);
    m_nameEdit->setFixedWidth(250);
    m_nameEdit->setToolTip(QStringLiteral("修改工程名称后点击保存（Ctrl+S）"));
    m_nameEdit->setStyleSheet(QStringLiteral(
        "QLineEdit{background:transparent;border:1px solid transparent;border-radius:5px;"
        "font-size:16px;font-weight:600;padding:2px 5px;color:#F4F8FF;}"
        "QLineEdit:hover{background:#0A1220;border-color:#22324A;}"
        "QLineEdit:focus{background:#0A1220;border-color:#22D3EE;}"));
    nameBox->addWidget(m_nameEdit);
    topLayout->addLayout(nameBox);

    m_saveState = new QLabel(QStringLiteral("● 已保存"), top);
    m_saveState->setAlignment(Qt::AlignCenter);
    m_saveState->setFixedHeight(20);
    topLayout->addWidget(m_saveState);
    topLayout->addStretch();

    m_statusLabel = mutedLabel(QString(), top, QStringLiteral("tiny"));
    m_statusLabel->setFixedWidth(190);
    m_statusLabel->setAlignment(Qt::AlignRight | Qt::AlignVCenter);
    m_statusLabel->setToolTip(QStringLiteral("操作提示"));
    topLayout->addWidget(m_statusLabel);

    m_topStats = mutedLabel(QStringLiteral("0 音符"), top);
    topLayout->addWidget(m_topStats);
    topLayout->addWidget(verticalSeparator(top));

    m_saveButton = new QPushButton(QStringLiteral("保存"), top);
    m_saveButton->setObjectName(QStringLiteral("secondary"));
    m_saveButton->setCursor(Qt::PointingHandCursor);
    m_saveButton->setToolTip(QStringLiteral("保存整个工程 (Ctrl+S)"));
    topLayout->addWidget(m_saveButton);

    m_playModeButton = new QPushButton(QStringLiteral("▶  游玩"), top);
    m_playModeButton->setObjectName(QStringLiteral("primary"));
    m_playModeButton->setCursor(Qt::PointingHandCursor);
    m_playModeButton->setToolTip(QStringLiteral("保存并进入游玩测试"));
    topLayout->addWidget(m_playModeButton);
    root->addWidget(top);

    // Body.
    auto *body = new QHBoxLayout;
    body->setSpacing(12);
    auto *left = new QVBoxLayout;
    left->setSpacing(8);
    left->addWidget(buildToolbar());

    auto *canvasCard = new QFrame(this);
    canvasCard->setObjectName(QStringLiteral("Card"));
    auto *canvasLayout = new QVBoxLayout(canvasCard);
    canvasLayout->setContentsMargins(1, 1, 1, 1);
    m_canvas = new ChartCanvas(canvasCard);
    canvasLayout->addWidget(m_canvas);
    left->addWidget(canvasCard, 1);
    body->addLayout(left, 1);
    body->addWidget(buildInspector());
    root->addLayout(body, 1);

    connect(m_backButton, &QPushButton::clicked, this, [this]() {
        if (!maybeSave())
            return;
        stopPlayback();
        emit backRequested();
    });
    connect(m_saveButton, &QPushButton::clicked, this, [this]() { saveProject(true); });
    connect(m_playModeButton, &QPushButton::clicked, this, [this]() {
        if (!m_loaded)
            return;
        if (!saveProject(false))
            return;
        stopPlayback();
        emit playRequested(m_project);
    });
    connect(m_nameEdit, &QLineEdit::editingFinished, this, &EditorPage::onNameEdited);
}

QWidget *EditorPage::buildToolbar()
{
    auto *bar = new QFrame(this);
    bar->setObjectName(QStringLiteral("Card"));
    bar->setFixedHeight(48);
    auto *layout = new QHBoxLayout(bar);
    layout->setContentsMargins(9, 5, 10, 5);
    layout->setSpacing(6);

    m_toolGroup = new QButtonGroup(this);
    m_toolGroup->setExclusive(true);
    struct ToolSpec {
        QString text;
        QString tip;
    };
    const ToolSpec tools[] = {
        {QStringLiteral("选择  V"), QStringLiteral("选择、拖动音符（V）")},
        {QStringLiteral("Tap  2"), QStringLiteral("点击轨道放置 Tap（2）")},
        {QStringLiteral("Hold  3"), QStringLiteral("点击轨道放置 Hold（3）")},
    };
    for (int i = 0; i < 3; ++i) {
        auto *button = new QToolButton(bar);
        button->setText(tools[i].text);
        button->setToolTip(tools[i].tip);
        button->setCheckable(true);
        button->setCursor(Qt::PointingHandCursor);
        button->setFixedHeight(32);
        button->setMinimumWidth(i == 0 ? 74 : 66);
        if (i == 0)
            button->setChecked(true);
        m_toolGroup->addButton(button, i);
        layout->addWidget(button);
    }
    connect(m_toolGroup, QOverload<int>::of(&QButtonGroup::buttonClicked), this, [this](int id) {
        m_canvas->setTool(id == 0 ? ChartCanvas::Tool::Select
                                  : (id == 1 ? ChartCanvas::Tool::Tap : ChartCanvas::Tool::Hold));
    });

    layout->addWidget(verticalSeparator(bar));
    auto *snapCaption = mutedLabel(QStringLiteral("吸附"), bar);
    layout->addWidget(snapCaption);
    m_snapCombo = new QComboBox(bar);
    m_snapCombo->setFixedWidth(86);
    const QList<QPair<QString, int>> snaps = {
        {QStringLiteral("1/4"), 4},   {QStringLiteral("1/8"), 8},   {QStringLiteral("1/12"), 12},
        {QStringLiteral("1/16"), 16}, {QStringLiteral("1/24"), 24}, {QStringLiteral("1/32"), 32},
    };
    for (const auto &snap : snaps)
        m_snapCombo->addItem(snap.first, snap.second);
    m_snapCombo->setToolTip(QStringLiteral("编辑时的节拍吸附精度"));
    layout->addWidget(m_snapCombo);
    layout->addStretch();

    m_undoButton = new QPushButton(QStringLiteral("↶"), bar);
    m_undoButton->setObjectName(QStringLiteral("ghost"));
    m_undoButton->setFixedSize(28, 30);
    m_undoButton->setToolTip(QStringLiteral("撤销 (Ctrl+Z)"));
    layout->addWidget(m_undoButton);
    m_redoButton = new QPushButton(QStringLiteral("↷"), bar);
    m_redoButton->setObjectName(QStringLiteral("ghost"));
    m_redoButton->setFixedSize(28, 30);
    m_redoButton->setToolTip(QStringLiteral("重做 (Ctrl+Y)"));
    layout->addWidget(m_redoButton);

    layout->addWidget(verticalSeparator(bar));
    auto *zoomCaption = mutedLabel(QStringLiteral("缩放"), bar);
    layout->addWidget(zoomCaption);
    auto *zoomOut = new QPushButton(QStringLiteral("−"), bar);
    zoomOut->setObjectName(QStringLiteral("ghost"));
    zoomOut->setFixedSize(26, 28);
    zoomOut->setToolTip(QStringLiteral("缩小"));
    layout->addWidget(zoomOut);
    m_zoomLabel = mutedLabel(QStringLiteral("100%"), bar, QStringLiteral("value"));
    m_zoomLabel->setFixedWidth(44);
    m_zoomLabel->setAlignment(Qt::AlignCenter);
    layout->addWidget(m_zoomLabel);
    auto *zoomIn = new QPushButton(QStringLiteral("＋"), bar);
    zoomIn->setObjectName(QStringLiteral("ghost"));
    zoomIn->setFixedSize(26, 28);
    zoomIn->setToolTip(QStringLiteral("放大"));
    layout->addWidget(zoomIn);
    auto *zoomReset = new QPushButton(QStringLiteral("重置"), bar);
    zoomReset->setObjectName(QStringLiteral("ghost"));
    zoomReset->setFixedHeight(28);
    layout->addWidget(zoomReset);

    layout->addWidget(verticalSeparator(bar));
    m_previewButton = new QPushButton(QStringLiteral("▶  试听"), bar);
    m_previewButton->setObjectName(QStringLiteral("secondary"));
    m_previewButton->setFixedWidth(88);
    m_previewButton->setToolTip(QStringLiteral("播放 / 暂停 (Space)"));
    layout->addWidget(m_previewButton);
    m_timeLabel = mutedLabel(QStringLiteral("00:00.000"), bar, QStringLiteral("value"));
    m_timeLabel->setStyleSheet(QStringLiteral("color:#22D3EE;font-family:Consolas;font-size:13px;font-weight:600;"));
    m_timeLabel->setFixedWidth(86);
    m_timeLabel->setAlignment(Qt::AlignRight | Qt::AlignVCenter);
    layout->addWidget(m_timeLabel);

    connect(zoomOut, &QPushButton::clicked, this, [this]() { m_canvas->zoomBy(1.0 / 1.2); });
    connect(zoomIn, &QPushButton::clicked, this, [this]() { m_canvas->zoomBy(1.2); });
    connect(zoomReset, &QPushButton::clicked, this, [this]() { m_canvas->setZoom(1.0); });
    connect(m_previewButton, &QPushButton::clicked, this, &EditorPage::togglePlayback);
    connect(m_snapCombo, QOverload<int>::of(&QComboBox::currentIndexChanged), this, [this](int index) {
        m_canvas->setSnapDenominator(m_snapCombo->itemData(index).toInt());
    });
    connect(m_undoButton, &QPushButton::clicked, this, &EditorPage::undo);
    connect(m_redoButton, &QPushButton::clicked, this, &EditorPage::redo);
    return bar;
}

QWidget *EditorPage::makeSection(const QString &title, QVBoxLayout **content, const QString &hint)
{
    auto *card = new QFrame(this);
    card->setObjectName(QStringLiteral("Card"));
    auto *layout = new QVBoxLayout(card);
    layout->setContentsMargins(14, 12, 14, 13);
    layout->setSpacing(8);
    auto *titleLabel = new QLabel(title, card);
    titleLabel->setObjectName(QStringLiteral("h3"));
    layout->addWidget(titleLabel);
    if (!hint.isEmpty()) {
        auto *hintLabel = mutedLabel(hint, card, QStringLiteral("tiny"));
        hintLabel->setWordWrap(true);
        layout->addWidget(hintLabel);
    }
    *content = layout;
    return card;
}

QWidget *EditorPage::buildInspector()
{
    auto *wrapper = new QWidget(this);
    auto *rightLayout = new QVBoxLayout(wrapper);
    rightLayout->setContentsMargins(0, 0, 0, 0);
    rightLayout->setSpacing(10);

    auto *scroll = new QScrollArea(wrapper);
    scroll->setWidgetResizable(true);
    scroll->setFrameShape(QFrame::NoFrame);
    scroll->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    scroll->setFixedWidth(340);
    auto *container = new QWidget(scroll);
    container->setStyleSheet(QStringLiteral("background:transparent;"));
    auto *layout = new QVBoxLayout(container);
    layout->setContentsMargins(0, 0, 6, 0);
    layout->setSpacing(10);

    // Audio section.
    QVBoxLayout *audioLayout = nullptr;
    QWidget *audioCard = makeSection(QStringLiteral("音乐"), &audioLayout,
                                     QStringLiteral("支持 MP3 / WAV / FLAC / OGG 等格式，可随时更换。"));
    m_audioName = new QLabel(QStringLiteral("未导入音乐"), audioCard);
    m_audioName->setObjectName(QStringLiteral("h3"));
    m_audioName->setWordWrap(true);
    m_audioName->setMaximumHeight(40);
    audioLayout->addWidget(m_audioName);
    m_audioMeta = mutedLabel(QStringLiteral("选择音乐后即可试听与对轴。"), audioCard, QStringLiteral("tiny"));
    m_audioMeta->setWordWrap(true);
    audioLayout->addWidget(m_audioMeta);

    auto *audioButtons = new QHBoxLayout;
    audioButtons->setSpacing(6);
    m_audioButton = new QPushButton(QStringLiteral("导入音乐..."), audioCard);
    m_audioButton->setObjectName(QStringLiteral("secondary"));
    m_audioButton->setCursor(Qt::PointingHandCursor);
    m_audioClearButton = new QPushButton(QStringLiteral("清除"), audioCard);
    m_audioClearButton->setObjectName(QStringLiteral("ghost"));
    m_audioClearButton->setCursor(Qt::PointingHandCursor);
    m_audioClearButton->setFixedWidth(58);
    audioButtons->addWidget(m_audioButton, 1);
    audioButtons->addWidget(m_audioClearButton);
    audioLayout->addLayout(audioButtons);

    auto *audioForm = new QFormLayout;
    audioForm->setContentsMargins(0, 0, 0, 0);
    audioForm->setSpacing(7);
    audioForm->setFieldGrowthPolicy(QFormLayout::AllNonFixedFieldsGrow);
    m_audioOffsetSpin = new QDoubleSpinBox(audioCard);
    m_audioOffsetSpin->setRange(-36000.0, 36000.0);
    m_audioOffsetSpin->setDecimals(3);
    m_audioOffsetSpin->setSingleStep(0.1);
    m_audioOffsetSpin->setSuffix(QStringLiteral(" s"));
    m_audioOffsetSpin->setToolTip(
        QStringLiteral("谱面 0:00 对应音乐中的位置。正数跳过前奏，负数延后音乐开始。"));
    addFormRow(audioForm, QStringLiteral("起始偏移"), m_audioOffsetSpin);
    audioLayout->addLayout(audioForm);
    m_audioOffsetHint = mutedLabel(QStringLiteral("谱面 0:00 = 音乐 00:00.000"), audioCard,
                                   QStringLiteral("tiny"));
    audioLayout->addWidget(m_audioOffsetHint);
    layout->addWidget(audioCard);

    // Chart section.
    QVBoxLayout *chartLayout = nullptr;
    QWidget *chartCard = makeSection(QStringLiteral("谱面"), &chartLayout,
                                     QStringLiteral("基础流速影响全谱；每个音符还可单独倍速。"));
    auto *chartForm = new QFormLayout;
    chartForm->setContentsMargins(0, 0, 0, 0);
    chartForm->setSpacing(8);
    chartForm->setFieldGrowthPolicy(QFormLayout::AllNonFixedFieldsGrow);
    m_bpmSpin = new QDoubleSpinBox(chartCard);
    m_bpmSpin->setRange(20.0, 400.0);
    m_bpmSpin->setDecimals(2);
    m_bpmSpin->setSingleStep(1.0);
    m_bpmSpin->setSuffix(QStringLiteral(" BPM"));
    addFormRow(chartForm, QStringLiteral("BPM"), m_bpmSpin);

    auto *speedBox = new QWidget(chartCard);
    auto *speedLayout = new QHBoxLayout(speedBox);
    speedLayout->setContentsMargins(0, 0, 0, 0);
    speedLayout->setSpacing(7);
    m_speedSlider = new QSlider(Qt::Horizontal, speedBox);
    m_speedSlider->setRange(10, 150);
    m_speedSpin = new QDoubleSpinBox(speedBox);
    m_speedSpin->setRange(1.0, 15.0);
    m_speedSpin->setDecimals(1);
    m_speedSpin->setSingleStep(0.1);
    m_speedSpin->setSuffix(QStringLiteral(" ×"));
    m_speedSpin->setFixedWidth(84);
    speedLayout->addWidget(m_speedSlider, 1);
    speedLayout->addWidget(m_speedSpin);
    addFormRow(chartForm, QStringLiteral("基础流速"), speedBox);

    m_endSpin = new QDoubleSpinBox(chartCard);
    m_endSpin->setRange(1.0, 36000.0);
    m_endSpin->setDecimals(3);
    m_endSpin->setSingleStep(0.1);
    m_endSpin->setSuffix(QStringLiteral(" s"));
    m_endSpin->setToolTip(QStringLiteral("谱面结束时间，游玩时到此停止。"));
    addFormRow(chartForm, QStringLiteral("结束时间"), m_endSpin);
    chartLayout->addLayout(chartForm);
    m_endFromAudioButton = new QPushButton(QStringLiteral("使用音乐结束位置"), chartCard);
    m_endFromAudioButton->setObjectName(QStringLiteral("ghost"));
    m_endFromAudioButton->setCursor(Qt::PointingHandCursor);
    chartLayout->addWidget(m_endFromAudioButton);
    m_barCountLabel = mutedLabel(QStringLiteral("共 0 小节"), chartCard, QStringLiteral("tiny"));
    chartLayout->addWidget(m_barCountLabel);
    layout->addWidget(chartCard);

    // Note section.
    QVBoxLayout *noteLayout = nullptr;
    QWidget *noteCard = makeSection(QStringLiteral("音符属性"), &noteLayout,
                                    QStringLiteral("拖动音符改时间与轨道；拖动 Hold 尾部改长度。"));
    m_noteStack = new QStackedWidget(noteCard);
    auto *emptyPage = new QWidget(m_noteStack);
    auto *emptyLayout = new QVBoxLayout(emptyPage);
    emptyLayout->setContentsMargins(0, 10, 0, 10);
    auto *emptyHint = mutedLabel(QStringLiteral("未选择音符\n在左侧画布中点击一个音符"), emptyPage);
    emptyHint->setAlignment(Qt::AlignCenter);
    emptyLayout->addWidget(emptyHint);
    m_noteStack->addWidget(emptyPage);

    auto *editPage = new QWidget(m_noteStack);
    auto *editLayout = new QVBoxLayout(editPage);
    editLayout->setContentsMargins(0, 0, 0, 0);
    editLayout->setSpacing(7);
    m_noteTitle = new QLabel(QStringLiteral("Tap #1"), editPage);
    m_noteTitle->setObjectName(QStringLiteral("accent"));
    editLayout->addWidget(m_noteTitle);

    auto *noteForm = new QFormLayout;
    noteForm->setContentsMargins(0, 0, 0, 0);
    noteForm->setSpacing(7);
    noteForm->setFieldGrowthPolicy(QFormLayout::AllNonFixedFieldsGrow);
    m_noteTypeCombo = new QComboBox(editPage);
    m_noteTypeCombo->addItem(QStringLiteral("Tap（短按）"), int(NoteType::Tap));
    m_noteTypeCombo->addItem(QStringLiteral("Hold（长按）"), int(NoteType::Hold));
    addFormRow(noteForm, QStringLiteral("类型"), m_noteTypeCombo);
    m_noteLaneCombo = new QComboBox(editPage);
    for (int i = 0; i < 4; ++i)
        m_noteLaneCombo->addItem(QStringLiteral("%1 轨").arg(i + 1), i);
    addFormRow(noteForm, QStringLiteral("轨道"), m_noteLaneCombo);
    m_noteTimeSpin = new QDoubleSpinBox(editPage);
    m_noteTimeSpin->setRange(0.0, 36000.0);
    m_noteTimeSpin->setDecimals(3);
    m_noteTimeSpin->setSingleStep(0.01);
    m_noteTimeSpin->setSuffix(QStringLiteral(" s"));
    addFormRow(noteForm, QStringLiteral("时间"), m_noteTimeSpin);
    m_noteDurationSpin = new QDoubleSpinBox(editPage);
    m_noteDurationSpin->setRange(0.05, 36000.0);
    m_noteDurationSpin->setDecimals(3);
    m_noteDurationSpin->setSingleStep(0.05);
    m_noteDurationSpin->setSuffix(QStringLiteral(" s"));
    addFormRow(noteForm, QStringLiteral("长度"), m_noteDurationSpin);

    auto *noteSpeedBox = new QWidget(editPage);
    auto *noteSpeedLayout = new QHBoxLayout(noteSpeedBox);
    noteSpeedLayout->setContentsMargins(0, 0, 0, 0);
    noteSpeedLayout->setSpacing(7);
    m_noteSpeedSlider = new QSlider(Qt::Horizontal, noteSpeedBox);
    m_noteSpeedSlider->setRange(50, 300);
    m_noteSpeedSpin = new QDoubleSpinBox(noteSpeedBox);
    m_noteSpeedSpin->setRange(0.5, 3.0);
    m_noteSpeedSpin->setDecimals(2);
    m_noteSpeedSpin->setSingleStep(0.05);
    m_noteSpeedSpin->setSuffix(QStringLiteral(" ×"));
    m_noteSpeedSpin->setFixedWidth(84);
    noteSpeedLayout->addWidget(m_noteSpeedSlider, 1);
    noteSpeedLayout->addWidget(m_noteSpeedSpin);
    addFormRow(noteForm, QStringLiteral("音符倍速"), noteSpeedBox);
    editLayout->addLayout(noteForm);

    auto *noteButtons = new QHBoxLayout;
    noteButtons->setSpacing(6);
    m_noteAlignButton = new QPushButton(QStringLiteral("对齐播放头"), editPage);
    m_noteAlignButton->setObjectName(QStringLiteral("ghost"));
    m_noteAlignButton->setCursor(Qt::PointingHandCursor);
    m_noteDeleteButton = new QPushButton(QStringLiteral("删除音符"), editPage);
    m_noteDeleteButton->setObjectName(QStringLiteral("danger"));
    m_noteDeleteButton->setCursor(Qt::PointingHandCursor);
    noteButtons->addWidget(m_noteAlignButton, 1);
    noteButtons->addWidget(m_noteDeleteButton, 1);
    editLayout->addLayout(noteButtons);
    editLayout->addStretch();
    m_noteStack->addWidget(editPage);
    noteLayout->addWidget(m_noteStack);
    m_noteCard = noteCard;
    noteCard->setFixedHeight(96);

    // Stats section.
    QVBoxLayout *statsLayout = nullptr;
    QWidget *statsCard = makeSection(QStringLiteral("谱面统计"), &statsLayout);
    auto *grid = new QGridLayout;
    grid->setContentsMargins(0, 0, 0, 0);
    grid->setHorizontalSpacing(12);
    grid->setVerticalSpacing(7);
    auto addStat = [&](int row, int column, const QString &caption, QLabel **valueLabel) {
        auto *captionLabel = mutedLabel(caption, statsCard, QStringLiteral("tiny"));
        auto *value = new QLabel(QStringLiteral("0"), statsCard);
        value->setObjectName(QStringLiteral("value"));
        grid->addWidget(captionLabel, row, column);
        grid->addWidget(value, row + 1, column);
        *valueLabel = value;
    };
    addStat(0, 0, QStringLiteral("Tap"), &m_tapCountLabel);
    addStat(0, 1, QStringLiteral("Hold"), &m_holdCountLabel);
    addStat(2, 0, QStringLiteral("最后音符结束"), &m_lastEndLabel);
    addStat(2, 1, QStringLiteral("平均密度"), &m_densityLabel);
    statsLayout->addLayout(grid);
    layout->addWidget(statsCard);
    layout->addStretch();

    scroll->setWidget(container);
    rightLayout->addWidget(scroll, 1);
    rightLayout->addWidget(noteCard, 0);
    return wrapper;
}

void EditorPage::wireCanvas()
{
    connect(m_canvas, &ChartCanvas::editStarted, this, &EditorPage::pushUndo);
    connect(m_canvas, &ChartCanvas::chartChanged, this, &EditorPage::onChartChanged);
    connect(m_canvas, &ChartCanvas::selectionChanged, this, &EditorPage::onSelectionChanged);
    connect(m_canvas, &ChartCanvas::currentTimeChanged, this, [this](qint64 time) {
        m_timeLabel->setText(formatTimeMs(time, true));
    });
    connect(m_canvas, &ChartCanvas::userSeeked, this, &EditorPage::onUserSeek);
    connect(m_canvas, &ChartCanvas::playPauseRequested, this, &EditorPage::togglePlayback);
    connect(m_canvas, &ChartCanvas::statusMessage, this, &EditorPage::showStatus);
    connect(m_canvas, &ChartCanvas::zoomChanged, this, [this](double zoom) {
        m_zoomLabel->setText(QStringLiteral("%1%").arg(qRound(zoom * 100)));
    });
    connect(m_canvas, &ChartCanvas::toolChanged, this, [this](int tool) {
        if (QAbstractButton *button = m_toolGroup->button(tool))
            button->setChecked(true);
    });
}

void EditorPage::wireInspector()
{
    connect(m_audioButton, &QPushButton::clicked, this, &EditorPage::chooseAudio);
    connect(m_audioClearButton, &QPushButton::clicked, this, &EditorPage::removeAudio);
    connect(m_endFromAudioButton, &QPushButton::clicked, this, &EditorPage::setEndToMusicEnd);
    connect(m_audioOffsetSpin, QOverload<double>::of(&QDoubleSpinBox::valueChanged), this,
            [this](double value) {
                if (m_ignoreInspector || !m_loaded)
                    return;
                const bool wasPlaying = m_playing;
                if (wasPlaying)
                    stopPlayback();
                m_project.audioOffsetMs = qRound64(value * 1000.0);
                m_canvas->refresh();
                updateAudioLabels();
                markDirty();
                if (wasPlaying)
                    startPlayback();
                showStatus(QStringLiteral("音乐偏移已更新。"));
            });

    connect(m_bpmSpin, QOverload<double>::of(&QDoubleSpinBox::valueChanged), this, [this](double value) {
        if (m_ignoreInspector || !m_loaded)
            return;
        pushUndo();
        m_project.chart.bpm = value;
        m_canvas->refresh();
        updateStats();
        markDirty();
    });
    connect(m_speedSpin, QOverload<double>::of(&QDoubleSpinBox::valueChanged), this, [this](double value) {
        if (m_ignoreInspector || !m_loaded)
            return;
        const QSignalBlocker blocker(m_speedSlider);
        m_speedSlider->setValue(qRound(value * 10.0));
        pushUndo();
        m_project.chart.scrollSpeed = value;
        m_canvas->setScrollSpeed(value);
        m_canvas->refresh();
        markDirty();
    });
    connect(m_speedSlider, &QSlider::valueChanged, this, [this](int value) {
        if (m_ignoreInspector || !m_loaded)
            return;
        const double speed = value / 10.0;
        const QSignalBlocker blocker(m_speedSpin);
        m_speedSpin->setValue(speed);
        pushUndo();
        m_project.chart.scrollSpeed = speed;
        m_canvas->setScrollSpeed(speed);
        m_canvas->refresh();
        markDirty();
    });
    connect(m_endSpin, QOverload<double>::of(&QDoubleSpinBox::valueChanged), this, [this](double value) {
        if (m_ignoreInspector || !m_loaded)
            return;
        pushUndo();
        m_project.chart.endTimeMs = qRound64(value * 1000.0);
        m_canvas->refresh();
        updateStats();
        markDirty();
    });

    connect(m_noteTypeCombo, QOverload<int>::of(&QComboBox::currentIndexChanged), this,
            [this](int) { applyNoteChanges(); });
    connect(m_noteLaneCombo, QOverload<int>::of(&QComboBox::currentIndexChanged), this,
            [this](int) { applyNoteChanges(); });
    connect(m_noteTimeSpin, QOverload<double>::of(&QDoubleSpinBox::valueChanged), this,
            [this](double) { applyNoteChanges(); });
    connect(m_noteDurationSpin, QOverload<double>::of(&QDoubleSpinBox::valueChanged), this,
            [this](double) { applyNoteChanges(); });
    connect(m_noteSpeedSpin, QOverload<double>::of(&QDoubleSpinBox::valueChanged), this,
            [this](double value) {
                if (m_ignoreInspector)
                    return;
                const QSignalBlocker blocker(m_noteSpeedSlider);
                m_noteSpeedSlider->setValue(qRound(value * 100.0));
                applyNoteChanges();
            });
    connect(m_noteSpeedSlider, &QSlider::valueChanged, this, [this](int value) {
        if (m_ignoreInspector)
            return;
        const double speed = value / 100.0;
        const QSignalBlocker blocker(m_noteSpeedSpin);
        m_noteSpeedSpin->setValue(speed);
        applyNoteChanges();
    });
    connect(m_noteDeleteButton, &QPushButton::clicked, this, &EditorPage::deleteSelectedNote);
    connect(m_noteAlignButton, &QPushButton::clicked, this, &EditorPage::alignNoteToPlayhead);
}

void EditorPage::resizeEvent(QResizeEvent *event)
{
    QWidget::resizeEvent(event);
}

bool EditorPage::loadProject(const QString &folderPath, QString *error)
{
    if (m_loaded && !maybeSave()) {
        if (error)
            *error = QStringLiteral("已取消打开工程。");
        return false;
    }

    Project loaded;
    QString loadError;
    if (!loaded.load(folderPath, &loadError)) {
        if (error)
            *error = loadError;
        return false;
    }

    stopPlayback();
    m_audio->unload();
    m_waveform = Waveform();
    m_project = loaded;
    m_folderPath = QDir(folderPath).absolutePath();
    m_loaded = true;
    m_autoEndAfterAudio = false;
    m_undoStack.clear();
    m_redoStack.clear();
    m_canvas->setProject(&m_project);
    m_canvas->clearWaveform();
    m_canvas->setTool(ChartCanvas::Tool::Select);
    m_canvas->setZoom(1.0);
    m_canvas->setScrollSpeed(m_project.chart.scrollSpeed);
    m_canvas->setSnapDenominator(4);
    m_canvas->setCurrentTime(0);
    m_nameEdit->setText(m_project.name);
    m_snapCombo->setCurrentIndex(0);
    m_ignoreInspector = true;
    m_bpmSpin->setValue(m_project.chart.bpm);
    m_speedSpin->setValue(m_project.chart.scrollSpeed);
    m_speedSlider->setValue(qRound(m_project.chart.scrollSpeed * 10.0));
    m_endSpin->setValue(m_project.chartEndMs() / 1000.0);
    m_audioOffsetSpin->setValue(m_project.audioOffsetMs / 1000.0);
    m_ignoreInspector = false;

    if (m_project.hasAudio()) {
        QString audioError;
        if (!m_audio->loadFile(m_project.audioFilePath(), &audioError))
            showStatus(audioError);
    }
    loadAudioPreview();
    updateAllControls();
    updateSaveState();
    showStatus(QStringLiteral("已打开工程：%1").arg(m_project.name));
    return true;
}

void EditorPage::shutdown()
{
    stopPlayback();
    if (m_audio)
        m_audio->pause();
}

void EditorPage::unloadProject()
{
    stopPlayback();
    if (m_audio)
        m_audio->unload();
    m_loaded = false;
    m_autoEndAfterAudio = false;
    m_project = Project();
    m_folderPath.clear();
    m_waveform = Waveform();
    m_undoStack.clear();
    m_redoStack.clear();
    if (m_canvas) {
        m_canvas->setProject(nullptr);
        m_canvas->clearWaveform();
        m_canvas->setCurrentTime(0);
    }
    updateSaveState();
    updateUndoButtons();
    updatePlayButton();
}

void EditorPage::updateAllControls()
{
    m_ignoreInspector = true;
    m_nameEdit->setText(m_project.name);
    m_bpmSpin->setValue(m_project.chart.bpm);
    m_speedSpin->setValue(m_project.chart.scrollSpeed);
    m_speedSlider->setValue(qRound(m_project.chart.scrollSpeed * 10.0));
    m_endSpin->setValue(m_project.chart.endTimeMs / 1000.0);
    m_audioOffsetSpin->setValue(m_project.audioOffsetMs / 1000.0);
    m_ignoreInspector = false;
    m_canvas->setScrollSpeed(m_project.chart.scrollSpeed);
    updateAudioLabels();
    updateStats();
    updateNotePanel();
    updateSaveState();
    updateUndoButtons();
    updatePlayButton();
    m_timeLabel->setText(formatTimeMs(m_canvas->currentTime(), true));
}

void EditorPage::updateAudioLabels()
{
    const bool hasPath = !m_project.audioRelativePath.trimmed().isEmpty();
    const bool exists = m_project.hasAudio();
    QString displayName = m_project.audioOriginalName;
    if (displayName.isEmpty() && hasPath)
        displayName = QFileInfo(m_project.audioFilePath()).fileName();

    if (!hasPath) {
        m_audioName->setText(QStringLiteral("未导入音乐"));
        m_audioMeta->setText(QStringLiteral("可导入 MP3、WAV 等文件；WAV 会显示波形。"));
    } else if (!exists) {
        m_audioName->setText(QStringLiteral("音乐文件缺失"));
        m_audioMeta->setText(QStringLiteral("找不到音频文件，请重新导入。"));
    } else {
        m_audioName->setText(displayName);
        QStringList meta;
        if (m_project.audioDurationMs > 0)
            meta << QStringLiteral("时长 %1").arg(formatTimeMs(m_project.audioDurationMs, false));
        else
            meta << QStringLiteral("时长读取中…");
        if (m_waveform.valid) {
            meta << QStringLiteral("%1 kHz").arg(m_waveform.sampleRate / 1000.0, 0, 'f', 1);
            meta << (m_waveform.channels == 1 ? QStringLiteral("单声道")
                                             : QStringLiteral("立体声"));
        }
        m_audioMeta->setText(meta.join(QStringLiteral("  ·  ")));
    }

    m_audioButton->setText(hasPath ? QStringLiteral("更换音乐...") : QStringLiteral("导入音乐..."));
    m_audioClearButton->setEnabled(hasPath);
    if (m_project.audioOffsetMs < 0) {
        const qint64 delay = -m_project.audioOffsetMs;
        m_audioOffsetHint->setText(
            QStringLiteral("音乐将在谱面 %1 开始（延后 %2 秒）")
                .arg(formatTimeMs(delay, true))
                .arg(delay / 1000.0, 0, 'f', 1));
    } else {
        m_audioOffsetHint->setText(
            QStringLiteral("谱面 0:00 = 音乐 %1（跳过前奏）")
                .arg(formatTimeMs(m_project.audioOffsetMs, true)));
    }
    m_endFromAudioButton->setEnabled(m_project.audioDurationMs > 0);
}

void EditorPage::updateStats()
{
    const int taps = m_project.chart.countType(NoteType::Tap);
    const int holds = m_project.chart.countType(NoteType::Hold);
    const int total = m_project.chart.notes.size();
    const qint64 lastEnd = m_project.chart.lastNoteEndMs();
    const double density = m_project.chart.densityPerMinute() / 60.0;

    m_tapCountLabel->setText(QString::number(taps));
    m_holdCountLabel->setText(QString::number(holds));
    m_lastEndLabel->setText(total > 0 ? formatTimeMs(lastEnd, true) : QStringLiteral("--"));
    m_densityLabel->setText(QStringLiteral("%1 /s").arg(density, 0, 'f', 1));
    m_topStats->setText(QStringLiteral("%1 音符  ·  %2").arg(total).arg(formatTimeMs(m_project.chartEndMs(), false)));

    const double measureMs = m_project.chart.beatMs() * 4.0;
    const int bars = measureMs > 0.0
        ? int(std::ceil(double(m_project.chartEndMs()) / measureMs))
        : 0;
    m_barCountLabel->setText(QStringLiteral("共 %1 小节  ·  最后音符 %2")
                                 .arg(bars)
                                 .arg(total > 0 ? formatTimeMs(lastEnd, false)
                                                : QStringLiteral("--")));
    updateNotePanel();
}

void EditorPage::updateNotePanel()
{
    Note *note = m_canvas ? m_canvas->selectedNote() : nullptr;
    if (!m_noteStack)
        return;
    if (m_noteCard)
        m_noteCard->setFixedHeight(note ? 356 : 96);
    m_noteStack->setCurrentIndex(note ? 1 : 0);
    if (!note)
        return;
    m_ignoreInspector = true;
    m_noteTitle->setText(QStringLiteral("%1  #%2   轨道 %3")
                             .arg(note->type == NoteType::Hold ? QStringLiteral("Hold")
                                                               : QStringLiteral("Tap"))
                             .arg(note->id)
                             .arg(note->lane + 1));
    m_noteTypeCombo->setCurrentIndex(note->type == NoteType::Hold ? 1 : 0);
    m_noteLaneCombo->setCurrentIndex(note->lane);
    m_noteTimeSpin->setValue(note->timeMs / 1000.0);
    m_noteDurationSpin->setValue(qMax<qint64>(50, note->durationMs) / 1000.0);
    m_noteDurationSpin->setEnabled(note->type == NoteType::Hold);
    m_noteSpeedSpin->setValue(note->speed);
    m_noteSpeedSlider->setValue(qRound(note->speed * 100.0));
    m_ignoreInspector = false;
}

void EditorPage::updateSaveState()
{
    if (!m_saveState)
        return;
    if (m_project.dirty) {
        m_saveState->setText(QStringLiteral("● 未保存"));
        m_saveState->setStyleSheet(QStringLiteral(
            "color:#FBBF24;background:#2A2110;border:1px solid #5C4716;border-radius:9px;"
            "padding:2px 8px;font-size:11px;"));
    } else {
        m_saveState->setText(QStringLiteral("● 已保存"));
        m_saveState->setStyleSheet(QStringLiteral(
            "color:#8CA0BD;background:#101B2C;border:1px solid #1E2D45;border-radius:9px;"
            "padding:2px 8px;font-size:11px;"));
    }
}

void EditorPage::updateUndoButtons()
{
    if (!m_undoButton)
        return;
    m_undoButton->setEnabled(!m_undoStack.isEmpty());
    m_redoButton->setEnabled(!m_redoStack.isEmpty());
}

void EditorPage::updatePlayButton()
{
    if (!m_previewButton)
        return;
    m_previewButton->setText(m_playing ? QStringLiteral("⏸  暂停") : QStringLiteral("▶  试听"));
    m_previewButton->setObjectName(m_playing ? QStringLiteral("primary")
                                             : QStringLiteral("secondary"));
    m_previewButton->style()->unpolish(m_previewButton);
    m_previewButton->style()->polish(m_previewButton);
}

void EditorPage::markDirty()
{
    if (!m_loaded)
        return;
    m_project.dirty = true;
    updateSaveState();
}

void EditorPage::pushUndo()
{
    if (!m_loaded || m_restoring)
        return;
    m_undoStack.append(m_project.chart);
    while (m_undoStack.size() > 100)
        m_undoStack.removeFirst();
    m_redoStack.clear();
    updateUndoButtons();
}

void EditorPage::undo()
{
    if (m_undoStack.isEmpty())
        return;
    m_redoStack.append(m_project.chart);
    m_project.chart = m_undoStack.takeLast();
    m_restoring = true;
    m_canvas->refresh();
    updateNotePanel();
    updateStats();
    m_restoring = false;
    markDirty();
    updateUndoButtons();
    showStatus(QStringLiteral("已撤销。"));
}

void EditorPage::redo()
{
    if (m_redoStack.isEmpty())
        return;
    m_undoStack.append(m_project.chart);
    m_project.chart = m_redoStack.takeLast();
    m_restoring = true;
    m_canvas->refresh();
    updateNotePanel();
    updateStats();
    m_restoring = false;
    markDirty();
    updateUndoButtons();
    showStatus(QStringLiteral("已重做。"));
}

void EditorPage::showStatus(const QString &message)
{
    if (!m_statusLabel)
        return;
    m_statusLabel->setText(message);
    m_statusLabel->setToolTip(message);
    m_statusTimer->start();
}

void EditorPage::onSelectionChanged(int id)
{
    Q_UNUSED(id);
    updateNotePanel();
}

void EditorPage::onChartChanged()
{
    if (!m_loaded)
        return;
    markDirty();
    updateStats();
    updateNotePanel();
}

void EditorPage::onUserSeek(qint64 timeMs)
{
    m_timeLabel->setText(formatTimeMs(timeMs, true));
    if (!m_playing)
        return;
    if (m_audio && m_audio->isLoaded()) {
        const qint64 target = timeMs + m_project.audioOffsetMs;
        if (target < 0) {
            if (m_audio->isPlaying())
                m_audio->pause();
            m_audioPending = true;
            m_pendingBaseMs = timeMs;
            m_pendingClock.restart();
        } else {
            m_audioPending = false;
            m_audio->seek(target);
            m_audio->play();
        }
    } else {
        m_silentBaseMs = timeMs;
        m_silentClock.restart();
    }
}

void EditorPage::onNameEdited()
{
    if (!m_loaded)
        return;
    QString name = m_nameEdit->text().trimmed();
    if (name.isEmpty())
        name = QStringLiteral("未命名工程");
    if (name == m_project.name) {
        m_nameEdit->setText(name);
        return;
    }
    m_project.name = name;
    m_nameEdit->setText(name);
    markDirty();
    showStatus(QStringLiteral("工程名称已修改，保存后生效。"));
}

void EditorPage::chooseAudio()
{
    if (!m_loaded)
        return;
    const QString file = QFileDialog::getOpenFileName(
        this, QStringLiteral("选择音乐"), QDir::homePath(),
        QStringLiteral("音频文件 (*.mp3 *.wav *.flac *.ogg *.m4a *.aac);;所有文件 (*.*)"));
    if (file.isEmpty())
        return;
    QApplication::setOverrideCursor(Qt::WaitCursor);
    QString error;
    const bool ok = m_project.importAudio(file, &error);
    QApplication::restoreOverrideCursor();
    if (!ok) {
        QMessageBox::warning(this, QStringLiteral("导入失败"), error);
        return;
    }

    m_waveform = Waveform();
    QString audioError;
    m_autoEndAfterAudio = m_project.chart.notes.isEmpty();
    m_audio->loadFile(m_project.audioFilePath(), &audioError);
    loadAudioPreview();

    qint64 knownDuration = m_project.audioDurationMs;
    if (knownDuration <= 0 && m_waveform.valid)
        knownDuration = m_waveform.durationMs;
    if (knownDuration > 0)
        m_project.audioDurationMs = knownDuration;
    if (m_project.chart.notes.isEmpty() && knownDuration > 0)
        m_project.chart.endTimeMs = qMax<qint64>(1000, knownDuration - m_project.audioOffsetMs);

    m_project.audioOffsetMs = 0;
    m_audioOffsetSpin->setValue(0.0);
    m_endSpin->setValue(m_project.chart.endTimeMs / 1000.0);
    m_canvas->refresh();
    updateAudioLabels();
    updateStats();
    markDirty();
    showStatus(QStringLiteral("音乐已导入：%1").arg(QFileInfo(file).fileName()));
}

void EditorPage::importAudio()
{
    chooseAudio();
}

void EditorPage::removeAudio()
{
    if (!m_loaded || m_project.audioRelativePath.isEmpty())
        return;
    const QMessageBox::StandardButton answer =
        QMessageBox::question(this, QStringLiteral("清除音乐"),
                              QStringLiteral("移除工程对当前音乐的引用？\n音频文件仍会保留在工程文件夹中。"),
                              QMessageBox::Yes | QMessageBox::No, QMessageBox::No);
    if (answer != QMessageBox::Yes)
        return;
    stopPlayback();
    m_audio->unload();
    m_project.audioRelativePath.clear();
    m_project.audioOriginalName.clear();
    m_project.audioDurationMs = 0;
    m_project.audioOffsetMs = 0;
    m_waveform = Waveform();
    m_canvas->clearWaveform();
    m_audioOffsetSpin->setValue(0.0);
    m_canvas->refresh();
    updateAudioLabels();
    updateStats();
    markDirty();
    showStatus(QStringLiteral("已清除音乐引用。"));
}

void EditorPage::loadAudioPreview()
{
    m_waveform = Waveform();
    m_canvas->clearWaveform();
    const QString path = m_project.audioFilePath();
    if (path.isEmpty() || !QFileInfo::exists(path)) {
        updateAudioLabels();
        return;
    }

    if (QFileInfo(path).suffix().compare(QStringLiteral("wav"), Qt::CaseInsensitive) == 0) {
        QApplication::setOverrideCursor(Qt::WaitCursor);
        Waveform waveform;
        QString error;
        const bool ok = AudioEngine::computeWaveform(path, &waveform, &error);
        QApplication::restoreOverrideCursor();
        if (ok) {
            m_waveform = waveform;
            m_canvas->setWaveform(m_waveform);
            if (m_project.audioDurationMs <= 0)
                m_project.audioDurationMs = m_waveform.durationMs;
        }
    }
    updateAudioLabels();
}

void EditorPage::setEndToMusicEnd()
{
    if (!m_loaded || m_project.audioDurationMs <= 0) {
        showStatus(QStringLiteral("请先导入音乐。"));
        return;
    }
    pushUndo();
    qint64 end = m_project.audioDurationMs - m_project.audioOffsetMs;
    end = qMax<qint64>(1000, end);
    m_project.chart.endTimeMs = end;
    m_ignoreInspector = true;
    m_endSpin->setValue(end / 1000.0);
    m_ignoreInspector = false;
    m_canvas->refresh();
    updateStats();
    markDirty();
    showStatus(QStringLiteral("谱面结束时间已对齐音乐结尾。"));
}

void EditorPage::applyNoteChanges()
{
    if (m_ignoreInspector || !m_loaded)
        return;
    Note *note = m_canvas->selectedNote();
    if (!note)
        return;
    const int id = note->id;
    pushUndo();
    note = m_project.chart.findNote(id);
    if (!note)
        return;

    const NoteType type = NoteType(m_noteTypeCombo->currentData().toInt());
    const int lane = m_noteLaneCombo->currentData().toInt();
    const qint64 time = qRound64(m_noteTimeSpin->value() * 1000.0);
    const qint64 duration = qRound64(m_noteDurationSpin->value() * 1000.0);
    const double speed = m_noteSpeedSpin->value();

    note->type = type;
    note->lane = qBound(0, lane, 3);
    note->timeMs = qMax<qint64>(0, time);
    note->speed = qBound(0.5, speed, 3.0);
    if (type == NoteType::Hold)
        note->durationMs = qMax<qint64>(50, duration);
    else
        note->durationMs = 0;

    m_project.chart.sortNotes();
    m_ignoreInspector = true;
    m_noteDurationSpin->setEnabled(type == NoteType::Hold);
    if (type == NoteType::Hold && m_noteDurationSpin->value() < 0.05)
        m_noteDurationSpin->setValue(note->durationMs / 1000.0);
    m_ignoreInspector = false;
    m_canvas->refresh();
    updateStats();
    markDirty();
}

void EditorPage::deleteSelectedNote()
{
    const int id = m_canvas->selectedNoteId();
    if (id <= 0)
        return;
    pushUndo();
    m_project.chart.removeNote(id);
    m_canvas->selectNote(-1);
    m_canvas->refresh();
    updateStats();
    markDirty();
    showStatus(QStringLiteral("已删除音符。"));
}

void EditorPage::alignNoteToPlayhead()
{
    Note *note = m_canvas->selectedNote();
    if (!note)
        return;
    const int id = note->id;
    pushUndo();
    note = m_project.chart.findNote(id);
    if (!note)
        return;
    note->timeMs = m_canvas->currentTime();
    m_project.chart.sortNotes();
    m_canvas->refresh();
    updateNotePanel();
    updateStats();
    markDirty();
    showStatus(QStringLiteral("音符已对齐到播放头。"));
}

void EditorPage::togglePlayback()
{
    if (m_playing)
        stopPlayback();
    else
        startPlayback();
}

void EditorPage::startPlayback()
{
    if (!m_loaded)
        return;
    const qint64 end = m_project.chartEndMs();
    if (m_canvas->currentTime() >= end - 5)
        m_canvas->setCurrentTime(0);

    if (m_audio->isLoaded() && m_project.hasAudio()) {
        const qint64 duration = m_audio->duration();
        const qint64 target = m_canvas->currentTime() + m_project.audioOffsetMs;
        if (duration > 0 && target >= duration) {
            showStatus(QStringLiteral("播放头已超出音乐结尾，请向前移动。"));
            return;
        }
        if (target < 0) {
            // 负偏移：谱面先静音前进，音乐在谱面 -offset 处从 0:00 开始。
            m_audioPending = true;
            m_pendingBaseMs = m_canvas->currentTime();
            m_pendingClock.start();
            if (m_audio->isPlaying())
                m_audio->pause();
        } else {
            m_audioPending = false;
            m_audio->seek(target);
            m_audio->play();
        }
    } else {
        m_audioPending = false;
        m_silentBaseMs = m_canvas->currentTime();
        m_silentClock.start();
    }
    m_playing = true;
    m_tickTimer->start();
    updatePlayButton();
    showStatus(QStringLiteral("播放中… 按 Space 暂停。"));
}

void EditorPage::stopPlayback(bool atEnd)
{
    m_tickTimer->stop();
    if (m_audio && m_audio->isPlaying())
        m_audio->pause();
    m_audioPending = false;
    const bool wasPlaying = m_playing;
    m_playing = false;
    updatePlayButton();
    if (atEnd && wasPlaying)
        showStatus(QStringLiteral("播放结束。"));
}

void EditorPage::tickPlayback()
{
    if (!m_playing)
        return;
    const qint64 end = m_project.chartEndMs();
    qint64 time = 0;
    if (m_audio->isLoaded() && m_project.hasAudio()) {
        if (m_audioPending) {
            const qint64 startAt = qMax<qint64>(0, -m_project.audioOffsetMs);
            time = m_pendingBaseMs + m_pendingClock.elapsed();
            if (time < startAt) {
                if (time >= end) {
                    m_canvas->setCurrentTime(end);
                    stopPlayback(true);
                    return;
                }
                m_canvas->setCurrentTime(time);
                return;
            }
            // 静音前奏结束，音乐从 0:00 开始，谱面继续前进。
            m_audioPending = false;
            m_audio->seek(0);
            m_audio->play();
            time = startAt;
        } else {
            const qint64 position = m_audio->position();
            time = position - m_project.audioOffsetMs;
            if (time < 0)
                time = 0;
            if (m_audio->duration() > 0 && position >= m_audio->duration() - 5) {
                m_canvas->setCurrentTime(qMin(end, qMax<qint64>(0, m_audio->duration()
                                                                     - m_project.audioOffsetMs)));
                stopPlayback(true);
                return;
            }
        }
    } else {
        time = m_silentBaseMs + m_silentClock.elapsed();
    }
    if (time >= end) {
        m_canvas->setCurrentTime(end);
        stopPlayback(true);
        return;
    }
    m_canvas->setCurrentTime(time);
}

bool EditorPage::saveProject(bool showFeedback)
{
    if (!m_loaded) {
        if (showFeedback)
            QMessageBox::warning(this, QStringLiteral("保存失败"), QStringLiteral("没有已打开的工程。"));
        return false;
    }
    QString error;
    const QString typedName = m_nameEdit->text().trimmed();
    const QString finalName = typedName.isEmpty() ? QStringLiteral("未命名工程") : typedName;
    if (finalName != m_project.name) {
        m_project.name = finalName;
        m_project.dirty = true;
    }
    if (!m_project.save(&error)) {
        QMessageBox::warning(this, QStringLiteral("保存失败"), error);
        return false;
    }
    m_nameEdit->setText(m_project.name);
    updateSaveState();
    updateStats();
    if (showFeedback)
        showStatus(QStringLiteral("工程已保存：%1").arg(m_project.name));
    return true;
}

bool EditorPage::maybeSave()
{
    if (!m_loaded || !m_project.dirty)
        return true;

    QMessageBox box(this);
    box.setWindowTitle(QStringLiteral("保存工程"));
    box.setIcon(QMessageBox::Question);
    box.setText(QStringLiteral("「%1」有未保存的修改。").arg(m_project.name));
    box.setInformativeText(QStringLiteral("是否保存后再继续？"));
    QPushButton *save = box.addButton(QStringLiteral("保存"), QMessageBox::AcceptRole);
    QPushButton *discard = box.addButton(QStringLiteral("不保存"), QMessageBox::DestructiveRole);
    QPushButton *cancel = box.addButton(QStringLiteral("取消"), QMessageBox::RejectRole);
    box.setDefaultButton(save);
    box.exec();
    if (box.clickedButton() == save)
        return saveProject(false);
    if (box.clickedButton() == discard)
        return true;
    Q_UNUSED(cancel);
    return false;
}

} // namespace rf
