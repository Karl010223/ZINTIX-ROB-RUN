#pragma once
#include <string>

namespace KeyValidator {

enum class Result {
    Ok,           // Key valid, HWID accepted
    InvalidKey,   // Key unknown / expired
    HwidMismatch, // Key bound to a different machine
    NetworkError, // Could not reach the server
    ServerError,  // Unexpected server response
};

struct Response {
    Result      result;
    std::string message; // Human-readable status from the server (or local error)
};

// Blocking HTTP POST to the license API.
// Always run this on a background thread.
Response Validate(const std::string& key, const std::string& hwid);

// Persist / restore the last valid key in %APPDATA%\Zintix\rob_run.key
bool        LoadSavedKey(std::string& outKey);
void        SaveKey(const std::string& key);
void        ClearSavedKey();

} // namespace KeyValidator
