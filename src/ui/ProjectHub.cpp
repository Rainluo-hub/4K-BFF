#include "ProjectHub.h"

#include "Theme.h"
#include "../core/ProjectManager.h"

#include <QApplication>
#include <QAction>
#include <QCollator>
#include <QComboBox>
#include <QDateTime>
#include <QDesktopServices>
#include <QDir>
#include <QFileDialog>
#include <QFileInfo>
#include <QFrame>
#include <QHBoxLayout>
#include <QInputDialog>
#include <QKeySequence>
#include <QLabel>
#include <QLineEdit>
#include <QMenu>
#include <QMessageBox>
#include <QMouseEvent>
#include <QPainter>
#include <QPushButton>
#include <QScrollArea>
#include <QShortcut>
#include <QUrl>
#include <QVBoxLayout>

#include <algorithm>
#include <functional>

namespace rf {

namespace {

class ProjectCover : public QWidget
{
public:
    ProjectCover(const QString &seed, QWidget *parent = nullptr)
        : QWidget(parent)
        , m_seed(qHash(seed))
    {
        setFixedSize(64, 64);
    }

protected:
    void paintEvent(QPaintEvent *) override
    {
        QPainter painter(this);
        painter.setRenderHint(QPainter::Antialiasing, true);
        const QRectF box = rect().adjusted(1, 1, -1, -1);
        QLinearGradient bg(box.topLeft(), box.bottomRight());
        bg.setColorAt(0.0, QColor(0x12, 0x22, 0x38));
        bg.setColorAt(1.0, QColor(0x08, 0x10, 0x1C));
        painter.setPen(QPen(QColor(0x2A, 0x40, 0x5D), 1));
        painter.setBrush(bg);
        painter.drawRoundedRect(box, 11, 11);

        painter.setClipRect(box.adjusted(6, 6, -6, -6));
        const qreal laneWidth = (box.width() - 12) / 4.0;
        for (int lane = 0; lane < 4; ++lane) {
            const QColor color = theme::laneColor(lane);
            const qreal x = box.left() + 6 + lane * laneWidth;
            painter.fillRect(QRectF(x, box.top() + 8, laneWidth - 1.5, box.height() - 16),
                             QColor(color.red(), color.green(), color.blue(), 12));
            painter.setPen(QPen(QColor(color.red(), color.green(), color.blue(), 55), 1));
            painter.drawLine(QPointF(x + laneWidth - 1.5, box.top() + 8),
                             QPointF(x + laneWidth - 1.5, box.bottom() - 8));
            const int notes = 2 + int((m_seed >> (lane * 5 + 2)) % 3);
            for (int i = 0; i < notes; ++i) {
                const qreal y = box.top() + 12 + ((m_seed >> (lane * 7 + i * 3)) % 36);
                painter.fillRect(QRectF(x + 1.5, y, laneWidth - 4, 2.6), color);
            }
        }
        painter.setClipping(false);
        painter.setPen(QColor(0xE8, 0xF6, 0xFF, 200));
        painter.setFont(theme::monoFont(8, QFont::Bold));
        painter.drawText(QRectF(box.left(), box.bottom() - 16, box.width(), 12),
                         Qt::AlignCenter, QStringLiteral("4K"));
    }

private:
    uint m_seed = 0;
};

class ProjectCard : public QFrame
{
public:
    ProjectCard(const ProjectSummary &summary, QWidget *parent = nullptr)
        : QFrame(parent)
        , m_summary(summary)
    {
        setObjectName(QStringLiteral("ProjectCard"));
        setCursor(Qt::PointingHandCursor);
        setContextMenuPolicy(Qt::CustomContextMenu);
        setMinimumHeight(108);

        auto *layout = new QVBoxLayout(this);
        layout->setContentsMargins(18, 15, 16, 14);
        layout->setSpacing(7);

        auto *top = new QHBoxLayout;
        top->setSpacing(15);
        top->addWidget(new ProjectCover(summary.name, this));

        auto *titleBox = new QVBoxLayout;
        titleBox->setSpacing(3);
        auto *name = new QLabel(summary.name, this);
        name->setObjectName(QStringLiteral("h2"));
        name->setToolTip(summary.folderPath);
        titleBox->addWidget(name);
        top->addLayout(titleBox, 1);

        auto *openButton = new QPushButton(QStringLiteral("打开"), this);
        openButton->setObjectName(QStringLiteral("primary"));
        openButton->setCursor(Qt::PointingHandCursor);
        openButton->setFixedWidth(76);
        openButton->setMinimumHeight(38);
        openButton->setStyleSheet(QStringLiteral(
            "QPushButton{background-color:#22D3EE;border:1px solid #22D3EE;border-radius:8px;"
            "color:#041018;font-weight:700;padding:7px 16px;}"
            "QPushButton:hover{background-color:#67E8F9;border-color:#67E8F9;}"));
        top->addWidget(openButton);
        layout->addLayout(top);

        auto *meta = new QLabel(this);
        meta->setObjectName(QStringLiteral("muted"));
        if (summary.valid) {
            meta->setText(QStringLiteral("4K  ·  %1 音符  ·  谱面 %2  ·  %3")
                              .arg(summary.noteCount)
                              .arg(formatTimeMs(summary.durationMs, false))
                              .arg(summary.hasAudio ? QStringLiteral("已导入音乐")
                                                    : QStringLiteral("未导入音乐")));
        } else {
            meta->setObjectName(QStringLiteral("danger"));
            meta->setText(QStringLiteral("工程损坏：%1").arg(summary.error));
        }
        layout->addWidget(meta);

        auto *bottom = new QHBoxLayout;
        auto *updated = new QLabel(
            QStringLiteral("更新于 %1").arg(summary.updatedAt.toString(QStringLiteral("yyyy-MM-dd HH:mm"))),
            this);
        updated->setObjectName(QStringLiteral("tiny"));
        bottom->addWidget(updated);
        bottom->addStretch();
        auto *deleteButton = new QPushButton(QStringLiteral("删除"), this);
        deleteButton->setObjectName(QStringLiteral("ghost"));
        deleteButton->setCursor(Qt::PointingHandCursor);
        deleteButton->setFixedHeight(26);
        bottom->addWidget(deleteButton);
        layout->addLayout(bottom);

        connect(openButton, &QPushButton::clicked, this, [this]() {
            if (onOpen)
                onOpen();
        });
        connect(deleteButton, &QPushButton::clicked, this, [this]() {
            if (onDelete)
                onDelete();
        });
        connect(this, &QWidget::customContextMenuRequested, this, [this](const QPoint &pos) {
            QMenu menu(this);
            menu.setStyleSheet(theme::styleSheet());
            QAction *openAction = menu.addAction(QStringLiteral("打开工程"));
            QAction *renameAction = menu.addAction(QStringLiteral("重命名"));
            menu.addSeparator();
            QAction *deleteAction = menu.addAction(QStringLiteral("删除工程"));
            QAction *chosen = menu.exec(mapToGlobal(pos));
            if (chosen == openAction && onOpen)
                onOpen();
            else if (chosen == renameAction && onRename)
                onRename();
            else if (chosen == deleteAction && onDelete)
                onDelete();
        });
    }

