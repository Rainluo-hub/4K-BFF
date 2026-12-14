#include "Models.h"

#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonValue>
#include <QKeySequence>
#include <QSaveFile>
#include <algorithm>
#include <cmath>

namespace rf {

namespace {

const QString kProjectFormat = QStringLiteral("RhythmForgeProject");
const int kProjectVersion = 1;
const QVector<int> kDefaultKeys{68, 70, 74, 75}; // D F J K

qint64 jsonInt64(const QJsonValue &value, qint64 fallback)
{
    if (value.isDouble())
        return static_cast<qint64>(std::llround(value.toDouble()));
    if (value.isString())
        return value.toString().toLongLong();
    return fallback;
}

double jsonDouble(const QJsonValue &value, double fallback)
{
    if (value.isDouble())
        return value.toDouble();
    if (value.isString())
        return value.toString().toDouble();
    return fallback;
}

QString cleanDisplayName(const QString &name)
{
    const QString trimmed = name.trimmed();
    return trimmed.isEmpty() ? QStringLiteral("未命名工程") : trimmed;
}

} // namespace

QString noteTypeToString(NoteType type)
{
    return type == NoteType::Hold ? QStringLiteral("hold") : QStringLiteral("tap");
}

NoteType noteTypeFromString(const QString &text)
{
    return text.compare(QStringLiteral("hold"), Qt::CaseInsensitive) == 0 ? NoteType::Hold
                                                                         : NoteType::Tap;
}

void Chart::sortNotes()
{
    std::stable_sort(notes.begin(), notes.end(), [](const Note &a, const Note &b) {
        if (a.timeMs != b.timeMs)
            return a.timeMs < b.timeMs;
        if (a.lane != b.lane)
            return a.lane < b.lane;
        return a.id < b.id;
    });
}

Note *Chart::findNote(int id)
{
    for (Note &note : notes) {
        if (note.id == id)
            return &note;
    }
    return nullptr;
}

const Note *Chart::findNote(int id) const
{
    for (const Note &note : notes) {
        if (note.id == id)
            return &note;
    }
    return nullptr;
}

Note *Chart::noteAt(int index)
{
    return index >= 0 && index < notes.size() ? &notes[index] : nullptr;
}

int Chart::indexOfNote(int id) const
{
    for (int i = 0; i < notes.size(); ++i) {
        if (notes.at(i).id == id)
            return i;
    }
    return -1;
}

int Chart::addNote(const Note &source)
{
    Note note = source;
    if (note.id <= 0) {
        note.id = nextId++;
    } else {
        nextId = qMax(nextId, note.id + 1);
    }
    if (note.speed <= 0.0)
        note.speed = 1.0;
    if (note.lane < 0 || note.lane > 3)
        note.lane = 0;
    if (note.timeMs < 0)
        note.timeMs = 0;
    if (note.type == NoteType::Hold)
        note.durationMs = qMax<qint64>(50, note.durationMs);
    else
        note.durationMs = 0;
    notes.push_back(note);
    sortNotes();
    return note.id;
}

bool Chart::removeNote(int id)
{
    for (int i = 0; i < notes.size(); ++i) {
        if (notes.at(i).id == id) {
            notes.removeAt(i);
            return true;
        }
    }
    return false;
}

qint64 Chart::lastNoteEndMs() const
{
    qint64 result = 0;
    for (const Note &note : notes)
        result = qMax(result, note.endMs());
    return result;
}

qint64 Chart::snapTime(qint64 timeMs, int denominator) const
{
    if (denominator <= 0)
        return qMax<qint64>(0, timeMs);
    const double step = beatMs() * 4.0 / double(denominator);
    if (step < 1.0)
        return qMax<qint64>(0, timeMs);
    return qMax<qint64>(0, static_cast<qint64>(std::llround(double(timeMs) / step) * step));
}

int Chart::countType(NoteType type) const
{
    int count = 0;
    for (const Note &note : notes) {
        if (note.type == type)
            ++count;
    }
    return count;
}

double Chart::densityPerMinute() const
{
    if (notes.isEmpty())
        return 0.0;
    const double seconds = double(qMax<qint64>(1000, lastNoteEndMs())) / 1000.0;
    return double(notes.size()) * 60.0 / seconds;
}

QString Project::audioFilePath() const
{
    if (audioRelativePath.trimmed().isEmpty())
        return QString();
    return QDir(folderPath).filePath(QDir::fromNativeSeparators(audioRelativePath));
}

bool Project::hasAudio() const
{
    const QString path = audioFilePath();
    return !path.isEmpty() && QFileInfo::exists(path);
}

qint64 Project::chartEndMs() const
{
    return qMax<qint64>(1000, chart.endTimeMs);
}

qint64 Project::audioEndChartMs() const
{
    if (audioDurationMs <= 0)
        return 0;
    return qMax<qint64>(0, audioDurationMs - audioOffsetMs);
}

bool Project::load(const QString &folder, QString *error)
{
    const QString jsonPath = QDir(folder).filePath(QStringLiteral("project.json"));
    QFile file(jsonPath);
    if (!file.open(QIODevice::ReadOnly)) {
        if (error)
            *error = QStringLiteral("无法打开工程文件：%1").arg(jsonPath);
        return false;
    }

    QJsonParseError parseError{};
    const QJsonDocument document = QJsonDocument::fromJson(file.readAll(), &parseError);
    if (parseError.error != QJsonParseError::NoError || !document.isObject()) {
        if (error)
            *error = QStringLiteral("工程文件格式错误：%1").arg(parseError.errorString());
        return false;
    }

    Project loaded;
    if (!Project::fromJson(document.object(), &loaded, error))
        return false;
    loaded.folderPath = QDir(folder).absolutePath();
    loaded.dirty = false;
    *this = loaded;
    return true;
}

bool Project::save(QString *error)
{
    if (folderPath.trimmed().isEmpty()) {
        if (error)
            *error = QStringLiteral("工程目录无效。");
        return false;
    }

    QDir dir(folderPath);
    if (!dir.exists() && !dir.mkpath(QStringLiteral("."))) {
        if (error)
            *error = QStringLiteral("无法创建工程目录：%1").arg(folderPath);
        return false;
    }

    normalize();
    updatedAt = QDateTime::currentDateTime();
    const QString jsonPath = dir.filePath(QStringLiteral("project.json"));
    QSaveFile file(jsonPath);
    if (!file.open(QIODevice::WriteOnly)) {
        if (error)
            *error = QStringLiteral("无法写入工程文件：%1").arg(jsonPath);
        return false;
    }

    const QByteArray data = QJsonDocument(toJson()).toJson(QJsonDocument::Indented);
    if (file.write(data) != data.size()) {
        if (error)
            *error = QStringLiteral("写入工程文件失败。");
        file.cancelWriting();
        return false;
    }
    if (!file.commit()) {
        if (error)
            *error = QStringLiteral("保存工程文件失败：%1").arg(file.errorString());
        return false;
    }

    dirty = false;
    return true;
}

bool Project::importAudio(const QString &sourceFile, QString *error)
{
    const QFileInfo sourceInfo(sourceFile);
    if (!sourceInfo.exists() || !sourceInfo.isFile()) {
        if (error)
            *error = QStringLiteral("音乐文件不存在：%1").arg(sourceFile);
        return false;
    }

    const QString audioDirPath = QDir(folderPath).filePath(QStringLiteral("audio"));
    QDir audioDir(audioDirPath);
    if (!audioDir.exists() && !audioDir.mkpath(QStringLiteral("."))) {
        if (error)
            *error = QStringLiteral("无法创建音乐目录：%1").arg(audioDirPath);
        return false;
    }

    QString targetPath = QDir(audioDirPath).filePath(safeFileName(sourceInfo.fileName()));
    int suffix = 2;
    while (QFileInfo::exists(targetPath)
           && QFileInfo(targetPath).canonicalFilePath() != sourceInfo.canonicalFilePath()) {
        const QString base = sourceInfo.completeBaseName() + QStringLiteral("-%1").arg(suffix++);
        targetPath = QDir(audioDirPath).filePath(safeFileName(base + QLatin1Char('.')
                                                              + sourceInfo.suffix()));
    }

    if (sourceInfo.canonicalFilePath() != QFileInfo(targetPath).canonicalFilePath()) {
        if (QFileInfo::exists(targetPath) && !QFile::remove(targetPath)) {
            if (error)
                *error = QStringLiteral("无法覆盖已有的音乐文件：%1").arg(targetPath);
            return false;
        }
        if (!QFile::copy(sourceFile, targetPath)) {
            if (error)
                *error = QStringLiteral("复制音乐文件失败：%1").arg(targetPath);
            return false;
        }
    }

    const QString oldPath = audioFilePath();
    audioRelativePath = QDir(folderPath).relativeFilePath(targetPath);
    audioOriginalName = sourceInfo.fileName();
    audioDurationMs = 0;

    if (!oldPath.isEmpty() && QFileInfo(oldPath).absoluteFilePath() != QFileInfo(targetPath).absoluteFilePath()
        && QDir(folderPath).relativeFilePath(oldPath).startsWith(QStringLiteral("audio/"))) {
        QFile::remove(oldPath);
    }
    return true;
}

void Project::normalize()
{
    name = cleanDisplayName(name);
    if (createdAt.isNull())
        createdAt = QDateTime::currentDateTime();

    chart.bpm = qBound(20.0, chart.bpm, 400.0);
    chart.scrollSpeed = qBound(1.0, chart.scrollSpeed, 15.0);
    if (chart.endTimeMs < 1000)
        chart.endTimeMs = 60000;

    if (chart.keys.size() != 4) {
        QVector<int> fixed = chart.keys;
        fixed.resize(4);
        for (int i = 0; i < fixed.size(); ++i) {
            if (fixed.at(i) <= 0)
                fixed[i] = kDefaultKeys.at(i);
        }
        chart.keys = fixed;
    }

    audioOffsetMs = qBound<qint64>(-24 * 60 * 60 * 1000LL, audioOffsetMs,
                                   24 * 60 * 60 * 1000LL);
    if (audioDurationMs < 0)
        audioDurationMs = 0;

    int maxId = 0;
    for (int i = 0; i < chart.notes.size(); ++i) {
        Note &note = chart.notes[i];
        note.lane = qBound(0, note.lane, 3);
        note.timeMs = qMax<qint64>(0, note.timeMs);
        note.speed = qBound(0.5, note.speed, 3.0);
        if (note.type == NoteType::Hold) {
            note.durationMs = qMax<qint64>(50, note.durationMs);
        } else {
            note.durationMs = 0;
        }
        maxId = qMax(maxId, note.id);
        if (note.id <= 0)
            note.id = 0;
    }

    // Give bare notes unique ids, then keep the remaining ids unique.
    QVector<int> used;
    used.reserve(chart.notes.size());
    for (Note &note : chart.notes) {
        if (note.id <= 0) {
            note.id = maxId + 1;
            ++maxId;
        }
        while (used.contains(note.id)) {
            note.id = ++maxId;
        }
        used.push_back(note.id);
    }
    chart.nextId = qMax(chart.nextId, maxId + 1);
    chart.sortNotes();
}

QJsonObject Project::toJson() const
{
    QJsonObject root;
    root.insert(QStringLiteral("format"), kProjectFormat);
    root.insert(QStringLiteral("version"), kProjectVersion);
    root.insert(QStringLiteral("name"), name);
    root.insert(QStringLiteral("createdAt"), createdAt.toString(Qt::ISODateWithMs));
    root.insert(QStringLiteral("updatedAt"), updatedAt.toString(Qt::ISODateWithMs));

    QJsonObject audio;
    audio.insert(QStringLiteral("file"), QDir::fromNativeSeparators(audioRelativePath));
    audio.insert(QStringLiteral("originalName"), audioOriginalName);
    audio.insert(QStringLiteral("durationMs"), double(audioDurationMs));
    audio.insert(QStringLiteral("offsetMs"), double(audioOffsetMs));
    root.insert(QStringLiteral("audio"), audio);

    QJsonObject chartObject;
    chartObject.insert(QStringLiteral("bpm"), chart.bpm);
    chartObject.insert(QStringLiteral("scrollSpeed"), chart.scrollSpeed);
    chartObject.insert(QStringLiteral("endTimeMs"), double(chart.endTimeMs));
    QJsonArray keysArray;
    for (int key : chart.keys)
        keysArray.append(key);
    chartObject.insert(QStringLiteral("keys"), keysArray);

    QJsonArray notesArray;
    for (const Note &note : chart.notes) {
        QJsonObject noteObject;
        noteObject.insert(QStringLiteral("id"), note.id);
        noteObject.insert(QStringLiteral("type"), noteTypeToString(note.type));
        noteObject.insert(QStringLiteral("lane"), note.lane);
        noteObject.insert(QStringLiteral("timeMs"), double(note.timeMs));
        noteObject.insert(QStringLiteral("durationMs"), double(note.durationMs));
        noteObject.insert(QStringLiteral("speed"), std::round(note.speed * 1000.0) / 1000.0);
        notesArray.append(noteObject);
    }
    chartObject.insert(QStringLiteral("notes"), notesArray);
    root.insert(QStringLiteral("chart"), chartObject);
    return root;
}

bool Project::fromJson(const QJsonObject &root, Project *out, QString *error)
{
    if (root.value(QStringLiteral("format")).toString() != kProjectFormat) {
        if (error)
            *error = QStringLiteral("这不是 Rhythm Forge 工程文件。");
        return false;
    }
    if (!root.value(QStringLiteral("chart")).isObject()) {
        if (error)
            *error = QStringLiteral("工程文件缺少谱面数据。");
        return false;
    }

    Project project;
    project.name = cleanDisplayName(root.value(QStringLiteral("name")).toString());
    project.createdAt = QDateTime::fromString(root.value(QStringLiteral("createdAt")).toString(),
                                              Qt::ISODateWithMs);
    project.updatedAt = QDateTime::fromString(root.value(QStringLiteral("updatedAt")).toString(),
                                              Qt::ISODateWithMs);
    if (project.createdAt.isNull())
        project.createdAt = QDateTime::currentDateTime();
    if (project.updatedAt.isNull())
        project.updatedAt = project.createdAt;

    const QJsonObject audio = root.value(QStringLiteral("audio")).toObject();
    project.audioRelativePath = audio.value(QStringLiteral("file")).toString();
    project.audioOriginalName = audio.value(QStringLiteral("originalName")).toString();
    project.audioDurationMs = jsonInt64(audio.value(QStringLiteral("durationMs")), 0);
    project.audioOffsetMs = jsonInt64(audio.value(QStringLiteral("offsetMs")), 0);

    const QJsonObject chartObject = root.value(QStringLiteral("chart")).toObject();
    Chart chart;
    chart.bpm = jsonDouble(chartObject.value(QStringLiteral("bpm")), 120.0);
    chart.scrollSpeed = jsonDouble(chartObject.value(QStringLiteral("scrollSpeed")), 5.0);
    chart.endTimeMs = jsonInt64(chartObject.value(QStringLiteral("endTimeMs")), 60000);

    const QJsonArray keysArray = chartObject.value(QStringLiteral("keys")).toArray();
    if (keysArray.size() == 4) {
        chart.keys.clear();
        for (const QJsonValue &value : keysArray)
            chart.keys.append(static_cast<int>(value.toInt()));
    }

    const QJsonArray notesArray = chartObject.value(QStringLiteral("notes")).toArray();
    chart.notes.reserve(notesArray.size());
    int maxId = 0;
    for (const QJsonValue &value : notesArray) {
        if (!value.isObject())
            continue;
        const QJsonObject noteObject = value.toObject();
        Note note;
        note.id = noteObject.value(QStringLiteral("id")).toInt(0);
        note.type = noteTypeFromString(noteObject.value(QStringLiteral("type")).toString());
        note.lane = noteObject.value(QStringLiteral("lane")).toInt(0);
        note.timeMs = jsonInt64(noteObject.value(QStringLiteral("timeMs")), 0);
        note.durationMs = jsonInt64(noteObject.value(QStringLiteral("durationMs")), 0);
        note.speed = jsonDouble(noteObject.value(QStringLiteral("speed")), 1.0);
        maxId = qMax(maxId, note.id);
        chart.notes.append(note);
    }
    chart.nextId = maxId + 1;
    project.chart = chart;
    project.normalize();

    if (out)
        *out = project;
    return true;
}

QString sanitizeFolderName(const QString &name)
{
    QString result = name.trimmed();
    if (result.isEmpty())
        result = QStringLiteral("未命名工程");
    static const QString invalid = QStringLiteral("<>:\"/\\|?*");
    for (int i = 0; i < result.size(); ++i) {
        if (invalid.contains(result.at(i)) || result.at(i) < QChar(0x20))
            result[i] = QLatin1Char('_');
    }
    while (result.endsWith(QLatin1Char('.')) || result.endsWith(QLatin1Char(' ')))
        result.chop(1);
    if (result.isEmpty())
        result = QStringLiteral("未命名工程");
    if (result.size() > 48)
        result = result.left(48);
    static const QStringList reserved{QStringLiteral("CON"),  QStringLiteral("PRN"),
                                      QStringLiteral("AUX"),  QStringLiteral("NUL"),
                                      QStringLiteral("COM1"), QStringLiteral("COM2"),
                                      QStringLiteral("COM3"), QStringLiteral("COM4"),
                                      QStringLiteral("LPT1"), QStringLiteral("LPT2"),
                                      QStringLiteral("LPT3")};
    for (const QString &word : reserved) {
        if (result.compare(word, Qt::CaseInsensitive) == 0)
            result.prepend(QLatin1Char('_'));
    }
    return result;
}

QString safeFileName(const QString &name)
{
    const QFileInfo info(name);
    QString base = info.completeBaseName();
    const QString suffix = info.suffix();
    static const QString invalid = QStringLiteral("<>:\"/\\|?*");
    for (int i = 0; i < base.size(); ++i) {
        if (invalid.contains(base.at(i)) || base.at(i) < QChar(0x20))
            base[i] = QLatin1Char('_');
    }
    base = base.trimmed();
    if (base.isEmpty())
        base = QStringLiteral("track");
    if (base.size() > 72)
        base = base.left(72);
    if (suffix.isEmpty())
        return base;
    return base + QLatin1Char('.') + suffix.toLower();
}

QString formatTimeMs(qint64 ms, bool withMilliseconds)
{
    const bool negative = ms < 0;
    qint64 value = qAbs(ms);
    const qint64 minutes = value / 60000;
    value %= 60000;
    const qint64 seconds = value / 1000;
    const qint64 millis = value % 1000;
    QString text = QStringLiteral("%1:%2")
                       .arg(minutes, 2, 10, QLatin1Char('0'))
                       .arg(seconds, 2, 10, QLatin1Char('0'));
    if (withMilliseconds)
        text += QStringLiteral(".%1").arg(millis, 3, 10, QLatin1Char('0'));
    return negative ? QStringLiteral("-") + text : text;
}

QString formatDuration(qint64 ms)
{
    const qint64 totalSeconds = qMax<qint64>(0, ms) / 1000;
    const qint64 hours = totalSeconds / 3600;
    const qint64 minutes = (totalSeconds % 3600) / 60;
    const qint64 seconds = totalSeconds % 60;
    if (hours > 0) {
        return QStringLiteral("%1:%2:%3")
            .arg(hours)
            .arg(minutes, 2, 10, QLatin1Char('0'))
            .arg(seconds, 2, 10, QLatin1Char('0'));
    }
    return QStringLiteral("%1:%2")
        .arg(minutes)
        .arg(seconds, 2, 10, QLatin1Char('0'));
}

QString keyName(int key)
{
    if (key <= 0)
        return QStringLiteral("?");
    QString text = QKeySequence(key).toString(QKeySequence::NativeText);
    if (text.isEmpty())
        text = QKeySequence(key).toString();
    return text.isEmpty() ? QStringLiteral("?") : text;
}

} // namespace rf
