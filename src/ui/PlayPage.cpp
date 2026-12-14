#include "PlayPage.h"
#include "Theme.h"
#include "../audio/AudioEngine.h"
#include "../audio/HitSound.h"

#include <QApplication>
#include <QDialog>
#include <QDialogButtonBox>
#include <QFocusEvent>
#include <QFormLayout>
#include <QFrame>
#include <QGridLayout>
#include <QHBoxLayout>
#include <QKeyEvent>
#include <QLabel>
#include <QLinearGradient>
#include <QMessageBox>
#include <QMouseEvent>
#include <QPainter>
#include <QPushButton>
#include <QResizeEvent>
#include <QSet>
#include <QSettings>
#include <QShowEvent>
#include <QSizePolicy>
#include <QTimer>
#include <QVBoxLayout>

#include <algorithm>
#include <cmath>
#include <functional>

namespace rf {
namespace {

QColor judgmentColor(Judgment judgment)
{
    switch (judgment) {
    case Judgment::Perfect:
        return QColor(QStringLiteral("#22D3EE"));
    case Judgment::Great:
        return QColor(QStringLiteral("#A3E635"));
    case Judgment::Good:
        return QColor(QStringLiteral("#FBBF24"));
    case Judgment::Miss:
        return QColor(QStringLiteral("#FB7185"));
    }
    return QColor(QStringLiteral("#22D3EE"));
}

QString judgmentText(Judgment judgment)
{
    switch (judgment) {
    case Judgment::Perfect:
        return QStringLiteral("PERFECT");
    case Judgment::Great:
        return QStringLiteral("GREAT");
    case Judgment::Good:
        return QStringLiteral("GOOD");
    case Judgment::Miss:
        return QStringLiteral("MISS");
    }
    return QStringLiteral("MISS");
}

class KeyCaptureButton : public QPushButton
{
public:
    explicit KeyCaptureButton(int key, QWidget *parent = nullptr)
        : QPushButton(parent)
        , m_key(key)
    {
        setObjectName(QStringLiteral("secondary"));
        setMinimumHeight(38);
        setCursor(Qt::PointingHandCursor);
        setFocusPolicy(Qt::StrongFocus);
        updateText();
        connect(this, &QPushButton::clicked, this, [this]() { beginCapture(); });
    }

    int key() const { return m_key; }

    void setKey(int key)
    {
        m_key = key;
        m_waiting = false;
        updateText();
    }

    std::function<void(int)> keyChanged;

protected:
    void keyPressEvent(QKeyEvent *event) override
    {
        if (m_waiting) {
            const int key = event->key();
            if (key == Qt::Key_Escape) {
                m_waiting = false;
                updateText();
                event->accept();
                return;
            }
            if (key == Qt::Key_Shift || key == Qt::Key_Control || key == Qt::Key_Alt
                || key == Qt::Key_Meta) {
                event->accept();
                return;
            }
            if (key == Qt::Key_unknown) {
                event->accept();
                return;
            }
            m_key = key;
            m_waiting = false;
            updateText();
            if (keyChanged)
                keyChanged(m_key);
            event->accept();
            return;
        }
        if (event->key() == Qt::Key_Return || event->key() == Qt::Key_Enter
            || event->key() == Qt::Key_Space) {
            beginCapture();
            event->accept();
            return;
        }
        QPushButton::keyPressEvent(event);
    }

    void focusOutEvent(QFocusEvent *event) override
    {
        if (m_waiting) {
            m_waiting = false;
            updateText();
        }
        QPushButton::focusOutEvent(event);
    }

private:
    void beginCapture()
    {
        m_waiting = true;
        setText(QStringLiteral("按下按键…"));
    }

    void updateText()
    {
        const QString name = keyName(m_key);
        setText(name.isEmpty() ? QStringLiteral("未设置") : name);
    }

    int m_key = 0;
    bool m_waiting = false;
};

class PlaySetupDialog : public QDialog
{
public:
    PlaySetupDialog(const QVector<int> &keys, QWidget *parent = nullptr)
        : QDialog(parent)
    {
        setObjectName(QStringLiteral("Page"));
        setWindowTitle(QStringLiteral("游玩设置"));
        setModal(true);
        setMinimumWidth(430);
        auto *root = new QVBoxLayout(this);
        root->setContentsMargins(26, 22, 26, 20);
        root->setSpacing(12);

        auto *title = new QLabel(QStringLiteral("游玩设置"), this);
        title->setObjectName(QStringLiteral("h2"));
        root->addWidget(title);
        auto *hint = new QLabel(
            QStringLiteral("为 4 条轨道设置键盘按键。点击按键框后直接按下新键。\n"
                           "游玩中随时按 ESC 退出，空格键暂停。"),
            this);
        hint->setObjectName(QStringLiteral("muted"));
        hint->setWordWrap(true);
        root->addWidget(hint);

        auto *form = new QFormLayout;
        form->setSpacing(9);
        form->setFieldGrowthPolicy(QFormLayout::AllNonFixedFieldsGrow);
        for (int lane = 0; lane < 4; ++lane) {
            auto *laneLabel = new QLabel(this);
            laneLabel->setTextFormat(Qt::RichText);
            laneLabel->setText(QStringLiteral("<span style='color:%1;'>●</span>&nbsp; 轨道 %2")
                                   .arg(theme::laneColor(lane).name())
                                   .arg(lane + 1));
            auto *button = new KeyCaptureButton(lane < keys.size() ? keys[lane] : 0, this);
            m_buttons.append(button);
            form->addRow(laneLabel, button);
        }
        root->addLayout(form);

        auto *box = new QDialogButtonBox(this);
        auto *reset = box->addButton(QStringLiteral("恢复默认 DFJK"), QDialogButtonBox::ResetRole);
        auto *cancel = box->addButton(QStringLiteral("取消"), QDialogButtonBox::RejectRole);
        auto *start = box->addButton(QStringLiteral("开始游戏"), QDialogButtonBox::AcceptRole);
        connect(reset, &QPushButton::clicked, this, [this]() {
            const QVector<int> defaults = {Qt::Key_D, Qt::Key_F, Qt::Key_J, Qt::Key_K};
            for (int i = 0; i < m_buttons.size() && i < defaults.size(); ++i)
                m_buttons[i]->setKey(defaults[i]);
        });
        connect(cancel, &QPushButton::clicked, this, &QDialog::reject);
        connect(start, &QPushButton::clicked, this, [this]() {
            if (!validate())
                return;
            accept();
        });
        root->addWidget(box);
        setTabOrder(m_buttons[0], m_buttons[1]);
        setTabOrder(m_buttons[1], m_buttons[2]);
        setTabOrder(m_buttons[2], m_buttons[3]);
        setTabOrder(m_buttons[3], start);
        m_buttons[0]->setFocus();
    }

