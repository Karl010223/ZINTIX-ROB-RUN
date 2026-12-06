#pragma once
// Minimaler HTTPS-Client (WinHTTP) für den Web-Menü-Sync.
// Nur GET/PUT mit JSON-Body und X-Token-Header; keine externen Abhängigkeiten.
#include <windows.h>
#include <winhttp.h>
#include <string>
#pragma comment(lib, "winhttp.lib")

namespace web {

// Führt eine Anfrage aus. verb = "GET" oder "PUT". url muss http(s)://host/path sein.
// Füllt outBody + outStatus (HTTP-Code). Rückgabe: true, wenn die Anfrage durchlief
// (outStatus prüfen für 200/401). ASCII-URL/Token vorausgesetzt.
inline bool Request(const std::string& verb, const std::string& url, const std::string& token,
                    const std::string& body, std::string& outBody, int& outStatus) {
    outBody.clear();
    outStatus = 0;

    std::wstring wurl(url.begin(), url.end());
    URL_COMPONENTSW uc;
    wchar_t host[256] = {0}, path[2048] = {0};
    ZeroMemory(&uc, sizeof(uc));
    uc.dwStructSize = sizeof(uc);
    uc.lpszHostName = host;      uc.dwHostNameLength = 255;
    uc.lpszUrlPath  = path;      uc.dwUrlPathLength  = 2047;
    if (!WinHttpCrackUrl(wurl.c_str(), 0, 0, &uc))
        return false;

    const bool https = uc.nScheme == INTERNET_SCHEME_HTTPS;
    const INTERNET_PORT port = uc.nPort;

    HINTERNET hSession = WinHttpOpen(L"Zintix/1.0",
        WINHTTP_ACCESS_TYPE_DEFAULT_PROXY, WINHTTP_NO_PROXY_NAME, WINHTTP_NO_PROXY_BYPASS, 0);
    if (!hSession) return false;
    WinHttpSetTimeouts(hSession, 4000, 4000, 4000, 6000);

    HINTERNET hConnect = WinHttpConnect(hSession, host, port, 0);
    if (!hConnect) { WinHttpCloseHandle(hSession); return false; }

    std::wstring wverb(verb.begin(), verb.end());
    DWORD flags = https ? WINHTTP_FLAG_SECURE : 0;
    HINTERNET hReq = WinHttpOpenRequest(hConnect, wverb.c_str(), path, nullptr,
        WINHTTP_NO_REFERER, WINHTTP_DEFAULT_ACCEPT_TYPES, flags);
    if (!hReq) { WinHttpCloseHandle(hConnect); WinHttpCloseHandle(hSession); return false; }

    std::wstring headers = L"X-Token: " + std::wstring(token.begin(), token.end())
                         + L"\r\nContent-Type: application/json\r\n";

    BOOL ok = WinHttpSendRequest(hReq, headers.c_str(), (DWORD)-1L,
        body.empty() ? WINHTTP_NO_REQUEST_DATA : (LPVOID)body.data(),
        (DWORD)body.size(), (DWORD)body.size(), 0);
    if (ok) ok = WinHttpReceiveResponse(hReq, nullptr);

    if (ok) {
        DWORD code = 0, len = sizeof(code);
        WinHttpQueryHeaders(hReq, WINHTTP_QUERY_STATUS_CODE | WINHTTP_QUERY_FLAG_NUMBER,
            WINHTTP_HEADER_NAME_BY_INDEX, &code, &len, WINHTTP_NO_HEADER_INDEX);
        outStatus = (int)code;

        for (;;) {
            DWORD avail = 0;
            if (!WinHttpQueryDataAvailable(hReq, &avail) || avail == 0) break;
            std::string chunk;
            chunk.resize(avail);
            DWORD read = 0;
            if (!WinHttpReadData(hReq, &chunk[0], avail, &read) || read == 0) break;
            chunk.resize(read);
            outBody += chunk;
        }
    }

    WinHttpCloseHandle(hReq);
    WinHttpCloseHandle(hConnect);
    WinHttpCloseHandle(hSession);
    return ok != FALSE;
}

} // namespace web
