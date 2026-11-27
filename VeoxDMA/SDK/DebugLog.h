#pragma once
#include <cstdio>
#include <cstdint>
#include <cstdarg>
#include <ctime>
#include <mutex>
#include <windows.h>
#include "BuildId.h"

namespace DebugLog {

inline std::mutex& Mutex() { static std::mutex m; return m; }

inline FILE* Open() {
    static FILE* f = nullptr;
    if (f) return f;
    CreateDirectoryA("C:\\Zintix", nullptr);
    CreateDirectoryA("C:\\Zintix\\RobRun", nullptr);
    CreateDirectoryA("C:\\Zintix\\RobRun\\debug", nullptr);
    // Rotation bei 2 MB.  Ohne sie waechst die Datei ueber Tage: die zuletzt
    // geschickte hatte 19000 Zeilen aus mehreren Tagen, und eine Zeile von
    // gestern Abend wurde fuer die aktuelle Session gehalten.  Eine Generation
    // bleibt als debug.prev.log erhalten, damit ein Absturz samt Vorgeschichte
    // nachvollziehbar bleibt.
    {
        WIN32_FILE_ATTRIBUTE_DATA fad{};
        if (GetFileAttributesExA("C:\\Zintix\\RobRun\\debug\\debug.log",
                                 GetFileExInfoStandard, &fad)) {
            const unsigned long long size =
                (static_cast<unsigned long long>(fad.nFileSizeHigh) << 32) | fad.nFileSizeLow;
            if (size > 2ull * 1024 * 1024) {
                DeleteFileA("C:\\Zintix\\RobRun\\debug\\debug.prev.log");
                MoveFileA("C:\\Zintix\\RobRun\\debug\\debug.log",
                          "C:\\Zintix\\RobRun\\debug\\debug.prev.log");
            }
        }
    }
    f = fopen("C:\\Zintix\\RobRun\\debug\\debug.log", "a");
    if (f) {
        // Build-Stempel vom Compiler.  Die Datei wird im Modus "a" geoeffnet
        // und nie geleert, also haengen alle Sessions seit Tagen hintereinander
        // -- ohne diese Zeile ist nicht zu erkennen, welche EXE eine Session
        // geschrieben hat, und eine alte Zeile wird fuer eine neue gehalten.
        // ZX_BUILD_ID ist die von der CI eingespritzte Git-Commit-ID: im
        // Gegensatz zu __DATE__ (friert bei Compiler-Cache ein) wechselt sie
        // garantiert mit jedem Build, so dass eindeutig erkennbar ist, welcher
        // Build eine Session geschrieben hat.
        fprintf(f, "\n=== SESSION START (pid %lu) === Build %s (compiled %s %s) ===\n",
                GetCurrentProcessId(), ZX_BUILD_ID, __DATE__, __TIME__);
        fflush(f);
    }
    return f;
}

inline void Log(const char* fmt, ...) {
    std::lock_guard<std::mutex> lock(Mutex());
    FILE* f = Open();
    if (!f) return;
    SYSTEMTIME st;
    GetLocalTime(&st);
    fprintf(f, "[%02d:%02d:%02d.%03d] ", st.wHour, st.wMinute, st.wSecond, st.wMilliseconds);
    va_list args;
    va_start(args, fmt);
    vfprintf(f, fmt, args);
    va_end(args);
    fprintf(f, "\n");
    // Frueher stand hier ein fflush pro Zeile.  Log() haelt dabei einen
    // globalen Mutex, also blockierte jeder loggende Thread alle anderen fuer
    // einen Platten-Syscall -- bei Log-Schueben serialisierte das Reader,
    // Aim-Worker und Render-Thread gegeneinander.  Jetzt hoechstens alle
    // 500 ms.  Main.cpp meldet den Prozessabbruch ueber Flush(), damit nach
    // einem Absturz trotzdem das Ende in der Datei steht.
    static std::uint64_t s_lastFlush = 0;
    const std::uint64_t nowMs = GetTickCount64();
    if (nowMs - s_lastFlush >= 500) {
        s_lastFlush = nowMs;
        fflush(f);
    }
}

// Erzwungenes Schreiben, fuer Programmende und Fehlerpfade.
inline void Flush() {
    std::lock_guard<std::mutex> lock(Mutex());
    if (FILE* f = Open()) fflush(f);
}

} // namespace DebugLog

#define DLOG(...) DebugLog::Log(__VA_ARGS__)
