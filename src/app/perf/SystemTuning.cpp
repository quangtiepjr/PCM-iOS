#include "SystemTuning.h"

#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>

#include "core/Log.h"

namespace pcm::sys {

namespace {
// PROCESS_POWER_THROTTLING_STATE and friends, declared here so the code does
// not depend on the Windows SDK version.
struct PowerThrottlingState {
    ULONG Version;
    ULONG ControlMask;
    ULONG StateMask;
};
constexpr ULONG kPowerThrottlingVersion = 1;
constexpr ULONG kExecutionSpeed = 0x1;
constexpr ULONG kIgnoreTimerResolution = 0x4;
constexpr int kProcessPowerThrottling = 4;  // PROCESS_INFORMATION_CLASS::ProcessPowerThrottling
using SetProcessInformationFn = BOOL(WINAPI*)(HANDLE, int, LPVOID, DWORD);
}  // namespace

void disableBackgroundThrottling() {
    const HMODULE k32 = GetModuleHandleW(L"kernel32.dll");
    const FARPROC proc = k32 ? GetProcAddress(k32, "SetProcessInformation") : nullptr;
    if (!proc) return;  // Windows 7
    const auto setInfo = reinterpret_cast<SetProcessInformationFn>(reinterpret_cast<void*>(proc));
    // ControlMask = the policies we decide; StateMask = 0 turns them off.
    PowerThrottlingState st{kPowerThrottlingVersion, kExecutionSpeed | kIgnoreTimerResolution, 0};
    if (!setInfo(GetCurrentProcess(), kProcessPowerThrottling, &st, sizeof(st))) {
        st.ControlMask = kExecutionSpeed;  // Windows 10 before 21H2 has no timer flag
        if (!setInfo(GetCurrentProcess(), kProcessPowerThrottling, &st, sizeof(st))) {
            PCM_INFO("perf", "power throttling opt-out unavailable (error {})", static_cast<unsigned long>(GetLastError()));
            return;
        }
    }
    PCM_INFO("perf", "Windows power throttling (EcoQoS) disabled for easyMirror");
}

}  // namespace pcm::sys
