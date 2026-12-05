#include "CrashHandler.h"

#include <QDir>

#include <exception>
#include <string>

#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
// clang-format off
#include <dbghelp.h>
// clang-format on

#include "core/Log.h"

namespace pcm {
namespace {

std::wstring g_dir;

LONG WINAPI onUnhandled(EXCEPTION_POINTERS* info) {
    SYSTEMTIME t;
    GetLocalTime(&t);
    wchar_t name[128];
    swprintf_s(name, L"\\pcm-ios-%04d%02d%02d-%02d%02d%02d.dmp", t.wYear, t.wMonth, t.wDay, t.wHour, t.wMinute,
               t.wSecond);
    const std::wstring path = g_dir + name;
    HANDLE f = CreateFileW(path.c_str(), GENERIC_WRITE, 0, nullptr, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, nullptr);
    if (f != INVALID_HANDLE_VALUE) {
        MINIDUMP_EXCEPTION_INFORMATION mei{GetCurrentThreadId(), info, FALSE};
        MiniDumpWriteDump(GetCurrentProcess(), GetCurrentProcessId(), f,
                          static_cast<MINIDUMP_TYPE>(MiniDumpWithIndirectlyReferencedMemory | MiniDumpWithThreadInfo),
                          &mei, nullptr, nullptr);
        CloseHandle(f);
    }
    PCM_CRITICAL("crash", "unhandled exception 0x{} — minidump written",
                 static_cast<unsigned long>(info && info->ExceptionRecord ? info->ExceptionRecord->ExceptionCode : 0));
    log::shutdown();
    return EXCEPTION_EXECUTE_HANDLER;
}

void onTerminate() {
    std::string what = "unknown";
    if (auto e = std::current_exception()) {
        try {
            std::rethrow_exception(e);
        } catch (const std::exception& ex) {
            what = ex.what();
        } catch (...) {
        }
    }
    PCM_CRITICAL("crash", "std::terminate: {}", what);
    log::shutdown();
    RaiseException(0xE0504D31 /* 'PM1' */, EXCEPTION_NONCONTINUABLE, 0, nullptr);
}

}  // namespace

void installCrashHandler(const QString& crashDir) {
    QDir().mkpath(crashDir);
    g_dir = QDir::toNativeSeparators(crashDir).toStdWString();
    SetUnhandledExceptionFilter(onUnhandled);
    std::set_terminate(onTerminate);
}

}  // namespace pcm
