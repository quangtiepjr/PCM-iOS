#pragma once

#include <QString>

namespace pcm {

// Writes a minidump (%LOCALAPPDATA%\easyMirror\crash\*.dmp) and flushes the log
// on unhandled SEH exceptions and std::terminate.
void installCrashHandler(const QString& crashDir);

}  // namespace pcm
