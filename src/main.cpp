#include "audio/AudioEngine.h"
#include "core/Log.h"
#include "core/ProjectManager.h"
#include "ui/MainWindow.h"
#include "ui/Theme.h"

#include <QApplication>
#include <QDataStream>
#include <QDateTime>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QFont>
#include <QIcon>
#include <QLinearGradient>
#include <QMessageBox>
#include <QPainter>
#include <QPainterPath>
#include <QPixmap>
#include <QStyleFactory>
#include <QTemporaryDir>
#include <QTextStream>
#include <QTimer>
#include <QtMath>

namespace {

using rf::logLine;

QIcon makeAppIcon()
{
    QPixmap pixmap(64, 64);
    pixmap.fill(Qt::transparent);
    QPainter painter(&pixmap);
    painter.setRenderHint(QPainter::Antialiasing, true);

    QPainterPath shell;
    shell.addRoundedRect(QRectF(2, 2, 60, 60), 14, 14);
    QLinearGradient background(0, 0, 64, 64);
    background.setColorAt(0.0, QColor(0x10, 0x1D, 0x31));
    background.setColorAt(1.0, QColor(0x07, 0x0B, 0x12));
    painter.fillPath(shell, background);
    painter.setPen(QPen(QColor(0x22, 0xD3, 0xEE, 180), 1.5));
    painter.drawPath(shell);

    painter.setPen(Qt::NoPen);
    const int heights[4] = {26, 38, 20, 32};
    for (int lane = 0; lane < 4; ++lane) {
        const QRectF bar(10 + lane * 12, 50 - heights[lane], 7, heights[lane]);
        QColor color = rf::theme::laneColor(lane);
        QLinearGradient gradient(bar.topLeft(), bar.bottomLeft());
        gradient.setColorAt(0.0, color.lighter(125));
        gradient.setColorAt(1.0, color.darker(115));
        painter.setBrush(gradient);
        painter.drawRoundedRect(bar, 3, 3);
    }

    painter.setPen(QPen(QColor(0xE8, 0xF6, 0xFF, 220), 2));
    painter.drawLine(QPointF(8, 51), QPointF(56, 51));
    painter.end();
    return QIcon(pixmap);
}

bool writeTestWav(const QString &path, int milliseconds)
{
    const int sampleRate = 44100;
    const int sampleCount = sampleRate * milliseconds / 1000;
    const int dataSize = sampleCount * 2;
    QByteArray bytes;
    QDataStream out(&bytes, QIODevice::WriteOnly);
    out.setByteOrder(QDataStream::LittleEndian);
    out.writeRawData("RIFF", 4);
    out << quint32(36 + dataSize);
    out.writeRawData("WAVEfmt ", 8);
    out << quint32(16) << quint16(1) << quint16(1)
        << quint32(sampleRate) << quint32(sampleRate * 2)
        << quint16(2) << quint16(16);
    out.writeRawData("data", 4);
    out << quint32(dataSize);
    for (int i = 0; i < sampleCount; ++i) {
        const double t = double(i) / sampleRate;
        const qint16 sample = qint16(7000.0 * qSin(2.0 * 3.14159265358979323846 * 440.0 * t));
        out << sample;
    }
    QFile file(path);
    return file.open(QIODevice::WriteOnly) && file.write(bytes) == bytes.size();
}

int runSelfTest()
{
    int failures = 0;
    auto check = [&failures](bool condition, const QString &label) {
        if (!condition) {
            ++failures;
            logLine(QStringLiteral("selftest FAIL: ") + label);
        } else {
            logLine(QStringLiteral("selftest ok: ") + label);
        }
    };

    QTemporaryDir temp;
    check(temp.isValid(), QStringLiteral("临时目录创建"));
    if (!temp.isValid())
        return 1;
    qputenv("RHYTHMFORGE_PROJECTS", temp.path().toUtf8());

    rf::ProjectManager &manager = rf::ProjectManager::instance();
    QString error;
    check(manager.initialize(&error), QStringLiteral("工程管理器初始化: ") + error);
    check(manager.projectsRoot().startsWith(temp.path()),
          QStringLiteral("使用独立测试目录: ") + manager.projectsRoot());

    QString folder;
    check(manager.createProject(&folder, &error), QStringLiteral("创建工程: ") + error);
    check(QFileInfo::exists(QDir(folder).filePath(QStringLiteral("project.json"))),
          QStringLiteral("工程 JSON 已创建"));

    rf::Project project;
    check(project.load(folder, &error), QStringLiteral("读取新工程: ") + error);
    check(project.name == QStringLiteral("未命名工程"),
          QStringLiteral("默认名称为未命名工程"));

    project.name = QStringLiteral("自检工程");
    const QString wavPath = temp.filePath(QStringLiteral("tone.wav"));
    check(writeTestWav(wavPath, 600), QStringLiteral("生成测试 WAV"));
    check(project.importAudio(wavPath, &error), QStringLiteral("导入音乐: ") + error);
    check(QFileInfo::exists(project.audioFilePath()), QStringLiteral("音乐已复制到工程目录"));
    project.audioDurationMs = 600;
    project.chart.bpm = 150.0;
    project.chart.scrollSpeed = 7.5;
    project.chart.endTimeMs = 2000;
    project.audioOffsetMs = -1500;

    rf::Note tap;
    tap.type = rf::NoteType::Tap;
    tap.lane = 0;
    tap.timeMs = 500;
    project.chart.addNote(tap);
    rf::Note hold;
    hold.type = rf::NoteType::Hold;
    hold.lane = 2;
    hold.timeMs = 900;
    hold.durationMs = 600;
    hold.speed = 1.25;
    project.chart.addNote(hold);
    check(project.chart.notes.size() == 2, QStringLiteral("添加 Tap/Hold 音符"));
    check(project.save(&error), QStringLiteral("保存工程: ") + error);

    rf::Project loaded;
    check(loaded.load(folder, &error), QStringLiteral("重新读取工程: ") + error);
    check(loaded.name == QStringLiteral("自检工程"), QStringLiteral("工程名称持久化"));
    check(loaded.chart.notes.size() == 2, QStringLiteral("音符数量持久化"));
    check(qAbs(loaded.chart.scrollSpeed - 7.5) < 0.001, QStringLiteral("流速持久化"));
    check(loaded.audioOffsetMs == -1500, QStringLiteral("负数音乐偏移持久化"));
    const rf::Note *loadedHold = nullptr;
    for (const rf::Note &note : loaded.chart.notes) {
        if (note.type == rf::NoteType::Hold)
            loadedHold = &note;
    }
    check(loadedHold && qAbs(loadedHold->speed - 1.25) < 0.001,
          QStringLiteral("单音符倍速持久化"));
    check(QFileInfo::exists(loaded.audioFilePath()), QStringLiteral("工程重载后音乐仍存在"));

    rf::Waveform waveform;
    check(rf::AudioEngine::computeWaveform(loaded.audioFilePath(), &waveform, &error),
          QStringLiteral("波形解析: ") + error);
    check(waveform.valid && !waveform.peaks.isEmpty() && waveform.durationMs > 0,
          QStringLiteral("波形数据有效"));

    loaded.name = QStringLiteral("改名自检");
    check(loaded.save(&error), QStringLiteral("重命名保存: ") + error);
    rf::Project renamed;
    check(renamed.load(folder, &error) && renamed.name == QStringLiteral("改名自检"),
          QStringLiteral("重命名持久化"));

    check(manager.deleteProject(folder, &error), QStringLiteral("删除工程: ") + error);
    check(!QFileInfo::exists(folder), QStringLiteral("工程目录已删除"));

    logLine(failures == 0 ? QStringLiteral("selftest PASS")
                          : QStringLiteral("selftest FAIL count=%1").arg(failures));
    return failures == 0 ? 0 : 1;
}

} // namespace

