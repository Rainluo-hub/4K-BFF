#include "ProjectManager.h"

#include <QCoreApplication>
#include <QDateTime>
#include <QDir>
#include <QDirIterator>
#include <QFile>
#include <QFileInfo>
#include <QSettings>
#include <QStandardPaths>

namespace rf {

namespace {
const QString kSettingsKey = QStringLiteral("projects/root");

bool makeWritableDirectory(const QString &path)
{
    QDir dir(path);
    if (!dir.exists() && !dir.mkpath(QStringLiteral(".")))
        return false;
    QFile probe(dir.filePath(QStringLiteral(".rhythmforge-write-test")));
    if (!probe.open(QIODevice::WriteOnly))
        return false;
    probe.write("ok");
    probe.close();
    probe.remove();
    return true;
}
}

ProjectManager &ProjectManager::instance()
{
    static ProjectManager manager;
    return manager;
}

ProjectManager::ProjectManager(QObject *parent)
    : QObject(parent)
{
}

QString ProjectManager::defaultRootPath() const
{
    QString documents = QStandardPaths::writableLocation(QStandardPaths::DocumentsLocation);
    if (documents.isEmpty())
        documents = QDir::homePath();
    return QDir(documents).filePath(QStringLiteral("RhythmForge/Projects"));
}

bool ProjectManager::initialize(QString *error)
{
    if (!m_rootPath.isEmpty() && QDir(m_rootPath).exists())
        return true;

    const QString fromEnvironment = qEnvironmentVariable("RHYTHMFORGE_PROJECTS").trimmed();
    QSettings settings;
    QStringList candidates;
    if (!fromEnvironment.isEmpty()) {
        candidates << fromEnvironment;
    } else {
        const QString saved = settings.value(kSettingsKey).toString().trimmed();
        if (!saved.isEmpty())
            candidates << saved;
        const QString documents = defaultRootPath();
        if (!candidates.contains(documents, Qt::CaseInsensitive))
            candidates << documents;
        const QString appData = QDir(QStandardPaths::writableLocation(QStandardPaths::AppDataLocation))
                                        .filePath(QStringLiteral("Projects"));
        if (!candidates.contains(appData, Qt::CaseInsensitive))
            candidates << appData;
        const QString portable = QDir(QCoreApplication::applicationDirPath())
                                         .filePath(QStringLiteral("Projects"));
        if (!candidates.contains(portable, Qt::CaseInsensitive))
            candidates << portable;
    }

    for (const QString &candidate : candidates) {
        if (candidate.isEmpty() || !makeWritableDirectory(candidate))
            continue;
        QDir dir(candidate);
        m_rootPath = dir.absolutePath();
        if (fromEnvironment.isEmpty() && candidate.compare(defaultRootPath(), Qt::CaseInsensitive) == 0)
            settings.setValue(kSettingsKey, m_rootPath);
        else if (fromEnvironment.isEmpty()
                 && candidate.compare(settings.value(kSettingsKey).toString(), Qt::CaseInsensitive) == 0)
            settings.setValue(kSettingsKey, m_rootPath);
        return true;
    }

    if (error) {
        *error = QStringLiteral("无法创建工程总目录，已尝试：\n%1").arg(candidates.join(QLatin1Char('\n')));
    }
    return false;
}

void ProjectManager::setProjectsRoot(const QString &path)
{
    if (path.trimmed().isEmpty())
        return;
    const QDir dir(path);
    if (!dir.exists() && !dir.mkpath(QStringLiteral(".")))
        return;
    m_rootPath = dir.absolutePath();
    QSettings().setValue(kSettingsKey, m_rootPath);
    emit projectsChanged();
}

QVector<ProjectSummary> ProjectManager::scanProjects(QString *error) const
{
    QVector<ProjectSummary> result;
    QDir root(m_rootPath);
    if (!root.exists()) {
        if (error)
            *error = QStringLiteral("工程总目录不存在：%1").arg(m_rootPath);
        return result;
    }

    const QFileInfoList dirs = root.entryInfoList(QDir::Dirs | QDir::NoDotAndDotDot,
                                                  QDir::Time);
    for (const QFileInfo &info : dirs) {
        const QString jsonPath = QDir(info.absoluteFilePath()).filePath(QStringLiteral("project.json"));
        if (!QFileInfo::exists(jsonPath))
            continue;

        Project project;
        QString loadError;
        ProjectSummary summary;
        summary.folderPath = info.absoluteFilePath();
        if (!project.load(summary.folderPath, &loadError)) {
            summary.valid = false;
            summary.name = info.fileName();
            summary.error = loadError;
        } else {
            summary.name = project.name;
            summary.updatedAt = project.updatedAt;
            summary.hasAudio = project.hasAudio();
            summary.noteCount = project.chart.notes.size();
            summary.durationMs = project.chart.endTimeMs;
        }
        result.push_back(summary);
    }

    std::sort(result.begin(), result.end(), [](const ProjectSummary &a, const ProjectSummary &b) {
        if (a.valid != b.valid)
            return a.valid;
        if (a.updatedAt != b.updatedAt)
            return a.updatedAt > b.updatedAt;
        return a.name.localeAwareCompare(b.name) < 0;
    });
    return result;
}

QString ProjectManager::uniqueFolderPath(const QString &desiredName) const
{
    const QString base = sanitizeFolderName(desiredName);
    QString candidate = base;
    int suffix = 2;
    while (QFileInfo::exists(QDir(m_rootPath).filePath(candidate))) {
        candidate = QStringLiteral("%1 %2").arg(base).arg(suffix++);
    }
    return QDir(m_rootPath).filePath(candidate);
}

bool ProjectManager::createProject(QString *folderPath, QString *error)
{
    if (m_rootPath.isEmpty()) {
        if (!initialize(error))
            return false;
    }

    Project project;
    project.folderPath = uniqueFolderPath(QStringLiteral("未命名工程"));
    project.name = QStringLiteral("未命名工程");
    project.createdAt = QDateTime::currentDateTime();
    project.updatedAt = project.createdAt;
    project.chart.bpm = 120.0;
    project.chart.scrollSpeed = 5.0;
    project.chart.endTimeMs = 60000;
    project.chart.keys = {68, 70, 74, 75};
    project.chart.nextId = 1;
    project.dirty = false;

    if (!project.save(error)) {
        QDir(project.folderPath).removeRecursively();
        return false;
    }

    if (folderPath)
        *folderPath = project.folderPath;
    emit projectsChanged();
    return true;
}

bool ProjectManager::deleteProject(const QString &folderPath, QString *error)
{
    if (!folderBelongsToRoot(folderPath)) {
        if (error)
            *error = QStringLiteral("只能删除工程总目录内的工程。");
        return false;
    }
    QDir dir(folderPath);
    if (!dir.exists()) {
        if (error)
            *error = QStringLiteral("工程目录不存在。");
        return false;
    }
    if (!dir.removeRecursively()) {
        if (error)
            *error = QStringLiteral("删除工程失败，请检查文件是否被占用。");
        return false;
    }
    emit projectsChanged();
    return true;
}

bool ProjectManager::folderBelongsToRoot(const QString &folderPath) const
{
    if (m_rootPath.isEmpty() || folderPath.trimmed().isEmpty())
        return false;
    const QString root = QDir(m_rootPath).canonicalPath();
    const QString target = QDir(folderPath).canonicalPath();
    if (root.isEmpty() || target.isEmpty() || root == target)
        return false;
    return target.startsWith(root + QLatin1Char('/'), Qt::CaseInsensitive)
        || target.startsWith(root + QLatin1Char('\\'), Qt::CaseInsensitive);
}

} // namespace rf
