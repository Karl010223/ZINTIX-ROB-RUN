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

// Persist / restore the last valid key in %APPDATA%\Zintix\rob_run.key.
// The key bytes are XOR-encrypted with the HWID before writing so a plain
// hex-editor can't read or reuse the key file on another machine.
bool        LoadSavedKey(std::string& outKey, const std::string& hwid);
void        SaveKey(const std::string& key, const std::string& hwid);
void        ClearSavedKey();

} // namespace KeyValidator
