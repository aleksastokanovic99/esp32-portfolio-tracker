// Board settings changed from the phone, stored as /settings.json:
//   {"hideAmounts":true}
// Same JSON for GET / PUT /api/settings.

#pragma once

#include <string>

struct Settings {
    // The web "Hide" button: amounts are masked on the page AND the display.
    bool hideAmounts = false;
};

// Reads settings JSON. A PUT may send only some fields: missing ones keep
// their value in `settings`. Returns false (and leaves `settings` untouched)
// for invalid JSON or a field of the wrong type.
bool parseSettings(const char* json, Settings& settings, std::string& error);

std::string settingsToJson(const Settings& settings);