    std::function<void()> onOpen;
    std::function<void()> onRename;
    std::function<void()> onDelete;

protected:
    void mouseDoubleClickEvent(QMouseEvent *event) override
    {
        if (event->button() == Qt::LeftButton && onOpen)
            onOpen();
        QFrame::mouseDoubleClickEvent(event);
    }

private:
    ProjectSummary m_summary;
};

} // namespace

ProjectHub::ProjectHub(QWidget *parent)
    : QWidget(parent)
{
    setObjectName(QStringLiteral("Page"));
    setAttribute(Qt::WA_StyledBackground, false);

    auto *root = new QVBoxLayout(this);
    root->setContentsMargins(46, 34, 46, 30);
    root->setSpacing(18);

    auto *header = new QHBoxLayout;
    header->setSpacing(16);

    auto *brandBox = new QVBoxLayout;
    brandBox->setSpacing(2);
    auto *brand = new QLabel(QStringLiteral("RHYTHM FORGE"), this);
    brand->setObjectName(QStringLiteral("h1"));
    brand->setStyleSheet(QStringLiteral("letter-spacing:4px; color:#F4F8FF;"));
    auto *subtitle = new QLabel(QStringLiteral("4K 下落式音游 · 谱面工作室"), this);
    subtitle->setObjectName(QStringLiteral("muted"));
    brandBox->addWidget(brand);
    brandBox->addWidget(subtitle);
    header->addLayout(brandBox);
    header->addStretch();

    auto *newButton = new QPushButton(QStringLiteral("＋  新建工程"), this);
    newButton->setObjectName(QStringLiteral("primary"));
    newButton->setMinimumHeight(40);
    newButton->setCursor(Qt::PointingHandCursor);
    header->addWidget(newButton);
    root->addLayout(header);

    auto *divider = new QFrame(this);
    divider->setFixedHeight(1);
    divider->setStyleSheet(QStringLiteral("background:#16243A;"));
    root->addWidget(divider);

    auto *sectionRow = new QHBoxLayout;
    auto *sectionTitle = new QLabel(QStringLiteral("我的工程"), this);
    sectionTitle->setObjectName(QStringLiteral("h2"));
    sectionRow->addWidget(sectionTitle);
    m_countLabel = new QLabel(this);
    m_countLabel->setObjectName(QStringLiteral("pill"));
    sectionRow->addWidget(m_countLabel);
    sectionRow->addStretch();

    auto *rootLabel = new QLabel(this);
    rootLabel->setObjectName(QStringLiteral("tiny"));
    rootLabel->setTextInteractionFlags(Qt::TextSelectableByMouse);
    m_rootLabel = rootLabel;
    sectionRow->addWidget(rootLabel);

    auto *changeRoot = new QPushButton(QStringLiteral("更改目录"), this);
    changeRoot->setObjectName(QStringLiteral("ghost"));
    changeRoot->setCursor(Qt::PointingHandCursor);
    sectionRow->addWidget(changeRoot);

    auto *openRoot = new QPushButton(QStringLiteral("打开文件夹"), this);
    openRoot->setObjectName(QStringLiteral("ghost"));
    openRoot->setCursor(Qt::PointingHandCursor);
    sectionRow->addWidget(openRoot);
    root->addLayout(sectionRow);

    auto *filterRow = new QHBoxLayout;
    filterRow->setSpacing(10);

    auto *searchEdit = new QLineEdit(this);
    m_searchEdit = searchEdit;
    searchEdit->setPlaceholderText(QStringLiteral("搜索工程名称…"));
    searchEdit->setClearButtonEnabled(true);
    searchEdit->setMaxLength(80);
    searchEdit->setMinimumHeight(36);
    searchEdit->setMaximumWidth(330);
    searchEdit->setToolTip(QStringLiteral("输入工程名称进行检索，Ctrl+F 可快速聚焦"));
    filterRow->addWidget(searchEdit, 1);
    filterRow->addStretch();

    auto *sortLabel = new QLabel(QStringLiteral("排序"), this);
    sortLabel->setObjectName(QStringLiteral("muted"));
    filterRow->addWidget(sortLabel);

    m_sortCombo = new QComboBox(this);
    m_sortCombo->addItem(QStringLiteral("按时间"));
    m_sortCombo->addItem(QStringLiteral("按首字母"));
    m_sortCombo->setMinimumWidth(128);
    m_sortCombo->setMinimumHeight(36);
    m_sortCombo->setToolTip(QStringLiteral("按时间：最近更新优先；按首字母：名称 A → Z"));
    filterRow->addWidget(m_sortCombo);
    root->addLayout(filterRow);

    auto *findShortcut = new QShortcut(QKeySequence::Find, this);
    findShortcut->setContext(Qt::WidgetWithChildrenShortcut);
    connect(findShortcut, &QShortcut::activated, this, [this]() {
        if (!m_searchEdit)
            return;
        m_searchEdit->setFocus(Qt::ShortcutFocusReason);
        m_searchEdit->selectAll();
    });

    m_scrollArea = new QScrollArea(this);
    m_scrollArea->setWidgetResizable(true);
    m_scrollArea->setFrameShape(QFrame::NoFrame);
    m_scrollArea->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    m_scrollArea->setStyleSheet(QStringLiteral("QScrollArea{background:transparent;}"));
    auto *container = new QWidget(m_scrollArea);
    container->setStyleSheet(QStringLiteral("background:transparent;"));
    m_listLayout = new QVBoxLayout(container);
    m_listLayout->setContentsMargins(0, 3, 8, 20);
    m_listLayout->setSpacing(10);
    m_scrollArea->setWidget(container);
    root->addWidget(m_scrollArea, 1);

    connect(newButton, &QPushButton::clicked, this, &ProjectHub::createProject);
    connect(changeRoot, &QPushButton::clicked, this, &ProjectHub::chooseRootFolder);
    connect(openRoot, &QPushButton::clicked, this, [this]() {
        QDesktopServices::openUrl(QUrl::fromLocalFile(ProjectManager::instance().projectsRoot()));
    });
    connect(m_searchEdit, &QLineEdit::textChanged, this, [this](const QString &) {
        rebuildList();
    });
    connect(m_sortCombo, QOverload<int>::of(&QComboBox::currentIndexChanged), this, [this](int) {
        rebuildList();
    });
    connect(&ProjectManager::instance(), &ProjectManager::projectsChanged, this, [this]() {
        m_needsRefresh = true;
    });
    refresh();
}

void ProjectHub::paintEvent(QPaintEvent *event)
{
    Q_UNUSED(event);
    QPainter painter(this);
    painter.setRenderHint(QPainter::Antialiasing, true);

    QLinearGradient background(rect().topLeft(), rect().bottomRight());
    background.setColorAt(0.0, QColor(0x08, 0x0D, 0x16));
    background.setColorAt(0.55, QColor(0x07, 0x0B, 0x12));
    background.setColorAt(1.0, QColor(0x09, 0x11, 0x1D));
    painter.fillRect(rect(), background);

    painter.setPen(Qt::NoPen);
    painter.setBrush(QColor(0x22, 0xD3, 0xEE, 22));
    painter.drawEllipse(QPointF(width() * 0.88, -60), 260, 260);
    painter.setBrush(QColor(0xF4, 0x72, 0xB6, 15));
    painter.drawEllipse(QPointF(width() * 0.12, height() * 0.92), 220, 220);
    theme::paintDotGrid(painter, rect().adjusted(0, 180, 0, 0), QColor(0x25, 0x3A, 0x55, 55), 30);

    painter.setPen(QPen(QColor(0x1A, 0x2A, 0x40), 1));
    painter.drawLine(46, 121, width() - 46, 121);
    painter.setPen(QPen(theme::Cyan, 2));
    painter.drawLine(46, 121, 152, 121);
}

void ProjectHub::showEvent(QShowEvent *event)
{
    QWidget::showEvent(event);
    refresh();
}

void ProjectHub::refresh()
{
    m_rootLabel->setText(QStringLiteral("工程总目录：%1").arg(ProjectManager::instance().projectsRoot()));
    m_allProjects = ProjectManager::instance().scanProjects();
    rebuildList();
    m_needsRefresh = false;
}

void ProjectHub::rebuildList()
{
    while (QLayoutItem *item = m_listLayout->takeAt(0)) {
        if (QWidget *widget = item->widget()) {
            widget->hide();
            widget->deleteLater();
        }
        delete item;
    }

    const QVector<ProjectSummary> &allProjects = m_allProjects;
    const QString query = m_searchEdit ? m_searchEdit->text().trimmed() : QString();

    QVector<ProjectSummary> projects;
    projects.reserve(allProjects.size());
    for (const ProjectSummary &summary : allProjects) {
        const bool nameMatches = summary.name.contains(query, Qt::CaseInsensitive);
        const bool folderMatches =
            QFileInfo(summary.folderPath).fileName().contains(query, Qt::CaseInsensitive);
        if (query.isEmpty() || nameMatches || folderMatches)
            projects.append(summary);
    }

    const bool byName = m_sortCombo && m_sortCombo->currentIndex() == 1;
    QCollator collator;
    collator.setCaseSensitivity(Qt::CaseInsensitive);
    collator.setNumericMode(true);
    std::sort(projects.begin(), projects.end(),
              [byName, &collator](const ProjectSummary &a, const ProjectSummary &b) {
                  if (byName) {
                      const int byTitle = collator.compare(a.name, b.name);
                      if (byTitle != 0)
                          return byTitle < 0;
                      return collator.compare(a.folderPath, b.folderPath) < 0;
                  }
                  if (a.updatedAt != b.updatedAt)
                      return a.updatedAt > b.updatedAt;
                  const int byTitle = collator.compare(a.name, b.name);
                  if (byTitle != 0)
                      return byTitle < 0;
                  return collator.compare(a.folderPath, b.folderPath) < 0;
              });

    if (query.isEmpty())
        m_countLabel->setText(QStringLiteral("%1 个工程").arg(allProjects.size()));
    else
        m_countLabel->setText(QStringLiteral("找到 %1 / %2 个工程")
                                  .arg(projects.size())
                                  .arg(allProjects.size()));

    if (projects.isEmpty()) {
        const bool searching = !query.isEmpty() && !allProjects.isEmpty();
        auto *empty = new QFrame(m_scrollArea->widget());
        empty->setObjectName(QStringLiteral("ProjectCard"));
        empty->setMinimumHeight(300);
        auto *layout = new QVBoxLayout(empty);
        layout->setAlignment(Qt::AlignCenter);
        layout->setSpacing(10);
        auto *icon = new QLabel(searching ? QStringLiteral("⌕") : QStringLiteral("♫"), empty);
        icon->setAlignment(Qt::AlignCenter);
        icon->setStyleSheet(QStringLiteral("font-size:52px;color:#22D3EE;"));
        auto *title = new QLabel(searching ? QStringLiteral("没有找到匹配的工程")
                                           : QStringLiteral("还没有工程"),
                                 empty);
        title->setObjectName(QStringLiteral("h2"));
        title->setAlignment(Qt::AlignCenter);
        auto *hint = new QLabel(
            searching
                ? QStringLiteral("没有名称包含「%1」的工程，试试其他关键词。").arg(query)
                : QStringLiteral("点击右上角「新建工程」，开始制作你的第一张 4K 谱面。"),
            empty);
        hint->setObjectName(QStringLiteral("muted"));
        hint->setAlignment(Qt::AlignCenter);
        hint->setWordWrap(true);
        auto *button = new QPushButton(searching ? QStringLiteral("清除搜索")
                                                 : QStringLiteral("＋  创建工程"),
                                       empty);
        button->setObjectName(QStringLiteral("primary"));
        button->setCursor(Qt::PointingHandCursor);
        button->setFixedWidth(searching ? 130 : 150);
        button->setMinimumHeight(42);
        button->setStyleSheet(QStringLiteral(
            "QPushButton{background-color:#22D3EE;border:1px solid #22D3EE;border-radius:10px;"
            "color:#041018;font-weight:700;padding:9px 16px;}"
            "QPushButton:hover{background-color:#67E8F9;border-color:#67E8F9;}"));
        layout->addWidget(icon);
        layout->addWidget(title);
        layout->addWidget(hint);
        layout->addSpacing(8);
        layout->addWidget(button, 0, Qt::AlignHCenter);
        if (searching) {
            connect(button, &QPushButton::clicked, this, [this]() {
                if (m_searchEdit)
                    m_searchEdit->clear();
            });
        } else {
            connect(button, &QPushButton::clicked, this, &ProjectHub::createProject);
        }
        m_listLayout->addWidget(empty);
    } else {
        for (const ProjectSummary &summary : projects) {
            auto *card = new ProjectCard(summary, m_scrollArea->widget());
            card->onOpen = [this, summary]() { openProject(summary.folderPath); };
            card->onRename = [this, summary]() { renameProject(summary.folderPath); };
            card->onDelete = [this, summary]() { deleteProject(summary.folderPath); };
            m_listLayout->addWidget(card);
        }
    }
    m_listLayout->addStretch();
}

void ProjectHub::createProject()
{
    QString folder;
    QString error;
    if (!ProjectManager::instance().createProject(&folder, &error)) {
        QMessageBox::warning(this, QStringLiteral("新建工程失败"), error);
        return;
    }
    refresh();
    openProject(folder);
}

void ProjectHub::openProject(const QString &folderPath)
{
    emit projectOpened(folderPath);
}

void ProjectHub::renameProject(const QString &folderPath)
{
    Project project;
    QString error;
    if (!project.load(folderPath, &error)) {
        QMessageBox::warning(this, QStringLiteral("无法打开工程"), error);
        return;
    }
    bool ok = false;
    const QString name = QInputDialog::getText(this, QStringLiteral("重命名工程"),
                                               QStringLiteral("工程名称"),
                                               QLineEdit::Normal, project.name, &ok);
    if (!ok)
        return;
    project.name = name.trimmed().isEmpty() ? QStringLiteral("未命名工程") : name.trimmed();
    if (!project.save(&error)) {
        QMessageBox::warning(this, QStringLiteral("保存失败"), error);
        return;
    }
    refresh();
}

void ProjectHub::deleteProject(const QString &folderPath)
{
    Project project;
    QString loadError;
    project.load(folderPath, &loadError);
    const QString name = project.name.isEmpty() ? QDir(folderPath).dirName() : project.name;
    const QMessageBox::StandardButton answer =
        QMessageBox::question(this, QStringLiteral("删除工程"),
                              QStringLiteral("确定要永久删除「%1」吗？\n工程文件夹及其中的音乐都会被删除。")
                                  .arg(name),
                              QMessageBox::Yes | QMessageBox::No, QMessageBox::No);
    if (answer != QMessageBox::Yes)
        return;
    QString error;
    if (!ProjectManager::instance().deleteProject(folderPath, &error)) {
        QMessageBox::warning(this, QStringLiteral("删除失败"), error);
        return;
    }
    refresh();
}

void ProjectHub::chooseRootFolder()
{
    const QString folder = QFileDialog::getExistingDirectory(
        this, QStringLiteral("选择工程总目录"), ProjectManager::instance().projectsRoot());
    if (folder.isEmpty())
        return;
    ProjectManager::instance().setProjectsRoot(folder);
    refresh();
}

} // namespace rf

