#include "HttpFetch.h"

#include <HTTPClient.h>
#include <WiFiClientSecure.h>

bool httpsGet(const char* url, String& body, String& error,
              const char* headerName, const char* headerValue) {
    WiFiClientSecure client;
    // Verify the server's certificate against the root CA bundle built into
    // the ESP32 framework (based on Mozilla's list, like a browser uses).
    // The connection fails if the certificate chain doesn't lead to one of
    // those roots - e.g. someone impersonating the API server to steal a key.
    client.useBuiltinCACertBundle();

    HTTPClient http;
    http.setTimeout(10000);  // ms
    if (!http.begin(client, url)) {
        error = "invalid URL";
        return false;
    }
    if (headerName != nullptr && headerValue != nullptr) {
        // HTTPClient::addHeader silently ignores "User-Agent" - it has its own setter.
        if (String(headerName).equalsIgnoreCase("User-Agent")) {
            http.setUserAgent(headerValue);
        } else {
            http.addHeader(headerName, headerValue);
        }
    }

    int status = http.GET();
    bool ok = false;
    if (status == HTTP_CODE_OK) {
        body = http.getString();
        ok = true;
    } else if (status < 0) {
        // Negative codes are connection problems (DNS, TLS, timeout...).
        error = HTTPClient::errorToString(status);
        // The TLS layer knows more, e.g. why a certificate was rejected.
        char tlsError[100];
        if (client.lastError(tlsError, sizeof(tlsError)) != 0) {
            // Log the URL without its query string - it may contain an API key.
            String shownUrl(url);
            int query = shownUrl.indexOf('?');
            if (query >= 0) shownUrl = shownUrl.substring(0, query);
            Serial.printf("TLS error for %s: %s\n", shownUrl.c_str(), tlsError);
        }
    } else {
        error = "HTTP " + String(status);
    }
    http.end();
    return ok;
}
