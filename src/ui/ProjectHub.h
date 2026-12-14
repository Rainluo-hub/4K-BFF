#pragma once

#include "../core/Models.h"

#include <QVector>
#include <QWidget>

class QComboBox;
class QLabel;
class QLineEdit;
class QScrollArea;
class QVBoxLayout;

namespace rf {

class ProjectHub : public QWidget
{
    Q_OBJECT
public:
    explicit ProjectHub(QWidget *parent = nullptr);

    void refresh();

signals:
    void projectOpened(const QString &folderPath);

protected:
    void paintEvent(QPaintEvent *event) override;
    void showEvent(QShowEvent *event) override;

private:
    void createProject();
    void openProject(const QString &folderPath);
    void renameProject(const QString &folderPath);
    void deleteProject(const QString &folderPath);
    void chooseRootFolder();
    void rebuildList();

    QLabel *m_rootLabel = nullptr;
    QLabel *m_countLabel = nullptr;
    QLineEdit *m_searchEdit = nullptr;
    QComboBox *m_sortCombo = nullptr;
    QScrollArea *m_scrollArea = nullptr;
    QVBoxLayout *m_listLayout = nullptr;
    QVector<ProjectSummary> m_allProjects;
    bool m_needsRefresh = true;
};

} // namespace rf
