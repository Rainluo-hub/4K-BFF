#pragma once

#include <QDateTime>
#include <QJsonObject>
#include <QString>
#include <QVector>
#include <QtGlobal>

namespace rf {

enum class NoteType {
    Tap,
    Hold
};

QString noteTypeToString(NoteType type);
NoteType noteTypeFromString(const QString &text);

struct Note {
    int id = 0;
    NoteType type = NoteType::Tap;
    int lane = 0;
    qint64 timeMs = 0;
    qint64 durationMs = 0;
    double speed = 1.0;

    qint64 endMs() const
    {
        return timeMs + (type == NoteType::Hold ? qMax<qint64>(0, durationMs) : 0);
    }
};

struct Chart {
    QVector<Note> notes;
    double bpm = 120.0;
    double scrollSpeed = 5.0;
    qint64 endTimeMs = 60000;
    QVector<int> keys{68, 70, 74, 75}; // D F J K
    int nextId = 1;

    double beatMs() const { return 60000.0 / qBound(20.0, bpm, 400.0); }
    void sortNotes();
    Note *findNote(int id);
    const Note *findNote(int id) const;
    Note *noteAt(int index);
    int indexOfNote(int id) const;
    int addNote(const Note &note);
    bool removeNote(int id);
    qint64 lastNoteEndMs() const;
    qint64 snapTime(qint64 timeMs, int denominator) const;
    int countType(NoteType type) const;
    double densityPerMinute() const;
};

struct Project {
    QString folderPath;
    QString name = QStringLiteral("未命名工程");
    QDateTime createdAt;
    QDateTime updatedAt;
    QString audioRelativePath;
    QString audioOriginalName;
    qint64 audioDurationMs = 0;
    qint64 audioOffsetMs = 0;
    Chart chart;
    bool dirty = false;

    QString audioFilePath() const;
    bool hasAudio() const;
    bool load(const QString &folder, QString *error = nullptr);
    bool save(QString *error = nullptr);
    bool importAudio(const QString &sourceFile, QString *error = nullptr);
    void normalize();
    qint64 chartEndMs() const;
    qint64 audioEndChartMs() const;

    QJsonObject toJson() const;
    static bool fromJson(const QJsonObject &root, Project *out, QString *error = nullptr);
};

QString sanitizeFolderName(const QString &name);
QString safeFileName(const QString &name);
QString formatTimeMs(qint64 ms, bool withMilliseconds = true);
QString formatDuration(qint64 ms);
QString keyName(int key);

struct ProjectSummary
{
    QString folderPath;
    QString name;
    QDateTime updatedAt;
    bool hasAudio = false;
    bool valid = true;
    int noteCount = 0;
    qint64 durationMs = 0;
    QString error;
};

} // namespace rf
