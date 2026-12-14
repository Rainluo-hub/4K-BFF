#include "HitSound.h"

#include <QCoreApplication>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QSoundEffect>
#include <QStandardPaths>
#include <QUrl>
#include <QVector>

#include <cmath>

namespace rf {

namespace {

constexpr int kSampleRate = 44100;
constexpr double kPi = 3.14159265358979323846;

void writeU16(QFile &file, quint16 value)
{
    const unsigned char bytes[2] = {static_cast<unsigned char>(value & 0xFF),
                                    static_cast<unsigned char>((value >> 8) & 0xFF)};
    file.write(reinterpret_cast<const char *>(bytes), 2);
}

void writeU32(QFile &file, quint32 value)
{
    const unsigned char bytes[4] = {static_cast<unsigned char>(value & 0xFF),
                                    static_cast<unsigned char>((value >> 8) & 0xFF),
                                    static_cast<unsigned char>((value >> 16) & 0xFF),
                                    static_cast<unsigned char>((value >> 24) & 0xFF)};
    file.write(reinterpret_cast<const char *>(bytes), 4);
}

QVector<qint16> makeTone(double firstHz, double secondHz, int durationMs,
                         double decay, double noiseAmount, double clickAmount)
{
    const int count = kSampleRate * durationMs / 1000;
    QVector<qint16> samples(count);
    quint32 noiseState = 0x12345678u;
    for (int i = 0; i < count; ++i) {
        const double t = double(i) / double(kSampleRate);
        const double attack = qMin(1.0, t / 0.003);
        const double envelope = attack * std::exp(-decay * t);
        double value = 0.58 * std::sin(2.0 * kPi * firstHz * t)
                     + 0.24 * std::sin(2.0 * kPi * secondHz * t);
        noiseState = noiseState * 1664525u + 1013904223u;
        const double noise = double((noiseState >> 8) & 0xFFFFFF) / double(1 << 24) * 2.0 - 1.0;
        value += noise * noiseAmount;
        if (clickAmount > 0.0 && t < 0.006)
            value += clickAmount * std::sin(2.0 * kPi * 3200.0 * t) * (1.0 - t / 0.006);
        value = qBound(-1.0, value * envelope * 0.82, 1.0);
        samples[i] = qint16(value * 32000.0);
    }
    return samples;
}

bool writeWave(const QString &path, const QVector<qint16> &samples)
{
    const QString temporary = path + QStringLiteral(".tmp");
    QFile file(temporary);
    if (!file.open(QIODevice::WriteOnly | QIODevice::Truncate))
        return false;

    const quint32 dataBytes = quint32(samples.size() * 2);
    file.write("RIFF", 4);
    writeU32(file, 36 + dataBytes);
    file.write("WAVE", 4);
    file.write("fmt ", 4);
    writeU32(file, 16);
    writeU16(file, 1);
    writeU16(file, 1);
    writeU32(file, kSampleRate);
    writeU32(file, kSampleRate * 2);
    writeU16(file, 2);
    writeU16(file, 16);
    file.write("data", 4);
    writeU32(file, dataBytes);
    for (qint16 sample : samples)
        writeU16(file, quint16(sample));

    if (!file.flush()) {
        file.close();
        QFile::remove(temporary);
        return false;
    }
    file.close();
    QFile::remove(path);
    return QFile::rename(temporary, path);
}

QString bundledSound(const QString &fileName)
{
    const QString appDir = QCoreApplication::applicationDirPath();
    const QStringList candidates = {
        appDir + QStringLiteral("/sounds/") + fileName,
        appDir + QStringLiteral("/../assets/sounds/") + fileName,
        appDir + QStringLiteral("/assets/sounds/") + fileName,
    };
    for (const QString &candidate : candidates) {
        const QFileInfo info(candidate);
        if (info.isFile() && info.size() > 44)
            return info.absoluteFilePath();
    }
    return QString();
}

QString generatedSound(const QString &fileName)
{
    QString base = QStandardPaths::writableLocation(QStandardPaths::TempLocation);
    if (base.isEmpty())
        base = QDir::tempPath();
    const QString directory = QDir(base).filePath(QStringLiteral("RhythmForge/sounds"));
    if (!QDir().mkpath(directory))
        return QString();

    const QString path = QDir(directory).filePath(fileName);
    const QFileInfo existing(path);
    if (existing.isFile() && existing.size() > 44)
        return existing.absoluteFilePath();

    QVector<qint16> samples;
    if (fileName == QStringLiteral("tap.wav"))
        samples = makeTone(1350.0, 2050.0, 60, 55.0, 0.20, 0.35);
    else
        samples = makeTone(240.0, 360.0, 170, 16.0, 0.05, 0.15);
    if (!writeWave(path, samples))
        return QString();
    return path;
}

QString soundPath(const QString &fileName)
{
    const QString bundled = bundledSound(fileName);
    return bundled.isEmpty() ? generatedSound(fileName) : bundled;
}

} // namespace

HitSoundPlayer::HitSoundPlayer(QObject *parent)
    : QObject(parent)
    , m_tap(new QSoundEffect(this))
    , m_hold(new QSoundEffect(this))
{
    m_tapPath = soundPath(QStringLiteral("tap.wav"));
    m_holdPath = soundPath(QStringLiteral("hold.wav"));
    load(m_tap, m_tapPath);
    load(m_hold, m_holdPath);
}

HitSoundPlayer::~HitSoundPlayer() = default;

void HitSoundPlayer::load(QSoundEffect *effect, const QString &path)
{
    if (!effect)
        return;
    effect->setVolume(0.65);
    effect->setLoopCount(1);
    if (!path.isEmpty())
        effect->setSource(QUrl::fromLocalFile(path));
}

void HitSoundPlayer::playTap()
{
    if (m_tap && m_tap->status() != QSoundEffect::Error)
        m_tap->play();
}

void HitSoundPlayer::playHold()
{
    if (m_hold && m_hold->status() != QSoundEffect::Error)
        m_hold->play();
}

bool HitSoundPlayer::isReady() const
{
    return m_tap && m_hold && m_tap->status() == QSoundEffect::Ready
        && m_hold->status() == QSoundEffect::Ready;
}

} // namespace rf
