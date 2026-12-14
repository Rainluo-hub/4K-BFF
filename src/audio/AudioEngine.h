#pragma once

#include <QObject>
#include <QString>
#include <QVector>

class QMediaPlayer;

namespace rf {

struct Waveform
{
    QVector<float> peaks;
    qint64 durationMs = 0;
    int sampleRate = 0;
    int channels = 0;
    bool valid = false;

    float at(double ratio) const
    {
        if (peaks.isEmpty())
            return 0.0f;
        const double clamped = qBound(0.0, ratio, 0.999999);
        const int index = qBound(0, int(clamped * peaks.size()), peaks.size() - 1);
        return peaks.at(index);
    }
};

class AudioEngine : public QObject
{
    Q_OBJECT
public:
    explicit AudioEngine(QObject *parent = nullptr);
    ~AudioEngine() override;

    bool loadFile(const QString &path, QString *error = nullptr);
    void unload();
    bool isLoaded() const;
    QString filePath() const { return m_filePath; }

    void play();
    void pause();
    void stop();
    void seek(qint64 positionMs);
    bool isPlaying() const;
    qint64 position() const;
    qint64 duration() const;
    int volume() const;
    void setVolume(int volume0To100);

    static bool computeWaveform(const QString &path, Waveform *out, QString *error = nullptr);

signals:
    void positionChanged(qint64 positionMs);
    void durationChanged(qint64 durationMs);
    void playingChanged(bool playing);
    void errorOccurred(const QString &message);
    void mediaFinished();

private:
    QMediaPlayer *m_player = nullptr;
    QString m_filePath;
    bool m_wasPlaying = false;
};

} // namespace rf
