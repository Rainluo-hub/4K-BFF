#pragma once

#include "../core/Models.h"

#include <QMainWindow>

class QCloseEvent;
class QStackedWidget;

namespace rf {

class ProjectHub;
class EditorPage;
class PlayPage;

class MainWindow : public QMainWindow
{
    Q_OBJECT
public:
    explicit MainWindow(QWidget *parent = nullptr);

    bool openProjectPath(const QString &folderPath);
    bool previewPlay();

protected:
    void closeEvent(QCloseEvent *event) override;

private:
    void buildUi();
    void showHub();
    void returnToEditor();
    void launchPlay(const Project &project);

    ProjectHub *m_hub = nullptr;
    EditorPage *m_editor = nullptr;
    PlayPage *m_play = nullptr;
    QStackedWidget *m_stack = nullptr;
};

} // namespace rf
