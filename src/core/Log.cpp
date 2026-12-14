#include "Log.h"

#include <QCoreApplication>
#include <QDateTime>
#include <QDir>
#include <QFile>
#include <QTextStream>

namespace rf {

void logLine(const QString &message)
{
    QFile file(QDir(QCoreApplication::applicationDirPath()).filePath(QStringLiteral("rhythmforge.log")));
    if (!file.open(QIODevice::Append | QIODevice::Text))
        return;
    QTextStream stream(&file);
    stream << QDateTime::currentDateTime().toString(Qt::ISODateWithMs)
           << QStringLiteral("  ") << message << QLatin1Char('\n');
}

} // namespace rf