int main(int argc, char *argv[])
{
#if QT_VERSION < QT_VERSION_CHECK(6, 0, 0)
    QCoreApplication::setAttribute(Qt::AA_EnableHighDpiScaling);
    QCoreApplication::setAttribute(Qt::AA_UseHighDpiPixmaps);
#endif

    QApplication app(argc, argv);
    logLine(QStringLiteral("application created"));
    QApplication::setOrganizationName(QStringLiteral("RhythmForge"));
    QApplication::setApplicationName(QStringLiteral("RhythmForge"));
    QApplication::setApplicationVersion(QStringLiteral("0.1.0"));
    app.setWindowIcon(makeAppIcon());

#if QT_VERSION >= QT_VERSION_CHECK(5, 10, 0)
    if (QStyleFactory::keys().contains(QStringLiteral("Fusion")))
        QApplication::setStyle(QStyleFactory::create(QStringLiteral("Fusion")));
#endif

    QApplication::setFont(rf::theme::uiFont(10));
    app.setStyleSheet(rf::theme::styleSheet());
    logLine(QStringLiteral("theme ready"));

    const QStringList args = QApplication::arguments();
    const bool headless = args.contains(QStringLiteral("--screenshot"))
            || args.contains(QStringLiteral("--selftest"));

    if (args.contains(QStringLiteral("--selftest")))
        return runSelfTest();

    QString storageError;
    if (!rf::ProjectManager::instance().initialize(&storageError)) {
        logLine(QStringLiteral("storage error: ") + storageError);
        if (!headless)
            QMessageBox::warning(nullptr, QStringLiteral("存储位置不可用"),
                                 storageError + QStringLiteral("\n\n制谱器仍可打开，但工程可能无法保存。"));
    } else {
        logLine(QStringLiteral("storage ready: ") + rf::ProjectManager::instance().projectsRoot());
    }

    rf::MainWindow window;
    logLine(QStringLiteral("main window constructed"));
    window.show();
    logLine(QStringLiteral("main window shown"));

    const int openIndex = args.indexOf(QStringLiteral("--open"));
    if (openIndex >= 0 && openIndex + 1 < args.size())
        window.openProjectPath(args.at(openIndex + 1));

    const bool playPreview = args.contains(QStringLiteral("--play-preview"));
    if (playPreview)
        window.previewPlay();

    const int shotIndex = args.indexOf(QStringLiteral("--screenshot"));
    if (shotIndex >= 0 && shotIndex + 1 < args.size()) {
        const QString path = QDir::fromNativeSeparators(args.at(shotIndex + 1));
        const int delay = playPreview ? 5000 : 1400;
        QTimer::singleShot(delay, &app, [&window, path]() {
            logLine(QStringLiteral("screenshot timer fired"));
            const QPixmap pixmap = window.grab();
            const bool ok = pixmap.save(path, "PNG");
            logLine(QStringLiteral("screenshot saved=%1 size=%2x%3 path=%4")
                    .arg(ok).arg(pixmap.width()).arg(pixmap.height()).arg(path));
            QApplication::quit();
        });
    }

    logLine(QStringLiteral("entering event loop"));
    return app.exec();
}
