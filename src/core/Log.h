#pragma once

#include <QString>

namespace rf {

/// Appends a timestamped line to rhythmforge.log next to the executable.
void logLine(const QString &message);

} // namespace rf
