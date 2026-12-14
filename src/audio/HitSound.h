#pragma once

#include <QObject>
#include <QString>

class QSoundEffect;

namespace rf {

// Short, low-latency hit effects. Tap and Hold use different timbres so the
// player can tell which kind of note was hit. Effects are only triggered by
// PlayPage after a successful judgment, never on an empty/missed press.
class HitSoundPlayer : public QObject
{
public:
    explicit HitSoundPlayer(QObject *parent = nullptr);
    ~HitSoundPlayer() override;

    void playTap();
    void playHold();

    QString tapPath() const { return m_tapPath; }
    QString holdPath() const { return m_holdPath; }
    bool isReady() const;

private:
    void load(QSoundEffect *effect, const QString &path);

    QSoundEffect *m_tap = nullptr;
    QSoundEffect *m_hold = nullptr;
    QString m_tapPath;
    QString m_holdPath;
};

} // namespace rf
