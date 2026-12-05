#include "UiWatchdog.h"

#include <QCoreApplication>
#include <QTimer>

#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
// clang-format off
#include <dbghelp.h>
// clang-format on

#include <algorithm>
#include <atomic>
#include <chrono>
#include <cstdio>
#include <string>
#include <thread>

#include "core/Log.h"

namespace pcm {

namespace {
constexpr int64_t kStallMs = 2000;      // report a freeze after this long
constexpr int64_t kSecondShotMs = 8000; // second stack if it is still frozen
constexpr int64_t kSleepMs = 60000;     // longer gaps are system sleep, not freezes
constexpr int kMaxFrames = 48;

std::atomic<int64_t> g_beatMs{0};
std::atomic<bool> g_run{false};
std::thread g_thread;
HANDLE g_ui = nullptr;
QTimer* g_timer = nullptr;

int64_t nowMs() { return static_cast<int64_t>(GetTickCount64()); }

#if defined(_M_X64)
// Walks a stopped thread's stack with the OS unwinder only: no allocation, no
// locks that the frozen thread might hold. Faults on a damaged stack just end
// the walk.
int unwindStack(CONTEXT* ctx, DWORD64* out, int max) {
    int n = 0;
    __try {
        while (n < max && ctx->Rip) {
            out[n++] = ctx->Rip;
            DWORD64 imageBase = 0;
            PRUNTIME_FUNCTION fn = RtlLookupFunctionEntry(ctx->Rip, &imageBase, nullptr);
            if (!fn) {  // leaf function: the return address is on top of the stack
                ctx->Rip = *reinterpret_cast<const DWORD64*>(ctx->Rsp);
                ctx->Rsp += 8;
            } else {
                PVOID handlerData = nullptr;
                DWORD64 establisher = 0;
                RtlVirtualUnwind(UNW_FLAG_NHANDLER, imageBase, ctx->Rip, fn, ctx, &handlerData, &establisher,
                                 nullptr);
            }
        }
    } __except (EXCEPTION_EXECUTE_HANDLER) {
    }
    return n;
}
#endif

int captureUiStack(DWORD64* out, int max) {
#if defined(_M_X64)
    if (!g_ui || SuspendThread(g_ui) == static_cast<DWORD>(-1)) return 0;
    CONTEXT ctx{};
    ctx.ContextFlags = CONTEXT_FULL;
    int n = 0;
    if (GetThreadContext(g_ui, &ctx)) n = unwindStack(&ctx, out, max);
    ResumeThread(g_ui);  // before anything that may allocate
    return n;
#else
    (void)out;
    (void)max;
    return 0;
#endif
}

std::string describe(HANDLE process, DWORD64 addr) {
    char buf[sizeof(SYMBOL_INFO) + 256] = {};
    auto* sym = reinterpret_cast<SYMBOL_INFO*>(buf);
    sym->SizeOfStruct = sizeof(SYMBOL_INFO);
    sym->MaxNameLen = 255;
    IMAGEHLP_MODULE64 mod{};
    mod.SizeOfStruct = sizeof(mod);
    std::string out = SymGetModuleInfo64(process, addr, &mod) ? mod.ModuleName : "?";
    char tail[64];
    DWORD64 disp = 0;
    if (SymFromAddr(process, addr, &disp, sym)) {
        std::snprintf(tail, sizeof(tail), "+0x%llx", static_cast<unsigned long long>(disp));
        out += "!";
        out += sym->Name;
        out += tail;
    } else {
        std::snprintf(tail, sizeof(tail), "+0x%llx", static_cast<unsigned long long>(addr - mod.BaseOfImage));
        out += tail;
    }
    return out;
}

void watchLoop() {
    const HANDLE process = GetCurrentProcess();
    bool symbols = false;
    bool reported = false, secondShot = false;
    int64_t worst = 0;
    while (g_run.load()) {
        std::this_thread::sleep_for(std::chrono::milliseconds(200));
        const int64_t stall = nowMs() - g_beatMs.load();
        if (stall >= kStallMs && stall < kSleepMs) {
            worst = std::max(worst, stall);
            if (reported && (secondShot || stall < kSecondShotMs)) continue;
            DWORD64 frames[kMaxFrames];
            const int n = captureUiStack(frames, kMaxFrames);
            if (!symbols) {
                SymSetOptions(SYMOPT_UNDNAME | SYMOPT_DEFERRED_LOADS | SYMOPT_FAIL_CRITICAL_ERRORS | SYMOPT_NO_PROMPTS);
                symbols = SymInitialize(process, nullptr, TRUE) == TRUE;
            }
            std::string text;
            for (int i = 0; i < n; ++i) {
                char idx[16];
                std::snprintf(idx, sizeof(idx), "\n  #%02d ", i);
                text += idx;
                text += symbols ? describe(process, frames[i]) : std::to_string(frames[i]);
            }
            PCM_WARN("ui", "UI thread not responding for {} ms. Its call stack:{}", stall, text.empty() ? " (unavailable)" : text);
            if (reported) secondShot = true;
            reported = true;
        } else if (stall < kStallMs && reported) {
            PCM_WARN("ui", "UI thread responsive again after about {} ms", worst);
            reported = secondShot = false;
            worst = 0;
        }
    }
    if (symbols) SymCleanup(process);
}
}  // namespace

void UiWatchdog::start() {
    if (g_run.load()) return;
    DuplicateHandle(GetCurrentProcess(), GetCurrentThread(), GetCurrentProcess(), &g_ui,
                    THREAD_SUSPEND_RESUME | THREAD_GET_CONTEXT | THREAD_QUERY_INFORMATION, FALSE, 0);
    g_beatMs = nowMs();
    g_timer = new QTimer(QCoreApplication::instance());
    g_timer->setInterval(250);
    QObject::connect(g_timer, &QTimer::timeout, g_timer, [] { g_beatMs = nowMs(); });
    g_timer->start();
    g_run = true;
    g_thread = std::thread(watchLoop);
}

void UiWatchdog::stop() {
    g_run = false;
    if (g_thread.joinable()) g_thread.join();
    if (g_ui) {
        CloseHandle(g_ui);
        g_ui = nullptr;
    }
}

}  // namespace pcm
