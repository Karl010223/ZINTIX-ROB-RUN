#pragma once
#include <windows.h>
#include <intrin.h>

namespace AntiDebug {

// Returns true if a debugger is attached (either standard or remote).
// Intentionally header-only so it inlines at every call site — harder to
// patch a single location.
inline bool IsBeingDebugged()
{
    if (::IsDebuggerPresent())
        return true;
    BOOL remote = FALSE;
    ::CheckRemoteDebuggerPresent(::GetCurrentProcess(), &remote);
    return !!remote;
}

// Corrupt the HWID string in-place so the server rejects it silently.
// Calling this instead of ExitProcess gives no obvious crash for the cracker
// to notice; validation just always fails with "Key is bound to a different machine."
inline void PoisonHwid(std::string& hwid)
{
    for (auto& c : hwid)
        c = static_cast<char>(c ^ 0xAB);
}

} // namespace AntiDebug
