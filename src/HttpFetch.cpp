#include "HttpFetch.h"

#include <HTTPClient.h>
#include <WiFiClientSecure.h>

bool httpsGet(const char* url, String& body, String& error,
              const char* headerName, const char* headerValue) {
    WiFiClientSecure client;
    // TODO(security): the connection is encrypted, but the server's
    // certificate is NOT verified, so we can't be sure we talk to the real
    // server. Acceptable while we only fetch public prices; must be replaced
    // with certificate verification before any API key is sent.
    client.setInsecure();

    HTTPClient http;
    http.setTimeout(10000);  // ms
    if (!http.begin(client, url)) {
        error = "invalid URL";
        return false;
    }
    if (headerName != nullptr && headerValue != nullptr) {
        http.addHeader(headerName, headerValue);
    }

    int status = http.GET();
    bool ok = false;
    if (status == HTTP_CODE_OK) {
        body = http.getString();
        ok = true;
    } else if (status < 0) {
        // Negative codes are connection problems (DNS, TLS, timeout...).
        error = HTTPClient::errorToString(status);
    } else {
        error = "HTTP " + String(status);
    }
    http.end();
    return ok;
}