    QVector<int> keys() const
    {
        QVector<int> result;
        for (KeyCaptureButton *button : m_buttons)
            result.append(button->key());
        return result;
    }

private:
    bool validate() const
    {
        QSet<int> seen;
        for (int i = 0; i < m_buttons.size(); ++i) {
            const int key = m_buttons[i]->key();
            if (key <= 0) {
                QMessageBox::warning(const_cast<PlaySetupDialog *>(this), QStringLiteral("键位无效"),
                                     QStringLiteral("轨道 %1 尚未设置按键。").arg(i + 1));
                return false;
            }
            if (seen.contains(key)) {
                QMessageBox::warning(const_cast<PlaySetupDialog *>(this), QStringLiteral("键位冲突"),
                                     QStringLiteral("轨道 %1 的按键与其他轨道重复。").arg(i + 1));
                return false;
            }
            seen.insert(key);
        }
        return true;
    }

    QVector<KeyCaptureButton *> m_buttons;
};

} // namespace

// ---------------------------------------------------------------------------
// PlayField
// ---------------------------------------------------------------------------

PlayField::PlayField(QWidget *parent)
    : QWidget(parent)
{
    setAttribute(Qt::WA_OpaquePaintEvent);
    setFocusPolicy(Qt::NoFocus);
    m_keyLabels = QStringList() << QStringLiteral("D") << QStringLiteral("F")
                                << QStringLiteral("J") << QStringLiteral("K");
}

void PlayField::setProject(const Project *project)
{
    m_project = project;
    update();
}

void PlayField::setPlayhead(qint64 timeMs)
{
    m_timeMs = qMax<qint64>(0, timeMs);
    for (int i = m_effects.size() - 1; i >= 0; --i) {
        if (m_timeMs - m_effects[i].startMs > 600)
            m_effects.removeAt(i);
    }
    update();
}

void PlayField::setKeyLabels(const QStringList &labels)
{
    m_keyLabels = labels;
    while (m_keyLabels.size() < 4)
        m_keyLabels.append(QStringLiteral("—"));
    update();
}

void PlayField::setLaneDown(int lane, bool down)
{
    if (lane < 0 || lane >= 4)
        return;
    if (m_laneDown[lane] == down)
        return;
    m_laneDown[lane] = down;
    update();
}

void PlayField::setCountdown(qint64 milliseconds)
{
    m_countdownMs = qMax<qint64>(0, milliseconds);
    update();
}

void PlayField::setPaused(bool paused)
{
    m_paused = paused;
    update();
}

void PlayField::setFinished(bool finished)
{
    m_finished = finished;
    update();
}

void PlayField::setCombo(int combo)
{
    m_combo = qMax(0, combo);
    update();
}

void PlayField::addJudgment(int lane, Judgment judgment, qint64 atMs)
{
    HitEffect effect;
    effect.lane = qBound(0, lane, 3);
    effect.judgment = judgment;
    effect.startMs = atMs;
    m_effects.append(effect);
    while (m_effects.size() > 36)
        m_effects.removeFirst();
    update();
}

void PlayField::clearEffects()
{
    m_effects.clear();
    update();
}

QRectF PlayField::laneArea() const
{
    qreal width = qMin<qreal>(620.0, this->width() - 96.0);
    if (width < 300.0)
        width = qMax<qreal>(240.0, this->width() - 20.0);
    qreal height = qMax<qreal>(260.0, this->height() - 88.0);
    if (height > this->height() - 16.0)
        height = this->height() - 16.0;
    const qreal left = (this->width() - width) / 2.0;
    return QRectF(left, 14.0, width, height);
}

void PlayField::paintEvent(QPaintEvent *event)
{
    Q_UNUSED(event);
    QPainter painter(this);
    painter.setRenderHint(QPainter::Antialiasing, true);
    drawBackground(painter);

    const QRectF area = laneArea();
    const qreal laneWidth = area.width() / 4.0;
    const qreal judgeY = area.top() + area.height() * 0.82;
    drawGrid(painter, area, laneWidth, judgeY);
    drawNotes(painter, area, laneWidth, judgeY);
    drawHitLine(painter, area, laneWidth, judgeY);
    drawEffects(painter, area, laneWidth, judgeY);
    drawKeyLabels(painter, area, laneWidth, judgeY);
    drawOverlays(painter);
}

void PlayField::drawBackground(QPainter &painter) const
{
    QLinearGradient background(0, 0, 0, height());
    background.setColorAt(0.0, QColor(QStringLiteral("#04070C")));
    background.setColorAt(0.55, QColor(QStringLiteral("#08111D")));
    background.setColorAt(1.0, QColor(QStringLiteral("#04070C")));
    painter.fillRect(rect(), background);

    QRadialGradient haze(QPointF(width() * 0.5, height() * 0.62), width() * 0.72);
    haze.setColorAt(0.0, QColor(34, 211, 238, 24));
    haze.setColorAt(0.5, QColor(244, 114, 182, 9));
    haze.setColorAt(1.0, QColor(0, 0, 0, 0));
    painter.fillRect(rect(), haze);

    const QRectF area = laneArea().adjusted(-10, -1, 10, 1);
    painter.setPen(QPen(QColor(34, 211, 238, 28), 1.0));
    painter.setBrush(QColor(8, 17, 29, 232));
    painter.drawRoundedRect(area, 16, 16);
}

void PlayField::drawGrid(QPainter &painter, const QRectF &area, qreal laneWidth, qreal judgeY) const
{
    if (!m_project)
        return;
    const double scroll = m_project->chart.scrollSpeed;
    const qreal px = 0.075 * scroll;
    const qint64 beatMs = qMax<qint64>(20, qRound64(m_project->chart.beatMs()));

    for (int lane = 0; lane < 4; ++lane) {
        const QRectF laneRect(area.left() + lane * laneWidth, area.top(), laneWidth, area.height());
        painter.fillRect(laneRect, QColor(255, 255, 255, lane % 2 == 0 ? 4 : 8));

        const QColor color = theme::laneColor(lane);
        QLinearGradient laneGlow(0, judgeY - 240, 0, judgeY);
        laneGlow.setColorAt(0.0, QColor(color.red(), color.green(), color.blue(), 0));
        laneGlow.setColorAt(1.0, QColor(color.red(), color.green(), color.blue(), 30));
        painter.fillRect(QRectF(laneRect.left(), judgeY - 240, laneWidth, 240), laneGlow);

        painter.setPen(QPen(QColor(88, 122, 162, 55), 1.0));
        painter.drawLine(QPointF(laneRect.left(), laneRect.top()),
                         QPointF(laneRect.left(), laneRect.bottom()));
    }
    painter.setPen(QPen(QColor(88, 122, 162, 55), 1.0));
    painter.drawLine(QPointF(area.right(), area.top()), QPointF(area.right(), area.bottom()));

    const qint64 firstIndex = qMax<qint64>(0, qint64(std::floor(double(m_timeMs) / beatMs)) - 2);
    const qint64 lookAhead = qint64((judgeY - area.top()) / qMax<qreal>(0.001, px)) + 800;
    painter.setFont(theme::monoFont(8));
    for (qint64 index = firstIndex; index < firstIndex + 512; ++index) {
        const qint64 time = qRound64(double(index) * beatMs);
        if (time > m_timeMs + lookAhead)
            break;
        const qreal y = judgeY - (time - m_timeMs) * px;
        if (y < area.top() || y > judgeY + 1)
            continue;
        const bool measure = index % 4 == 0;
        painter.setPen(QPen(measure ? QColor(116, 156, 205, 72) : QColor(91, 123, 162, 28),
                            measure ? 1.2 : 1.0));
        painter.drawLine(QPointF(area.left(), y), QPointF(area.right(), y));
        if (measure && area.left() > 54) {
            painter.setPen(QColor(140, 175, 215, 75));
            painter.drawText(QRectF(8, y - 8, area.left() - 18, 16),
                             Qt::AlignRight | Qt::AlignVCenter,
                             QString::number(index / 4 + 1));
        }
    }
}

void PlayField::drawNotes(QPainter &painter, const QRectF &area, qreal laneWidth, qreal judgeY) const
{
    if (!m_project)
        return;
    const double scroll = m_project->chart.scrollSpeed;
    const double basePx = 0.075 * scroll;

    for (const Note &note : m_project->chart.notes) {
        const qreal px = basePx * note.speed;
        const qreal headY = judgeY - (note.timeMs - m_timeMs) * px;
        const qreal tailY = judgeY - (note.endMs() - m_timeMs) * px;
        if (note.type == NoteType::Tap && note.timeMs < m_timeMs - 120)
            continue;
        if (note.type == NoteType::Hold && note.endMs() < m_timeMs - 120)
            continue;
        if (note.type == NoteType::Tap && headY > judgeY + 30)
            continue;
        if (note.type == NoteType::Hold && tailY > judgeY + 30)
            continue;

        const qreal x = area.left() + note.lane * laneWidth + 9.0;
        const qreal w = laneWidth - 18.0;
        const QColor color = theme::laneColor(note.lane);

        if (note.type == NoteType::Tap) {
            if (headY < area.top() - 16)
                continue;
            const QRectF head(x, headY - 7.0, w, 14.0);
            painter.setPen(QPen(QColor(color.red(), color.green(), color.blue(), 80), 5.0));
            painter.setBrush(Qt::NoBrush);
            painter.drawRoundedRect(head.adjusted(-2, -2, 2, 2), 7, 7);

            QLinearGradient fill(head.topLeft(), head.bottomLeft());
            fill.setColorAt(0.0, color.lighter(135));
            fill.setColorAt(0.55, color);
            fill.setColorAt(1.0, color.darker(125));
            painter.setPen(QPen(QColor(245, 250, 255, 185), 1.0));
            painter.setBrush(fill);
            painter.drawRoundedRect(head, 4.5, 4.5);
            painter.fillRect(QRectF(x + 4, headY - 1.5, 4, 3), QColor(255, 255, 255, 220));
        } else {
            const qreal top = qMax(tailY, area.top());
            const qreal bottom = qMin(headY, judgeY);
            if (bottom > top + 2.0) {
                QLinearGradient body(0, top, 0, bottom);
                body.setColorAt(0.0, QColor(color.red(), color.green(), color.blue(), 75));
                body.setColorAt(0.7, QColor(color.red(), color.green(), color.blue(), 105));
                body.setColorAt(1.0, QColor(color.red(), color.green(), color.blue(), 150));
                painter.setPen(QPen(QColor(color.red(), color.green(), color.blue(), 185), 1.4));
                painter.setBrush(body);
                painter.drawRoundedRect(QRectF(x + 3, top, w - 6, bottom - top), 5, 5);
            }
            if (tailY >= area.top() && tailY <= judgeY + 4) {
                painter.setPen(QPen(QColor(245, 250, 255, 150), 1.0));
                painter.setBrush(color.darker(115));
                painter.drawRoundedRect(QRectF(x + 3, tailY - 3, w - 6, 6), 3, 3);
            }
            if (headY >= area.top() - 8 && headY <= judgeY + 12) {
                const QRectF head(x, headY - 7.0, w, 14.0);
                QLinearGradient fill(head.topLeft(), head.bottomLeft());
                fill.setColorAt(0.0, color.lighter(140));
                fill.setColorAt(1.0, color.darker(115));
                painter.setPen(QPen(QColor(245, 250, 255, 190), 1.0));
                painter.setBrush(fill);
                painter.drawRoundedRect(head, 4.5, 4.5);
            }
        }

        if (qAbs(note.speed - 1.0) > 0.001 && headY >= area.top() && headY <= judgeY + 16) {
            painter.setFont(theme::monoFont(7));
            painter.setPen(QColor(230, 242, 255, 165));
            painter.drawText(QRectF(x, headY - 23, w, 12), Qt::AlignHCenter | Qt::AlignBottom,
                             QStringLiteral("×%1").arg(note.speed, 0, 'f', 2));
        }
    }
}

void PlayField::drawHitLine(QPainter &painter, const QRectF &area, qreal laneWidth, qreal judgeY) const
{
    for (int lane = 0; lane < 4; ++lane) {
        const qreal left = area.left() + lane * laneWidth;
        const QColor color = theme::laneColor(lane);
        if (m_laneDown[lane]) {
            QLinearGradient pressed(0, area.top(), 0, judgeY);
            pressed.setColorAt(0.0, QColor(color.red(), color.green(), color.blue(), 7));
            pressed.setColorAt(1.0, QColor(color.red(), color.green(), color.blue(), 55));
            painter.fillRect(QRectF(left, area.top(), laneWidth, judgeY - area.top()), pressed);
        }
        painter.fillRect(QRectF(left + 5, judgeY - 10, laneWidth - 10, 20),
                         QColor(color.red(), color.green(), color.blue(), 19));
        painter.fillRect(QRectF(left + 5, judgeY - 2.0, laneWidth - 10, 4.0),
                         QColor(color.red(), color.green(), color.blue(), m_laneDown[lane] ? 245 : 190));
    }
    painter.setPen(QPen(QColor(238, 249, 255, 225), 1.3));
    painter.drawLine(QPointF(area.left(), judgeY), QPointF(area.right(), judgeY));
    painter.setBrush(QColor(QStringLiteral("#22D3EE")));
    painter.setPen(Qt::NoPen);
    painter.drawEllipse(QPointF(area.left(), judgeY), 3.0, 3.0);
    painter.drawEllipse(QPointF(area.right(), judgeY), 3.0, 3.0);
}

void PlayField::drawEffects(QPainter &painter, const QRectF &area, qreal laneWidth,
                            qreal judgeY) const
{
    for (const HitEffect &effect : m_effects) {
        const qint64 age = m_timeMs - effect.startMs;
        if (age < 0 || age > 450)
            continue;
        const qreal progress = age / 450.0;
        const qreal alpha = 1.0 - progress;
        const QColor color = judgmentColor(effect.judgment);
        const qreal centerX = area.left() + (effect.lane + 0.5) * laneWidth;
        const qreal radius = 9.0 + progress * 34.0;
        QColor ring(color);
        ring.setAlphaF(alpha * 0.8);
        painter.setBrush(Qt::NoBrush);
        painter.setPen(QPen(ring, 2.0));
        painter.drawEllipse(QPointF(centerX, judgeY), radius, radius * 0.34);

        QColor textColor(color);
        textColor.setAlphaF(alpha);
        painter.setFont(theme::displayFont(13));
        painter.setPen(textColor);
        const QString text = judgmentText(effect.judgment);
        painter.drawText(QRectF(centerX - laneWidth / 2.0, judgeY - 48 - progress * 18,
                                laneWidth, 22),
                         Qt::AlignCenter, text);
    }
}

void PlayField::drawKeyLabels(QPainter &painter, const QRectF &area, qreal laneWidth,
                              qreal judgeY) const
{
    Q_UNUSED(judgeY);
    const qreal labelY = area.bottom() - 40.0;
    painter.setFont(theme::monoFont(8));
    for (int lane = 0; lane < 4; ++lane) {
        const qreal left = area.left() + lane * laneWidth;
        const QColor color = theme::laneColor(lane);
        painter.setPen(QColor(color.red(), color.green(), color.blue(), 150));
        painter.drawText(QRectF(left, labelY - 14, laneWidth, 12), Qt::AlignCenter,
                         QStringLiteral("0%1").arg(lane + 1));

        const QRectF key(left + 16, labelY, laneWidth - 32, 36);
        painter.setPen(QPen(m_laneDown[lane]
                                ? QColor(color.red(), color.green(), color.blue(), 230)
                                : QColor(42, 64, 94, 220),
                            m_laneDown[lane] ? 1.8 : 1.0));
        painter.setBrush(m_laneDown[lane]
                             ? QColor(color.red(), color.green(), color.blue(), 52)
                             : QColor(13, 24, 40, 235));
        painter.drawRoundedRect(key, 8, 8);

        painter.setFont(theme::monoFont(15));
        painter.setPen(m_laneDown[lane] ? QColor(255, 255, 255, 240) : QColor(205, 220, 240, 210));
        painter.drawText(key, Qt::AlignCenter,
                         lane < m_keyLabels.size() ? m_keyLabels[lane] : QStringLiteral("—"));
        painter.setFont(theme::monoFont(8));
    }
}

void PlayField::drawOverlays(QPainter &painter) const
{
    if (m_project) {
        const qint64 end = qMax<qint64>(1, m_project->chartEndMs());
        const double ratio = qBound(0.0, double(m_timeMs) / double(end), 1.0);
        painter.fillRect(QRectF(0, 0, width(), 3), QColor(34, 211, 238, 28));
        painter.fillRect(QRectF(0, 0, width() * ratio, 3), QColor(QStringLiteral("#22D3EE")));
    }

    if (m_countdownMs > 0) {
        painter.fillRect(rect(), QColor(3, 7, 13, 205));
        const int number = qBound(1, int(std::ceil(m_countdownMs / 800.0)), 3);
        painter.setFont(theme::displayFont(108));
        painter.setPen(QColor(QStringLiteral("#22D3EE")));
        painter.drawText(rect().adjusted(0, -36, 0, -36), Qt::AlignCenter,
                         QString::number(number));
        painter.setFont(theme::displayFont(15));
        painter.setPen(QColor(QStringLiteral("#8CA0BD")));
        painter.drawText(rect().adjusted(0, 128, 0, 128), Qt::AlignCenter,
                         QStringLiteral("R E A D Y"));
        return;
    }

    if (m_paused && !m_finished) {
        painter.fillRect(rect(), QColor(3, 7, 13, 185));
        painter.setFont(theme::displayFont(42));
        painter.setPen(QColor(QStringLiteral("#F4F8FF")));
        painter.drawText(rect().adjusted(0, -24, 0, -24), Qt::AlignCenter,
                         QStringLiteral("已暂停"));
        painter.setFont(theme::displayFont(13));
        painter.setPen(QColor(QStringLiteral("#8CA0BD")));
        painter.drawText(rect().adjusted(0, 56, 0, 56), Qt::AlignCenter,
                         QStringLiteral("SPACE 继续   ·   ESC 退出"));
        return;
    }

    if (m_combo >= 3 && !m_finished) {
        painter.setFont(theme::displayFont(30));
        painter.setPen(QColor(246, 251, 255, 205));
        const QRectF area = laneArea();
        const qreal judgeY = area.top() + area.height() * 0.82;
        painter.drawText(QRectF(area.left(), judgeY - 122, area.width(), 36), Qt::AlignCenter,
                         QString::number(m_combo));
        painter.setFont(theme::displayFont(9));
        painter.setPen(QColor(200, 222, 245, 150));
        painter.drawText(QRectF(area.left(), judgeY - 88, area.width(), 16), Qt::AlignCenter,
                         QStringLiteral("C O M B O"));
    }
}

// ---------------------------------------------------------------------------
// PlayPage
// ---------------------------------------------------------------------------

PlayPage::PlayPage(QWidget *parent)
    : QWidget(parent)
{
    setObjectName(QStringLiteral("Page"));
    setFocusPolicy(Qt::StrongFocus);
    m_audio = new AudioEngine(this);
    m_hitSound = new HitSoundPlayer(this);
    m_tickTimer = new QTimer(this);
    m_tickTimer->setInterval(16);
    buildUi();
    wireAudio();
    connect(m_tickTimer, &QTimer::timeout, this, &PlayPage::tick);
    loadKeySettings();
    applyKeys(m_keys);
}

void PlayPage::buildUi()
{
    auto *root = new QVBoxLayout(this);
    root->setContentsMargins(0, 0, 0, 0);
    root->setSpacing(0);

    auto *top = new QFrame(this);
    top->setObjectName(QStringLiteral("TopBar"));
    top->setFixedHeight(68);
    top->setStyleSheet(QStringLiteral(
        "QFrame#TopBar{background:#080F1A;border-bottom:1px solid #1B2A40;}"));
    auto *topLayout = new QHBoxLayout(top);
    topLayout->setContentsMargins(18, 7, 18, 7);
    topLayout->setSpacing(10);

    auto *back = new QPushButton(QStringLiteral("← 退出"), top);
    back->setObjectName(QStringLiteral("ghost"));
    back->setFixedHeight(32);
    back->setToolTip(QStringLiteral("退出游玩 (ESC)"));
    back->setFocusPolicy(Qt::NoFocus);
    topLayout->addWidget(back);
    connect(back, &QPushButton::clicked, this, [this]() {
        stop();
        emit exitRequested();
    });

    auto *titleBox = new QVBoxLayout;
    titleBox->setSpacing(0);
    auto *mode = new QLabel(QStringLiteral("PLAY 4K"), top);
    mode->setObjectName(QStringLiteral("tiny"));
    mode->setStyleSheet(QStringLiteral("color:#22D3EE;font-weight:700;letter-spacing:2px;"));
    titleBox->addWidget(mode);
    m_songLabel = new QLabel(QStringLiteral("未加载谱面"), top);
    m_songLabel->setObjectName(QStringLiteral("h3"));
    m_songLabel->setMinimumWidth(100);
    m_songLabel->setMaximumWidth(360);
    titleBox->addWidget(m_songLabel);
    m_countsLabel = new QLabel(QStringLiteral("P 0   GR 0   GD 0   MISS 0"), top);
    m_countsLabel->setObjectName(QStringLiteral("tiny"));
    m_countsLabel->setStyleSheet(QStringLiteral("color:#6F84A2;"));
    titleBox->addWidget(m_countsLabel);
    topLayout->addLayout(titleBox);
    topLayout->addStretch();

    auto makeStat = [&](const QString &caption, const QString &color, QLabel **value) {
        auto *box = new QWidget(top);
        auto *layout = new QVBoxLayout(box);
        layout->setContentsMargins(0, 0, 0, 0);
        layout->setSpacing(0);
        auto *captionLabel = new QLabel(caption, box);
        captionLabel->setObjectName(QStringLiteral("tiny"));
        captionLabel->setAlignment(Qt::AlignCenter);
        auto *valueLabel = new QLabel(QStringLiteral("0"), box);
        valueLabel->setAlignment(Qt::AlignCenter);
        valueLabel->setStyleSheet(QStringLiteral(
            "color:%1;font-family:Consolas;font-size:19px;font-weight:700;").arg(color));
        layout->addWidget(captionLabel);
        layout->addWidget(valueLabel);
        *value = valueLabel;
        return box;
    };
    topLayout->addWidget(makeStat(QStringLiteral("SCORE"), QStringLiteral("#F4F8FF"), &m_scoreLabel));
    topLayout->addWidget(makeStat(QStringLiteral("ACCURACY"), QStringLiteral("#A3E635"), &m_accLabel));
    topLayout->addWidget(makeStat(QStringLiteral("COMBO"), QStringLiteral("#F472B6"), &m_comboLabel));

    m_pauseButton = new QPushButton(QStringLiteral("暂停"), top);
    m_pauseButton->setObjectName(QStringLiteral("secondary"));
    m_pauseButton->setFixedSize(64, 32);
    m_pauseButton->setFocusPolicy(Qt::NoFocus);
    m_pauseButton->setToolTip(QStringLiteral("暂停 / 继续 (Space)"));
    topLayout->addWidget(m_pauseButton);
    connect(m_pauseButton, &QPushButton::clicked, this, &PlayPage::togglePause);

    auto *restartButton = new QPushButton(QStringLiteral("↻ 重开"), top);
    restartButton->setObjectName(QStringLiteral("ghost"));
    restartButton->setFixedSize(62, 32);
    restartButton->setFocusPolicy(Qt::NoFocus);
    restartButton->setToolTip(QStringLiteral("重新开始 (R)"));
    topLayout->addWidget(restartButton);
    connect(restartButton, &QPushButton::clicked, this, &PlayPage::restart);

    auto *keysButton = new QPushButton(QStringLiteral("键位"), top);
    keysButton->setObjectName(QStringLiteral("ghost"));
    keysButton->setFixedSize(54, 32);
    keysButton->setFocusPolicy(Qt::NoFocus);
    keysButton->setToolTip(QStringLiteral("修改键位 (F1)"));
    topLayout->addWidget(keysButton);
    connect(keysButton, &QPushButton::clicked, this, &PlayPage::configureKeys);

    auto *exitButton = new QPushButton(QStringLiteral("退出游玩"), top);
    exitButton->setObjectName(QStringLiteral("ghost"));
    exitButton->setFixedSize(86, 32);
    exitButton->setFocusPolicy(Qt::NoFocus);
    topLayout->addWidget(exitButton);
    connect(exitButton, &QPushButton::clicked, this, [this]() {
        stop();
        emit exitRequested();
    });

    root->addWidget(top);
    m_field = new PlayField(this);
    root->addWidget(m_field, 1);

    m_resultOverlay = new QWidget(this);
    m_resultOverlay->setObjectName(QStringLiteral("ResultOverlay"));
    m_resultOverlay->setStyleSheet(QStringLiteral(
        "QWidget#ResultOverlay{background:rgba(3,7,13,228);}"));
    m_resultOverlay->hide();
    auto *overlayLayout = new QVBoxLayout(m_resultOverlay);
    overlayLayout->setContentsMargins(24, 24, 24, 24);
    overlayLayout->addStretch();

    auto *card = new QFrame(m_resultOverlay);
    card->setObjectName(QStringLiteral("Card"));
    card->setFixedWidth(520);
    auto *cardLayout = new QVBoxLayout(card);
    cardLayout->setContentsMargins(34, 26, 34, 28);
    cardLayout->setSpacing(8);

    auto *tag = new QLabel(QStringLiteral("R E S U L T"), card);
    tag->setAlignment(Qt::AlignCenter);
    tag->setStyleSheet(QStringLiteral("color:#22D3EE;font-size:10px;font-weight:700;"));
    cardLayout->addWidget(tag);
    auto *title = new QLabel(QStringLiteral("演奏完成"), card);
    title->setObjectName(QStringLiteral("h1"));
    title->setAlignment(Qt::AlignCenter);
    cardLayout->addWidget(title);

    m_resultRank = new QLabel(QStringLiteral("S"), card);
    m_resultRank->setAlignment(Qt::AlignCenter);
    m_resultRank->setStyleSheet(QStringLiteral(
        "color:#22D3EE;font-family:Consolas;font-size:58px;font-weight:800;"));
    cardLayout->addWidget(m_resultRank);

    m_resultScore = new QLabel(QStringLiteral("0000000"), card);
    m_resultScore->setAlignment(Qt::AlignCenter);
    m_resultScore->setStyleSheet(QStringLiteral(
        "color:#F4F8FF;font-family:Consolas;font-size:28px;font-weight:700;"));
    cardLayout->addWidget(m_resultScore);

    m_resultAccuracy = new QLabel(QStringLiteral("准确率 0.00%   ·   最大连击 0"), card);
    m_resultAccuracy->setAlignment(Qt::AlignCenter);
    m_resultAccuracy->setObjectName(QStringLiteral("muted"));
    cardLayout->addWidget(m_resultAccuracy);

    m_resultDetail = new QLabel(card);
    m_resultDetail->setTextFormat(Qt::RichText);
    m_resultDetail->setAlignment(Qt::AlignCenter);
    m_resultDetail->setWordWrap(true);
    cardLayout->addWidget(m_resultDetail);

    auto *buttonRow = new QHBoxLayout;
    buttonRow->setSpacing(8);
    auto *again = new QPushButton(QStringLiteral("再来一次"), card);
    again->setObjectName(QStringLiteral("primary"));
    again->setFocusPolicy(Qt::NoFocus);
    auto *edit = new QPushButton(QStringLiteral("返回编辑"), card);
    edit->setObjectName(QStringLiteral("secondary"));
    edit->setFocusPolicy(Qt::NoFocus);
    auto *leave = new QPushButton(QStringLiteral("退出"), card);
    leave->setObjectName(QStringLiteral("ghost"));
    leave->setFocusPolicy(Qt::NoFocus);
    buttonRow->addWidget(again);
    buttonRow->addWidget(edit);
    buttonRow->addWidget(leave);
    cardLayout->addSpacing(8);
    cardLayout->addLayout(buttonRow);
    overlayLayout->addWidget(card, 0, Qt::AlignHCenter);
    overlayLayout->addStretch();

    connect(again, &QPushButton::clicked, this, &PlayPage::restart);
    connect(edit, &QPushButton::clicked, this, [this]() {
        stop();
        emit editRequested();
    });
    connect(leave, &QPushButton::clicked, this, [this]() {
        stop();
        emit exitRequested();
    });
}

void PlayPage::wireAudio()
{
    connect(m_audio, &AudioEngine::mediaFinished, this, [this]() {
        if (m_active && m_playing && !m_finished)
            finish();
    });
    connect(m_audio, &AudioEngine::errorOccurred, this, [this](const QString &) {
        if (!m_active)
            return;
        if (m_audioOk) {
            const qint64 now = currentTime();
            m_audioOk = false;
            m_silentBaseMs = now;
            m_silentClock.start();
            m_songLabel->setToolTip(QStringLiteral("音频不可用，已切换为静默计时。"));
        }
    });
}

void PlayPage::start(const Project &project, bool skipSetup)
{
    stop();
    m_project = project;
    m_project.chart.sortNotes();
    m_endTime = qMax<qint64>(1000, m_project.chartEndMs());
    m_songLabel->setText(QStringLiteral("%1  ·  %2 音符  ·  %3")
                             .arg(m_project.name)
                             .arg(m_project.chart.notes.size())
                             .arg(formatTimeMs(m_endTime, false)));
    m_songLabel->setToolTip(m_songLabel->text());

    loadKeySettings();
    if (skipSetup) {
        applyKeys(m_project.chart.keys);
    } else {
        PlaySetupDialog dialog(m_keys, this);
        if (dialog.exec() != QDialog::Accepted) {
            emit exitRequested();
            return;
        }
        applyKeys(dialog.keys());
        saveKeySettings();
    }

    m_resultOverlay->hide();
    m_field->setProject(&m_project);
    resetRuntime();
    m_audioOk = false;
    if (m_project.hasAudio()) {
        m_audio->setVolume(90);
        m_audioOk = m_audio->loadFile(m_project.audioFilePath());
    }

    m_active = true;
    m_playing = false;
    m_paused = false;
    m_finished = false;
    m_audioPending = false;
    m_audioStarted = false;
    m_countdownMs = skipSetup ? 0 : 2400;
    m_silentBaseMs = 0;
    m_wallBaseMs = 0;
    m_wallRunning = false;
    m_wallClock.invalidate();
    m_field->setCountdown(m_countdownMs);
    m_field->setPaused(false);
    m_field->setFinished(false);
    m_field->setPlayhead(0);
    m_frameClock.start();
    m_tickTimer->start();
    updateHud();
    setFocus(Qt::OtherFocusReason);
    if (m_countdownMs <= 0)
        beginPlayback();
    QTimer::singleShot(0, this, [this]() { setFocus(Qt::OtherFocusReason); });
}

void PlayPage::stop()
{
    m_tickTimer->stop();
    if (m_audio)
        m_audio->stop();
    m_active = false;
    m_playing = false;
    m_paused = false;
    m_audioPending = false;
    m_audioStarted = false;
    m_countdownMs = 0;
    m_wallRunning = false;
    if (m_field) {
        m_field->setCountdown(0);
        m_field->setPaused(false);
        for (int lane = 0; lane < 4; ++lane)
            m_field->setLaneDown(lane, false);
    }
}

void PlayPage::resetRuntime()
{
    m_notes.clear();
    for (const Note &note : m_project.chart.notes) {
        RuntimeNote runtime;
        runtime.note = note;
        m_notes.append(runtime);
    }
    std::sort(m_notes.begin(), m_notes.end(), [](const RuntimeNote &a, const RuntimeNote &b) {
        if (a.note.timeMs != b.note.timeMs)
            return a.note.timeMs < b.note.timeMs;
        return a.note.lane < b.note.lane;
    });

    m_perfect = 0;
    m_great = 0;
    m_good = 0;
    m_miss = 0;
    m_combo = 0;
    m_maxCombo = 0;
    m_judged = 0;
    m_weighted = 0;
    m_score = 0;
    m_field->setProject(&m_project);
    m_field->setKeyLabels([this]() {
        QStringList labels;
        for (int key : m_keys)
            labels << keyName(key);
        return labels;
    }());
    m_field->clearEffects();
    m_field->setCombo(0);
    m_field->setPlayhead(0);
    m_field->setCountdown(0);
    m_field->setPaused(false);
    m_field->setFinished(false);
    for (int lane = 0; lane < 4; ++lane)
        m_field->setLaneDown(lane, false);
}

void PlayPage::beginPlayback()
{
    m_playing = true;
    m_countdownMs = 0;
    m_field->setCountdown(0);
    m_wallBaseMs = 0;
    m_wallClock.start();
    m_wallRunning = true;
    m_audioPending = false;
    m_audioStarted = false;
    if (m_audioOk && m_audio && m_audio->isLoaded()) {
        if (m_project.audioOffsetMs < 0) {
            // 负偏移：谱面先静音下落，音乐在谱面 -offset 处从 0:00 开始。
            m_audioPending = true;
            m_audioStartChartMs = -m_project.audioOffsetMs;
            m_audio->seek(0);
        } else {
            m_audio->seek(m_project.audioOffsetMs);
            m_audio->play();
            m_audioStarted = true;
        }
    } else {
        m_silentBaseMs = 0;
        m_silentClock.start();
    }
    m_frameClock.restart();
}

void PlayPage::restart()
{
    if (!m_active)
        return;
    m_tickTimer->stop();
    if (m_audio)
        m_audio->stop();
    m_resultOverlay->hide();
    resetRuntime();
    m_playing = false;
    m_paused = false;
    m_finished = false;
    m_audioPending = false;
    m_audioStarted = false;
    m_countdownMs = 2400;
    m_silentBaseMs = 0;
    m_wallBaseMs = 0;
    m_wallRunning = false;
    m_wallClock.invalidate();
    m_field->setCountdown(m_countdownMs);
    m_field->setPaused(false);
    m_field->setFinished(false);
    m_field->setPlayhead(0);
    m_frameClock.start();
    m_tickTimer->start();
    updateHud();
    setFocus(Qt::OtherFocusReason);
}

void PlayPage::togglePause()
{
    if (!m_active || m_finished || m_countdownMs > 0)
        return;
    if (!m_paused) {
        if (!m_playing)
            return;
        if (!m_audioOk || !m_audio || !m_audio->isLoaded()) {
            const qint64 now = currentTime();
            m_silentBaseMs = now;
            m_silentClock.invalidate();
        }
        m_paused = true;
        m_wallBaseMs = currentTime();
        m_wallRunning = false;
        if (m_audio && m_audio->isPlaying())
            m_audio->pause();
        m_tickTimer->stop();
        m_field->setPaused(true);
        for (int lane = 0; lane < 4; ++lane)
            m_field->setLaneDown(lane, false);
        m_pauseButton->setText(QStringLiteral("继续"));
    } else {
        m_paused = false;
        m_wallClock.start();
        m_wallRunning = true;
        if (m_audioOk && m_audio && m_audio->isLoaded() && !m_audioPending) {
            m_audio->play();
        } else if (!m_audioOk || !m_audio || !m_audio->isLoaded()) {
            m_silentClock.restart();
        }
        m_frameClock.restart();
        m_field->setPaused(false);
        m_tickTimer->start();
        m_pauseButton->setText(QStringLiteral("暂停"));
        setFocus(Qt::OtherFocusReason);
    }
}

void PlayPage::tick()
{
    if (!m_active || m_paused || m_finished)
        return;
    const qint64 delta = m_frameClock.restart();
    if (m_countdownMs > 0) {
        m_countdownMs -= delta;
        if (m_countdownMs <= 0)
            beginPlayback();
        else
            m_field->setCountdown(m_countdownMs);
        m_field->setPlayhead(0);
        return;
    }
    if (!m_playing)
        return;

    if (m_audioPending && m_audio && m_audio->isLoaded()) {
        if (currentTime() >= m_audioStartChartMs) {
            m_audioPending = false;
            m_audioStarted = true;
            m_audio->seek(0);
            m_audio->play();
        }
    }

    const qint64 now = currentTime();
    if (now >= m_endTime) {
        m_field->setPlayhead(m_endTime);
        finish();
        return;
    }
    if (m_audioOk && m_audio && m_audio->duration() > 0
        && m_audio->position() >= m_audio->duration() - 5) {
        finish();
        return;
    }
    processMisses(now);
    m_field->setPlayhead(now);
    updateHud();
}

void PlayPage::finish()
{
    if (m_finished)
        return;
    const qint64 finalTime = m_playing ? qMin(m_endTime, currentTime()) : m_endTime;
    m_finished = true;
    m_playing = false;
    m_paused = false;
    m_audioPending = false;
    m_audioStarted = false;
    m_tickTimer->stop();
    m_wallBaseMs = finalTime;
    m_wallRunning = false;
    if (m_audio)
        m_audio->stop();
    for (RuntimeNote &runtime : m_notes) {
        if (!runtime.hit && !runtime.missed) {
            runtime.missed = true;
            ++m_miss;
            ++m_judged;
        }
    }
    m_combo = 0;
    m_field->setPlayhead(finalTime);
    m_field->setCombo(0);
    m_field->setPaused(false);
    m_field->setFinished(true);
    for (int lane = 0; lane < 4; ++lane)
        m_field->setLaneDown(lane, false);
    m_pauseButton->setText(QStringLiteral("暂停"));
    updateHud();
    showResult();
}

void PlayPage::processMisses(qint64 nowMs)
{
    for (RuntimeNote &runtime : m_notes) {
        if (runtime.note.timeMs > nowMs)
            break;
        if (runtime.hit || runtime.missed)
            continue;
        if (nowMs > runtime.note.timeMs + 130) {
            runtime.missed = true;
            ++m_miss;
            ++m_judged;
            m_combo = 0;
            m_field->setCombo(0);
            m_field->addJudgment(runtime.note.lane, Judgment::Miss, nowMs);
        }
    }
}

void PlayPage::handleLanePressed(int lane)
{
    if (!m_active || !m_playing || m_paused || m_finished || m_countdownMs > 0)
        return;
    m_field->setLaneDown(lane, true);
    const qint64 now = currentTime();
    RuntimeNote *best = nullptr;
    qint64 bestDelta = 999999;
    for (RuntimeNote &runtime : m_notes) {
        if (runtime.note.lane != lane || runtime.hit || runtime.missed)
            continue;
        if (runtime.note.timeMs > now + 130)
            break;
        const qint64 delta = qAbs(runtime.note.timeMs - now);
        if (delta <= 130 && delta < bestDelta) {
            bestDelta = delta;
            best = &runtime;
        }
    }
    if (best)
        judgeHit(*best, now);
}

void PlayPage::handleLaneReleased(int lane)
{
    if (m_field)
        m_field->setLaneDown(lane, false);
}

void PlayPage::judgeHit(RuntimeNote &runtime, qint64 nowMs)
{
    const qint64 delta = qAbs(runtime.note.timeMs - nowMs);
    Judgment judgment;
    int weight = 0;
    if (delta <= 45) {
        judgment = Judgment::Perfect;
        weight = 100;
        ++m_perfect;
    } else if (delta <= 85) {
        judgment = Judgment::Great;
        weight = 70;
        ++m_great;
    } else {
        judgment = Judgment::Good;
        weight = 40;
        ++m_good;
    }
    runtime.hit = true;
    if (m_hitSound) {
        if (runtime.note.type == NoteType::Hold)
            m_hitSound->playHold();
        else
            m_hitSound->playTap();
    }
    ++m_judged;
    ++m_combo;
    m_maxCombo = qMax(m_maxCombo, m_combo);
    m_weighted += weight;
    m_field->addJudgment(runtime.note.lane, judgment, nowMs);
    m_field->setCombo(m_combo);
    updateHud();
}

void PlayPage::updateHud()
{
    const int total = m_notes.size();
    const double accuracy = total > 0 ? 100.0 * double(m_weighted) / (double(total) * 100.0) : 0.0;
    m_score = qRound64(accuracy * 10000.0);
    m_scoreLabel->setText(QStringLiteral("%1").arg(m_score, 7, 10, QLatin1Char('0')));
    m_accLabel->setText(QStringLiteral("%1%").arg(accuracy, 0, 'f', 2));
    m_comboLabel->setText(QString::number(m_combo));
    m_countsLabel->setText(QStringLiteral("P %1   GR %2   GD %3   MISS %4")
                               .arg(m_perfect)
                               .arg(m_great)
                               .arg(m_good)
                               .arg(m_miss));
    m_field->setCombo(m_combo);
    if (!m_finished)
        m_pauseButton->setText(m_paused ? QStringLiteral("继续") : QStringLiteral("暂停"));
}

void PlayPage::showResult()
{
    const int total = m_notes.size();
    const double accuracy = total > 0 ? 100.0 * double(m_weighted) / (double(total) * 100.0) : 0.0;
    QString rank = QStringLiteral("—");
    QString color = QStringLiteral("#8CA0BD");
    if (total > 0) {
        if (accuracy >= 99.0) {
            rank = QStringLiteral("S+");
            color = QStringLiteral("#FBBF24");
        } else if (accuracy >= 95.0) {
            rank = QStringLiteral("S");
            color = QStringLiteral("#22D3EE");
        } else if (accuracy >= 90.0) {
            rank = QStringLiteral("A");
            color = QStringLiteral("#A3E635");
        } else if (accuracy >= 80.0) {
            rank = QStringLiteral("B");
            color = QStringLiteral("#F472B6");
        } else if (accuracy >= 70.0) {
            rank = QStringLiteral("C");
            color = QStringLiteral("#C7D5E8");
        } else {
            rank = QStringLiteral("D");
            color = QStringLiteral("#FB7185");
        }
    }
    m_resultRank->setText(rank);
    m_resultRank->setStyleSheet(QStringLiteral(
        "color:%1;font-family:Consolas;font-size:58px;font-weight:800;").arg(color));
    m_resultScore->setText(QStringLiteral("%1").arg(m_score, 7, 10, QLatin1Char('0')));
    m_resultAccuracy->setText(QStringLiteral("准确率 %1%   ·   最大连击 %2")
                                  .arg(accuracy, 0, 'f', 2)
                                  .arg(m_maxCombo));
    m_resultDetail->setText(
        QStringLiteral("<span style='color:#22D3EE;'>PERFECT %1</span>&nbsp;&nbsp; "
                       "<span style='color:#A3E635;'>GREAT %2</span>&nbsp;&nbsp; "
                       "<span style='color:#FBBF24;'>GOOD %3</span>&nbsp;&nbsp; "
                       "<span style='color:#FB7185;'>MISS %4</span>")
            .arg(m_perfect)
            .arg(m_great)
            .arg(m_good)
            .arg(m_miss));
    m_resultOverlay->setGeometry(rect());
    m_resultOverlay->show();
    m_resultOverlay->raise();
    setFocus(Qt::OtherFocusReason);
}

void PlayPage::applyKeys(const QVector<int> &keys)
{
    m_keys = keys;
    if (m_keys.size() != 4) {
        m_keys = {Qt::Key_D, Qt::Key_F, Qt::Key_J, Qt::Key_K};
    }
    QStringList labels;
    for (int key : m_keys) {
        const QString name = keyName(key);
        labels << (name.isEmpty() ? QStringLiteral("—") : name);
    }
    if (m_field)
        m_field->setKeyLabels(labels);
}

void PlayPage::configureKeys()
{
    if (!m_active || m_finished || m_countdownMs > 0)
        return;
    const bool wasPlaying = m_playing && !m_paused;
    if (wasPlaying)
        togglePause();
    PlaySetupDialog dialog(m_keys, this);
    if (dialog.exec() == QDialog::Accepted) {
        applyKeys(dialog.keys());
        saveKeySettings();
    }
    if (wasPlaying && m_paused)
        togglePause();
    setFocus(Qt::OtherFocusReason);
}

void PlayPage::loadKeySettings()
{
    QSettings settings;
    const QVariantList stored = settings.value(QStringLiteral("play/keys")).toList();
    QVector<int> keys;
    for (const QVariant &value : stored) {
        const int key = value.toInt();
        if (key > 0)
            keys.append(key);
    }
    auto validKeys = [](const QVector<int> &list) {
        if (list.size() != 4)
            return false;
        QSet<int> seen;
        for (int key : list) {
            if (seen.contains(key))
                return false;
            seen.insert(key);
        }
        return true;
    };
    if (!validKeys(keys))
        keys = m_project.chart.keys;
    if (!validKeys(keys))
        keys = QVector<int>{Qt::Key_D, Qt::Key_F, Qt::Key_J, Qt::Key_K};
    m_keys = keys;
}

void PlayPage::saveKeySettings() const
{
    QVariantList stored;
    for (int key : m_keys)
        stored.append(key);
    QSettings settings;
    settings.setValue(QStringLiteral("play/keys"), stored);
    settings.sync();
}

qint64 PlayPage::currentTime() const
{
    qint64 wall = m_wallBaseMs;
    if (m_wallRunning && m_wallClock.isValid())
        wall += m_wallClock.elapsed();
    qint64 audio = -1;
    if (m_audioStarted && m_audioOk && m_audio && m_audio->isLoaded())
        audio = m_audio->position() - m_project.audioOffsetMs;
    // 音频设备不可用或缓冲停顿时，用单调时钟兜底，保证谱面继续下落。
    return qMax<qint64>(0, qMax(audio, wall));
}

void PlayPage::keyPressEvent(QKeyEvent *event)
{
    if (event->isAutoRepeat()) {
        event->ignore();
        return;
    }
    switch (event->key()) {
    case Qt::Key_Escape:
        stop();
        emit exitRequested();
        return;
    case Qt::Key_Space:
        if (m_finished)
            restart();
        else
            togglePause();
        return;
    case Qt::Key_R:
        if (m_active && !m_finished)
            restart();
        return;
    case Qt::Key_F1:
        configureKeys();
        return;
    default:
        break;
    }
    if (m_active && !m_finished && !m_paused && m_countdownMs <= 0) {
        const int lane = m_keys.indexOf(event->key());
        if (lane >= 0) {
            handleLanePressed(lane);
            return;
        }
    }
    QWidget::keyPressEvent(event);
}

void PlayPage::keyReleaseEvent(QKeyEvent *event)
{
    if (event->isAutoRepeat()) {
        event->ignore();
        return;
    }
    const int lane = m_keys.indexOf(event->key());
    if (lane >= 0) {
        handleLaneReleased(lane);
        return;
    }
    QWidget::keyReleaseEvent(event);
}

void PlayPage::resizeEvent(QResizeEvent *event)
{
    QWidget::resizeEvent(event);
    if (m_resultOverlay)
        m_resultOverlay->setGeometry(rect());
}

void PlayPage::showEvent(QShowEvent *event)
{
    QWidget::showEvent(event);
    if (m_resultOverlay)
        m_resultOverlay->setGeometry(rect());
    setFocus(Qt::OtherFocusReason);
}

void PlayPage::mousePressEvent(QMouseEvent *event)
{
    setFocus(Qt::MouseFocusReason);
    QWidget::mousePressEvent(event);
}

} // namespace rf

