#include "AudioEngine.h"

#include <QFile>
#include <QFileInfo>
#include <QMediaContent>
#include <QMediaPlayer>
#include <QUrl>
#include <QtEndian>

#include <algorithm>
#include <cmath>

namespace rf {

namespace {

quint16 readU16(const QByteArray &data, int offset)
{
    if (offset + 2 > data.size())
        return 0;
    return qFromLittleEndian<quint16>(reinterpret_cast<const uchar *>(data.constData() + offset));
}

quint32 readU32(const QByteArray &data, int offset)
{
    if (offset + 4 > data.size())
        return 0;
    return qFromLittleEndian<quint32>(reinterpret_cast<const uchar *>(data.constData() + offset));
}

float sampleAt(const uchar *data, int bytesPerSample, int format)
{
    if (format == 3 && bytesPerSample == 4) {
        float value = 0.0f;
        memcpy(&value, data, 4);
        return std::isfinite(value) ? std::fabs(value) : 0.0f;
    }
    switch (bytesPerSample) {
    case 1:
        return std::fabs((int(data[0]) - 128) / 128.0f);
    case 2: {
        const qint16 value = qFromLittleEndian<qint16>(data);
        return std::fabs(float(value) / 32768.0f);
    }
    case 3: {
        qint32 value = (qint32(data[2]) << 16) | (qint32(data[1]) << 8) | qint32(data[0]);
        if (value & 0x800000)
            value |= ~0xFFFFFF;
        return std::fabs(float(value) / 8388608.0f);
    }
    case 4: {
        const qint32 value = qFromLittleEndian<qint32>(data);
        return std::fabs(float(value) / 2147483648.0f);
    }
    default:
        return 0.0f;
    }
}

} // namespace

AudioEngine::AudioEngine(QObject *parent)
    : QObject(parent)
    , m_player(new QMediaPlayer(this))
{
    m_player->setVolume(80);
    connect(m_player, &QMediaPlayer::positionChanged, this, &AudioEngine::positionChanged);
    connect(m_player, &QMediaPlayer::durationChanged, this, &AudioEngine::durationChanged);
    connect(m_player, &QMediaPlayer::stateChanged, this, [this](QMediaPlayer::State state) {
        const bool playing = state == QMediaPlayer::PlayingState;
        if (m_wasPlaying != playing) {
            m_wasPlaying = playing;
            emit playingChanged(playing);
        }
    });
    connect(m_player, &QMediaPlayer::mediaStatusChanged, this, [this](QMediaPlayer::MediaStatus status) {
        if (status == QMediaPlayer::EndOfMedia)
            emit mediaFinished();
        else if (status == QMediaPlayer::InvalidMedia)
            emit errorOccurred(QStringLiteral("无法播放该音频文件，请确认格式受支持。"));
    });
    connect(m_player, QOverload<QMediaPlayer::Error>::of(&QMediaPlayer::error), this,
            [this](QMediaPlayer::Error) {
                emit errorOccurred(m_player->errorString());
            });
}

AudioEngine::~AudioEngine()
{
    if (m_player)
        m_player->stop();
}

bool AudioEngine::loadFile(const QString &path, QString *error)
{
    const QFileInfo info(path);
    if (!info.exists() || !info.isFile()) {
        if (error)
            *error = QStringLiteral("音频文件不存在：%1").arg(path);
        return false;
    }
    m_filePath = info.absoluteFilePath();
    m_player->stop();
    m_player->setMedia(QMediaContent(QUrl::fromLocalFile(m_filePath)));
    return true;
}

void AudioEngine::unload()
{
    m_player->stop();
    m_player->setMedia(QMediaContent());
    m_filePath.clear();
}

bool AudioEngine::isLoaded() const
{
    return !m_filePath.isEmpty();
}

void AudioEngine::play()
{
    if (isLoaded())
        m_player->play();
}

void AudioEngine::pause()
{
    m_player->pause();
}

void AudioEngine::stop()
{
    m_player->stop();
}

void AudioEngine::seek(qint64 positionMs)
{
    if (!isLoaded())
        return;
    m_player->setPosition(qMax<qint64>(0, positionMs));
}

bool AudioEngine::isPlaying() const
{
    return m_player->state() == QMediaPlayer::PlayingState;
}

qint64 AudioEngine::position() const
{
    return m_player->position();
}

qint64 AudioEngine::duration() const
{
    return m_player->duration();
}

int AudioEngine::volume() const
{
    return m_player->volume();
}

void AudioEngine::setVolume(int volume0To100)
{
    m_player->setVolume(qBound(0, volume0To100, 100));
}

bool AudioEngine::computeWaveform(const QString &path, Waveform *out, QString *error)
{
    if (!out)
        return false;
    *out = Waveform();

    const QFileInfo info(path);
    if (!info.exists() || !info.isFile()) {
        if (error)
            *error = QStringLiteral("文件不存在。");
        return false;
    }
    if (info.suffix().compare(QStringLiteral("wav"), Qt::CaseInsensitive) != 0
        && info.suffix().compare(QStringLiteral("wave"), Qt::CaseInsensitive) != 0) {
        if (error)
            *error = QStringLiteral("波形预览目前仅支持 WAV 文件。");
        return false;
    }

    QFile file(path);
    if (!file.open(QIODevice::ReadOnly)) {
        if (error)
            *error = QStringLiteral("无法读取音频文件。");
        return false;
    }

    const QByteArray riff = file.read(12);
    if (riff.size() < 12 || riff.left(4) != "RIFF" || riff.mid(8, 4) != "WAVE") {
        if (error)
            *error = QStringLiteral("不是有效的 WAV 文件。");
        return false;
    }

    quint16 format = 0;
    quint16 channels = 0;
    quint16 bitsPerSample = 0;
    quint32 sampleRate = 0;
    quint16 blockAlign = 0;
    qint64 dataOffset = -1;
    qint64 dataSize = 0;
    bool haveFormat = false;

    while (!file.atEnd()) {
        const QByteArray header = file.read(8);
        if (header.size() < 8)
            break;
        const QByteArray id = header.left(4);
        const quint32 size = readU32(header, 4);
        if (id == "fmt ") {
            const QByteArray fmt = file.read(qMin<qint64>(size, 64));
            if (fmt.size() < 16)
                break;
            format = readU16(fmt, 0);
            channels = readU16(fmt, 2);
            sampleRate = readU32(fmt, 4);
            blockAlign = readU16(fmt, 12);
            bitsPerSample = readU16(fmt, 14);
            if (format == 0xFFFE && fmt.size() >= 26)
                format = readU16(fmt, 24);
            haveFormat = true;
            if (size % 2)
                file.seek(file.pos() + 1);
        } else if (id == "data") {
            dataOffset = file.pos();
            dataSize = qMin<qint64>(size, file.size() - dataOffset);
            break;
        } else {
            file.seek(file.pos() + size + (size % 2));
        }
    }

    if (!haveFormat || dataOffset < 0 || channels <= 0 || sampleRate == 0 || blockAlign == 0) {
        if (error)
            *error = QStringLiteral("WAV 文件缺少有效的音频数据。");
        return false;
    }
    if (format != 1 && format != 3) {
        if (error)
            *error = QStringLiteral("暂不支持该 WAV 编码。");
        return false;
    }
    if (bitsPerSample != 8 && bitsPerSample != 16 && bitsPerSample != 24 && bitsPerSample != 32) {
        if (error)
            *error = QStringLiteral("暂不支持 %1 bit 的 WAV。").arg(bitsPerSample);
        return false;
    }

    const int bytesPerSample = bitsPerSample / 8;
    const qint64 totalFrames = dataSize / blockAlign;
    if (totalFrames <= 0) {
        if (error)
            *error = QStringLiteral("WAV 音频为空。");
        return false;
    }

    const int bucketCount = 2400;
    QVector<float> peaks(bucketCount, 0.0f);
    file.seek(dataOffset);

    const qint64 framesPerChunk = qMax<qint64>(1, (1024 * 1024) / blockAlign);
    qint64 frameIndex = 0;
    float globalMax = 0.0f;

    while (frameIndex < totalFrames) {
        const qint64 framesToRead = qMin(framesPerChunk, totalFrames - frameIndex);
        const QByteArray buffer = file.read(framesToRead * blockAlign);
        const qint64 framesRead = buffer.size() / blockAlign;
        if (framesRead <= 0)
            break;

        const uchar *bytes = reinterpret_cast<const uchar *>(buffer.constData());
        for (qint64 i = 0; i < framesRead; ++i) {
            float framePeak = 0.0f;
            for (int channel = 0; channel < channels; ++channel) {
                const int offset = int(i * blockAlign + channel * bytesPerSample);
                if (offset + bytesPerSample <= buffer.size())
                    framePeak = qMax(framePeak, sampleAt(bytes + offset, bytesPerSample, format));
            }
            globalMax = qMax(globalMax, framePeak);
            const qint64 bucket = (frameIndex + i) * bucketCount / totalFrames;
            if (bucket >= 0 && bucket < bucketCount)
                peaks[int(bucket)] = qMax(peaks[int(bucket)], framePeak);
        }
        frameIndex += framesRead;
    }

    if (globalMax <= 0.0001f) {
        if (error)
            *error = QStringLiteral("音频数据为静音。");
        return false;
    }

    for (float &peak : peaks)
        peak = qBound(0.0f, peak / globalMax, 1.0f);

    out->peaks = peaks;
    out->sampleRate = int(sampleRate);
    out->channels = int(channels);
    out->durationMs = totalFrames * 1000 / sampleRate;
    out->valid = true;
    return true;
}

} // namespace rf
