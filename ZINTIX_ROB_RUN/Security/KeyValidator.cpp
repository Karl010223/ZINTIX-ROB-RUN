#include "pch.h"
#include "KeyValidator.h"
#include "XorStr.h"
#include <winhttp.h>
#include <filesystem>

#pragma comment(lib, "winhttp.lib")

namespace KeyValidator {

// ── API endpoint ──────────────────────────────────────────────────────────
static constexpr const wchar_t* kApiHost = L"zintix-tool-licenses.karlhecht10.workers.dev";
static constexpr const wchar_t* kApiPath = L"/verify"; // existing route in the license worker

// ── Helpers ───────────────────────────────────────────────────────────────

static std::filesystem::path GetKeyPath()
{
    char appdata[MAX_PATH] = {};
    DWORD sz = GetEnvironmentVariableA("APPDATA", appdata, MAX_PATH);
    if (!sz) return {};
    std::filesystem::path dir = std::string(appdata) + "\\Zintix";
    std::error_code ec;
    std::filesystem::create_directories(dir, ec);
    return dir / "rob_run.key";
}

// ── Public API ────────────────────────────────────────────────────────────

Response Validate(const std::string& key, const std::string& hwid)
{
    // ── Timing guard ─────────────────────────────────────────────────────────
    // A real HTTPS round-trip takes at minimum ~20 ms (≈ 60 M cycles on 3 GHz).
    // If a debugger/patcher skips the network call and returns early, the delta
    // will be tiny → we silently kill the process.
    const uint64_t tsStart = static_cast<uint64_t>(__rdtsc());

    // Build JSON body — field name is "device" per the license worker API
    std::string body =
        "{\"product\":\"rob-run\",\"key\":\"" + key +
        "\",\"device\":\"" + hwid + "\"}";

    HINTERNET hSession = WinHttpOpen(
        L"ZintixRobRun/1.0",
        WINHTTP_ACCESS_TYPE_DEFAULT_PROXY,
        WINHTTP_NO_PROXY_NAME,
        WINHTTP_NO_PROXY_BYPASS,
        0);
    if (!hSession)
        return { Result::NetworkError, "Connection failed (session)" };

    HINTERNET hConnect = WinHttpConnect(
        hSession, kApiHost, INTERNET_DEFAULT_HTTPS_PORT, 0);
    if (!hConnect) {
        WinHttpCloseHandle(hSession);
        return { Result::NetworkError, "Connection failed (connect)" };
    }

    HINTERNET hRequest = WinHttpOpenRequest(
        hConnect,
        L"POST", kApiPath,
        nullptr, WINHTTP_NO_REFERER,
        WINHTTP_DEFAULT_ACCEPT_TYPES,
        WINHTTP_FLAG_SECURE);
    if (!hRequest) {
        WinHttpCloseHandle(hConnect);
        WinHttpCloseHandle(hSession);
        return { Result::NetworkError, "Connection failed (request)" };
    }

    // Set a 10-second resolve/send timeout so the tool doesn't hang
    DWORD timeout = 10000;
    WinHttpSetOption(hRequest, WINHTTP_OPTION_RESOLVE_TIMEOUT,   &timeout, sizeof(timeout));
    WinHttpSetOption(hRequest, WINHTTP_OPTION_CONNECT_TIMEOUT,   &timeout, sizeof(timeout));
    WinHttpSetOption(hRequest, WINHTTP_OPTION_SEND_TIMEOUT,      &timeout, sizeof(timeout));
    WinHttpSetOption(hRequest, WINHTTP_OPTION_RECEIVE_TIMEOUT,   &timeout, sizeof(timeout));

    std::wstring headers = L"Content-Type: application/json\r\n";
    BOOL ok = WinHttpSendRequest(
        hRequest,
        headers.c_str(), (DWORD)headers.size(),
        (LPVOID)body.c_str(), (DWORD)body.size(), (DWORD)body.size(),
        0);
    if (!ok) {
        WinHttpCloseHandle(hRequest);
        WinHttpCloseHandle(hConnect);
        WinHttpCloseHandle(hSession);
        return { Result::NetworkError, "Send failed" };
    }

    if (!WinHttpReceiveResponse(hRequest, nullptr)) {
        WinHttpCloseHandle(hRequest);
        WinHttpCloseHandle(hConnect);
        WinHttpCloseHandle(hSession);
        return { Result::NetworkError, "No response received" };
    }

    // Check HTTP status code
    DWORD statusCode = 0;
    DWORD statusSize = sizeof(statusCode);
    WinHttpQueryHeaders(hRequest,
        WINHTTP_QUERY_STATUS_CODE | WINHTTP_QUERY_FLAG_NUMBER,
        WINHTTP_HEADER_NAME_BY_INDEX,
        &statusCode, &statusSize, WINHTTP_NO_HEADER_INDEX);

    // Read response body
    std::string responseBody;
    DWORD bytesAvail = 0;
    while (WinHttpQueryDataAvailable(hRequest, &bytesAvail) && bytesAvail > 0) {
        std::string chunk(bytesAvail, '\0');
        DWORD bytesRead = 0;
        WinHttpReadData(hRequest, chunk.data(), bytesAvail, &bytesRead);
        chunk.resize(bytesRead);
        responseBody += chunk;
        bytesAvail = 0;
    }

    WinHttpCloseHandle(hRequest);
    WinHttpCloseHandle(hConnect);
    WinHttpCloseHandle(hSession);

    if (responseBody.empty())
        return { Result::NetworkError, "Empty server response" };

    // ── Timing check ─────────────────────────────────────────────────────────
    // Fewer than 50 M cycles means the whole HTTP round-trip was suspiciously
    // fast (patched/skipped). Kill silently — no message box, no crash dialog.
    {
        const uint64_t tsEnd   = static_cast<uint64_t>(__rdtsc());
        const uint64_t elapsed = tsEnd - tsStart;
        if (elapsed < 50'000'000ULL)
            ::ExitProcess(0);
    }

    // Parse JSON — worker returns { valid, reason } where reason is one of:
    //   "other_device" | "revoked" | "expired" | "wrong_product" | "bad_request" | "unknown"
    try {
        auto j = json::parse(responseBody);
        const bool valid        = j.value("valid", false);
        std::string reason      = j.value("reason", std::string("unknown"));

        if (valid)
            return { Result::Ok, "Key validated" };

        // Map worker reason codes to user-facing messages and result types
        if (reason == "other_device")
            return { Result::HwidMismatch,  "Key is bound to a different machine" };
        if (reason == "expired")
            return { Result::InvalidKey,    "Key has expired" };
        if (reason == "revoked")
            return { Result::InvalidKey,    "Key has been revoked" };
        if (reason == "wrong_product")
            return { Result::InvalidKey,    "Key is not valid for this product" };

        return { Result::InvalidKey, "Invalid key (" + reason + ")" };
    }
    catch (...) {
        return { Result::ServerError, "Invalid server response (parse error)" };
    }
}

bool LoadSavedKey(std::string& outKey, const std::string& hwid)
{
    auto path = GetKeyPath();
    if (path.empty()) return false;
    // Read as binary — file contains XOR-encrypted bytes
    std::ifstream f(path, std::ios::binary);
    if (!f) return false;
    std::string cipher((std::istreambuf_iterator<char>(f)),
                        std::istreambuf_iterator<char>());
    if (cipher.empty()) return false;
    // XOR-decrypt using HWID as key (cyclic)
    outKey.resize(cipher.size());
    for (size_t i = 0; i < cipher.size(); ++i)
        outKey[i] = static_cast<char>(
            static_cast<unsigned char>(cipher[i]) ^
            static_cast<unsigned char>(hwid[i % hwid.size()]));
    // Trim trailing whitespace / CR LF that may have been stored
    while (!outKey.empty() && (outKey.back() == '\r' || outKey.back() == '\n' || outKey.back() == ' '))
        outKey.pop_back();
    return !outKey.empty();
}

void SaveKey(const std::string& key, const std::string& hwid)
{
    auto path = GetKeyPath();
    if (path.empty()) return;
    // XOR-encrypt the key bytes with the HWID (cyclic) before writing
    std::string cipher(key.size(), '\0');
    for (size_t i = 0; i < key.size(); ++i)
        cipher[i] = static_cast<char>(
            static_cast<unsigned char>(key[i]) ^
            static_cast<unsigned char>(hwid[i % hwid.size()]));
    std::ofstream f(path, std::ios::trunc | std::ios::binary);
    if (f) f.write(cipher.data(), static_cast<std::streamsize>(cipher.size()));
}

void ClearSavedKey()
{
    auto path = GetKeyPath();
    if (path.empty()) return;
    std::error_code ec;
    std::filesystem::remove(path, ec);
}

} // namespace KeyValidator
