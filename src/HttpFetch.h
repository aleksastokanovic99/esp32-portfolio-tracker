// Downloads text from an HTTPS URL - the networking part that lib/prices
// deliberately leaves out. The downloaded JSON is then handed to the
// pure C++ parsers in lib/prices.

#pragma once

#include <Arduino.h>

// Sends an HTTPS GET request. On HTTP 200 stores the response body in
// `body` and returns true; otherwise describes the problem in `error`.
// An optional extra header (e.g. an API key) can be passed.
// Blocks until the response arrives or the 10 s timeout expires.
bool httpsGet(const char* url, String& body, String& error,
              const char* headerName = nullptr, const char* headerValue = nullptr);
