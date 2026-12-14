#include "MainWindow.h"

#include "EditorPage.h"
#include "PlayPage.h"
#include "ProjectHub.h"
#include "Theme.h"

#include <QCloseEvent>
#include <QMessageBox>
#include <QStackedWidget>
#include <QVBoxLayout>

namespace rf {

MainWindow::MainWindow(QWidget *parent)
    : QMainWindow(parent)
{
    buildUi();
}

void MainWindow::buildUi()
{
    setWindowTitle(QStringLiteral("Rhythm Forge  ·  4K 下落式制谱器"));
    resize(1440, 900);
    setMinimumSize(1080, 700);

    auto *central = new QWidget(this);
    central->setObjectName(QStringLiteral("AppRoot"));
    auto *layout = new QVBoxLayout(central);
    layout->setContentsMargins(0, 0, 0, 0);
    layout->setSpacing(0);

    m_stack = new QStackedWidget(central);
    m_hub = new ProjectHub(m_stack);
    m_editor = new EditorPage(m_stack);
    m_play = new PlayPage(m_stack);

    m_stack->addWidget(m_hub);
    m_stack->addWidget(m_editor);
    m_stack->addWidget(m_play);
    layout->addWidget(m_stack);
    setCentralWidget(central);

    connect(m_hub, &ProjectHub::projectOpened, this, [this](const QString &folder) {
        openProjectPath(folder);
    });

    connect(m_editor, &EditorPage::backRequested, this, [this]() {
        m_editor->unloadProject();
        m_hub->refresh();
        m_stack->setCurrentWidget(m_hub);
    });

    connect(m_editor, &EditorPage::playRequested, this, [this](const Project &project) {
        launchPlay(project);
    });

    connect(m_play, &PlayPage::exitRequested, this, [this]() {
        m_play->stop();
        m_stack->setCurrentWidget(m_editor);
    });

    connect(m_play, &PlayPage::editRequested, this, [this]() {
        m_play->stop();
        m_stack->setCurrentWidget(m_editor);
    });

    m_hub->refresh();
    m_stack->setCurrentWidget(m_hub);
    m_editor->setFocus();
}

bool MainWindow::openProjectPath(const QString &folderPath)
{
    QString error;
    if (!m_editor->loadProject(folderPath, &error)) {
        QMessageBox::warning(this, QStringLiteral("无法打开工程"),
                             error.isEmpty() ? QStringLiteral("工程文件损坏或文件夹不可访问。") : error);
        return false;
    }
    m_stack->setCurrentWidget(m_editor);
    m_editor->setFocus();
    return true;
}

void MainWindow::launchPlay(const Project &project)
{
    m_stack->setCurrentWidget(m_play);
    m_play->start(project);
}

bool MainWindow::previewPlay()
{
    if (!m_editor->isLoaded())
        return false;
    m_stack->setCurrentWidget(m_play);
    m_play->start(*m_editor->project(), true);
    return true;
}

void MainWindow::showHub()
{
    m_editor->unloadProject();
    m_hub->refresh();
    m_stack->setCurrentWidget(m_hub);
}

void MainWindow::returnToEditor()
{
    m_play->stop();
    m_stack->setCurrentWidget(m_editor);
}

void MainWindow::closeEvent(QCloseEvent *event)
{
    if (m_stack->currentWidget() == m_editor && m_editor->isLoaded()) {
        if (!m_editor->maybeSave()) {
            event->ignore();
            return;
        }
    }
    if (m_play)
        m_play->stop();
    event->accept();
}

} // namespace rf

