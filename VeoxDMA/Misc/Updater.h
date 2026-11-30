// ============================================================
// Auto-Updater fuer ZintixRobRun (WinHTTP, keine extra Abhaengigkeit)
// Prueft GitHub Releases von Karl010223/crown-dma-releases.
//
// Ablauf: Release abfragen -> Version vergleichen -> Asset laden ->
// Groesse pruefen -> EXE tauschen -> neu starten.
// Legt man neben die EXE eine Datei "no-update.txt", wird alles
// uebersprungen; praktisch beim Entwickeln.
// ============================================================
#pragma once

#define NOMINMAX
#include <windows.h>
#include <winhttp.h>
#include <iostream>
#include <string>
#include <vector>

#pragma comment(lib, "winhttp.lib")

namespace zx_updater {

// ---- AKTUELLE VERSION ----
static constexpr const char* kCurrentVersion = "1.0.0";

static constexpr const wchar_t* kGithubHost   = L"api.github.com";
// Zeigte auf crown-dma-releases, das Repo aus der Vorlage.  ZINTIX-ROB-RUN
// ist allerdings privat, und dieser Updater schickt kein Token -- die API
// antwortet dann mit 404.  Solange das Repo privat ist, bleibt der Updater
// also wirkungslos; er sagt es nur noch einmal und leise.
static constexpr const wchar_t* kReleasesPath = L"/repos/Karl010223/ZINTIX-ROB-RUN/releases/latest";
static constexpr const char*    kExeName      = "ZintixRobRun";

// Einfaches HTTPS GET; gibt Body zurück
static std::string HttpGet(const wchar_t* host, const wchar_t* path) {
    std::string result;
    HINTERNET session = WinHttpOpen(L"Zintix-Updater/1.0",
        WINHTTP_ACCESS_TYPE_DEFAULT_PROXY,
        WINHTTP_NO_PROXY_NAME, WINHTTP_NO_PROXY_BYPASS, 0);
    if (!session) return result;

    HINTERNET connect = WinHttpConnect(session, host, INTERNET_DEFAULT_HTTPS_PORT, 0);
    if (!connect) { WinHttpCloseHandle(session); return result; }

    HINTERNET request = WinHttpOpenRequest(connect, L"GET", path,
        nullptr, WINHTTP_NO_REFERER,
        WINHTTP_DEFAULT_ACCEPT_TYPES, WINHTTP_FLAG_SECURE);
    if (!request) {
        WinHttpCloseHandle(connect); WinHttpCloseHandle(session); return result;
    }

    WinHttpAddRequestHeaders(request,
        L"User-Agent: ZintixRobRun-Updater/1.0\r\nAccept: application/vnd.github+json\r\n",
        (DWORD)-1, WINHTTP_ADDREQ_FLAG_ADD);

    if (WinHttpSendRequest(request, WINHTTP_NO_ADDITIONAL_HEADERS, 0,
                           WINHTTP_NO_REQUEST_DATA, 0, 0, 0) &&
        WinHttpReceiveResponse(request, nullptr)) {
        DWORD size = 0;
        while (true) {
            WinHttpQueryDataAvailable(request, &size);
            if (!size) break;
            std::vector<char> buf(size + 1, 0);
            DWORD downloaded = 0;
            WinHttpReadData(request, buf.data(), size, &downloaded);
            result.append(buf.data(), downloaded);
        }
    }

    WinHttpCloseHandle(request);
    WinHttpCloseHandle(connect);
    WinHttpCloseHandle(session);
    return result;
}

// HTTPS Download mit 302-Redirect-Support
static bool HttpDownload(const wchar_t* host, const wchar_t* path, const std::string& destPath) {
    HINTERNET session = WinHttpOpen(L"Zintix-Updater/1.0",
        WINHTTP_ACCESS_TYPE_DEFAULT_PROXY,
        WINHTTP_NO_PROXY_NAME, WINHTTP_NO_PROXY_BYPASS, 0);
    if (!session) return false;

    HINTERNET connect = WinHttpConnect(session, host, INTERNET_DEFAULT_HTTPS_PORT, 0);
    if (!connect) { WinHttpCloseHandle(session); return false; }

    HINTERNET request = WinHttpOpenRequest(connect, L"GET", path,
        nullptr, WINHTTP_NO_REFERER,
        WINHTTP_DEFAULT_ACCEPT_TYPES, WINHTTP_FLAG_SECURE);
    if (!request) {
        WinHttpCloseHandle(connect); WinHttpCloseHandle(session); return false;
    }
    WinHttpAddRequestHeaders(request,
        L"User-Agent: ZintixRobRun-Updater/1.0\r\n",
        (DWORD)-1, WINHTTP_ADDREQ_FLAG_ADD);

    bool ok = false;
    if (WinHttpSendRequest(request, WINHTTP_NO_ADDITIONAL_HEADERS, 0,
                           WINHTTP_NO_REQUEST_DATA, 0, 0, 0) &&
        WinHttpReceiveResponse(request, nullptr)) {

        DWORD statusCode = 0;
        DWORD statusSize = sizeof(statusCode);
        WinHttpQueryHeaders(request,
            WINHTTP_QUERY_STATUS_CODE | WINHTTP_QUERY_FLAG_NUMBER,
            nullptr, &statusCode, &statusSize, nullptr);

        // GitHub redirectet Asset-Downloads nach objects.githubusercontent.com
        if (statusCode == 301 || statusCode == 302) {
            wchar_t locationBuf[2048] = {};
            DWORD locationSize = sizeof(locationBuf);
            WinHttpQueryHeaders(request, WINHTTP_QUERY_LOCATION,
                nullptr, locationBuf, &locationSize, nullptr);

            WinHttpCloseHandle(request);
            WinHttpCloseHandle(connect);
            WinHttpCloseHandle(session);

            std::wstring location(locationBuf);
            size_t schemeEnd = location.find(L"://");
            if (schemeEnd == std::wstring::npos) return false;
            size_t hostStart = schemeEnd + 3;
            size_t pathStart = location.find(L"/", hostStart);
            if (pathStart == std::wstring::npos) return false;

            std::wstring newHost = location.substr(hostStart, pathStart - hostStart);
            std::wstring newPath = location.substr(pathStart);
            return HttpDownload(newHost.c_str(), newPath.c_str(), destPath);
        }

        HANDLE file = CreateFileA(destPath.c_str(), GENERIC_WRITE, 0,
            nullptr, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, nullptr);
        if (file != INVALID_HANDLE_VALUE) {
            DWORD size = 0;
            while (true) {
                WinHttpQueryDataAvailable(request, &size);
                if (!size) break;
                std::vector<char> buf(size);
                DWORD downloaded = 0;
                WinHttpReadData(request, buf.data(), size, &downloaded);
                DWORD written = 0;
                WriteFile(file, buf.data(), downloaded, &written, nullptr);
            }
            CloseHandle(file);
            ok = true;
        }
    }

    WinHttpCloseHandle(request);
    WinHttpCloseHandle(connect);
    WinHttpCloseHandle(session);
    return ok;
}

// Extrahiert String-Wert aus JSON (kein Parser nötig für flache Felder)
static std::string JsonExtract(const std::string& json, const std::string& key) {
    std::string searchKey = "\"" + key + "\"";
    auto pos = json.find(searchKey);
    if (pos == std::string::npos) return {};
    pos = json.find("\"", pos + searchKey.size());
    if (pos == std::string::npos) return {};
    ++pos;
    auto end = json.find("\"", pos);
    if (end == std::string::npos) return {};
    return json.substr(pos, end - pos);
}

// Semver-Vergleich: "v1.2.3" > "1.1.9" → true
static bool IsNewer(const std::string& remote, const std::string& current) {
    auto parse = [](const std::string& v) -> std::tuple<int, int, int> {
        int maj = 0, min = 0, pat = 0;
        const char* s = v.c_str();
        if (*s == 'v' || *s == 'V') ++s;
        sscanf_s(s, "%d.%d.%d", &maj, &min, &pat);
        return { maj, min, pat };
    };
    auto [rmaj, rmin, rpat] = parse(remote);
    auto [cmaj, cmin, cpat] = parse(current);
    if (rmaj != cmaj) return rmaj > cmaj;
    if (rmin != cmin) return rmin > cmin;
    return rpat > cpat;
}

// Beim Programmstart aufrufen — prüft GitHub und ersetzt EXE falls Update vorhanden
inline void CheckAndUpdate() {
    char selfProbe[MAX_PATH] = {};
    GetModuleFileNameA(nullptr, selfProbe, MAX_PATH);

    // Reste eines vorherigen Updates wegraeumen (ging erst nach dem Neustart).
    DeleteFileA((std::string(selfProbe) + ".old").c_str());

    {
        std::string dir(selfProbe);
        const auto cut = dir.find_last_of("\\/");
        if (cut != std::string::npos) dir.resize(cut + 1);
        if (GetFileAttributesA((dir + "no-update.txt").c_str()) != INVALID_FILE_ATTRIBUTES) {
            return;
        }
    }


    std::string body = HttpGet(kGithubHost, kReleasesPath);
    if (body.empty()) {
        std::cout << "  update kein Kontakt zu GitHub, uebersprungen\n";
        return;
    }

    std::string remoteTag = JsonExtract(body, "tag_name");
    std::string assetUrl  = JsonExtract(body, "browser_download_url");

    if (remoteTag.empty()) {
        std::cout << "  update kein Release gefunden, uebersprungen\n";
        return;
    }


    if (!IsNewer(remoteTag, kCurrentVersion)) {
        std::cout << "  update aktuell (" << kCurrentVersion << ")\n";
        return;
    }

    std::cout << "  update " << remoteTag << " verfuegbar, lade herunter...\n";

    // Falls browser_download_url leer: im assets-Array suchen
    if (assetUrl.empty()) {
        size_t dlPos = body.find("browser_download_url");
        while (dlPos != std::string::npos) {
            size_t urlStart = body.find("\"", dlPos + 22);
            if (urlStart == std::string::npos) break;
            ++urlStart;
            size_t urlEnd = body.find("\"", urlStart);
            if (urlEnd == std::string::npos) break;
            std::string url = body.substr(urlStart, urlEnd - urlStart);
            if (url.find(kExeName) != std::string::npos) { assetUrl = url; break; }
            dlPos = body.find("browser_download_url", urlEnd);
        }
    }

    if (assetUrl.empty()) {
        std::cerr << "  update kein passendes Asset (" << kExeName << ")\n";
        return;
    }

    char selfPath[MAX_PATH] = {};
    GetModuleFileNameA(nullptr, selfPath, MAX_PATH);
    std::string tmpPath = std::string(selfPath) + ".new";
    std::string oldPath = std::string(selfPath) + ".old";

    // URL parsen
    std::wstring wUrl(assetUrl.begin(), assetUrl.end());
    size_t schemeEnd = wUrl.find(L"://");
    if (schemeEnd == std::wstring::npos) { std::cerr << "[updater] Ungültige URL.\n"; return; }
    size_t hostStart = schemeEnd + 3;
    size_t pathStart = wUrl.find(L"/", hostStart);
    if (pathStart == std::wstring::npos) { std::cerr << "[updater] Ungültige URL.\n"; return; }

    std::wstring dlHost = wUrl.substr(hostStart, pathStart - hostStart);
    std::wstring dlPath = wUrl.substr(pathStart);

    if (!HttpDownload(dlHost.c_str(), dlPath.c_str(), tmpPath)) {
        std::cerr << "[updater] Download fehlgeschlagen.\n";
        DeleteFileA(tmpPath.c_str());
        return;
    }

    // Größe prüfen (> 100 KB)
    HANDLE hCheck = CreateFileA(tmpPath.c_str(), GENERIC_READ, FILE_SHARE_READ,
        nullptr, OPEN_EXISTING, 0, nullptr);
    if (hCheck != INVALID_HANDLE_VALUE) {
        DWORD sz = GetFileSize(hCheck, nullptr);
        CloseHandle(hCheck);
        if (sz < 100 * 1024) {
            std::cerr << "[updater] Download zu klein (" << sz << " B) – abgebrochen.\n";
            DeleteFileA(tmpPath.c_str());
            return;
        }
    }

    std::cout << "  update heruntergeladen, Neustart\n";
    Sleep(500);

    // Die laufende EXE kann nicht ueberschrieben, aber umbenannt werden.
    if (!MoveFileExA(selfPath, oldPath.c_str(), MOVEFILE_REPLACE_EXISTING)) {
        std::cerr << "[updater] Konnte die laufende Datei nicht umbenennen (Fehler "
                  << GetLastError() << ") - Update abgebrochen.\n";
        DeleteFileA(tmpPath.c_str());
        return;
    }
    if (!MoveFileExA(tmpPath.c_str(), selfPath, MOVEFILE_REPLACE_EXISTING)) {
        // Ohne diesen Rueckweg waere jetzt gar keine EXE mehr da.
        const DWORD err = GetLastError();
        MoveFileExA(oldPath.c_str(), selfPath, MOVEFILE_REPLACE_EXISTING);
        std::cerr << "[updater] Tausch fehlgeschlagen (Fehler " << err
                  << ") - alte Version wiederhergestellt.\n";
        DeleteFileA(tmpPath.c_str());
        return;
    }
    // Beim naechsten Start weggeraeumt; jetzt ist die Datei noch gemappt.
    MoveFileExA(oldPath.c_str(), nullptr, MOVEFILE_DELAY_UNTIL_REBOOT);

    STARTUPINFOA si = {};
    si.cb = sizeof(si);
    PROCESS_INFORMATION pi = {};
    if (CreateProcessA(selfPath, nullptr, nullptr, nullptr, FALSE, 0,
                       nullptr, nullptr, &si, &pi)) {
        CloseHandle(pi.hProcess);
        CloseHandle(pi.hThread);
        ExitProcess(0);
    } else {
        std::cerr << "[updater] Neustart fehlgeschlagen – bitte manuell neu starten.\n";
    }
}

} // namespace zx_updater
