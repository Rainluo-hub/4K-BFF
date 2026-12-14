#pragma once

#include "Models.h"

#include <QObject>
#include <QString>
#include <QVector>

namespace rf {

class ProjectManager : public QObject
{
    Q_OBJECT
public:
    static ProjectManager &instance();

    bool initialize(QString *error = nullptr);
    QString projectsRoot() const { return m_rootPath; }
    void setProjectsRoot(const QString &path);

    QVector<ProjectSummary> scanProjects(QString *error = nullptr) const;
    bool createProject(QString *folderPath, QString *error = nullptr);
    bool deleteProject(const QString &folderPath, QString *error = nullptr);
    bool folderBelongsToRoot(const QString &folderPath) const;

    QString defaultRootPath() const;

signals:
    void projectsChanged();

private:
    explicit ProjectManager(QObject *parent = nullptr);
    QString uniqueFolderPath(const QString &desiredName) const;

    QString m_rootPath;
};

} // namespace rf
