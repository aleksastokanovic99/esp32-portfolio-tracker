#include "WebUi.h"

#include <ESPmDNS.h>
#include <WebServer.h>

// The page files, built into the firmware by PlatformIO (embed_files). The
// linker names them after their path: web/app.js -> _binary_web_app_js_start.
extern const uint8_t indexHtmlStart[] asm("_binary_web_index_html_start");
extern const uint8_t indexHtmlEnd[] asm("_binary_web_index_html_end");
extern const uint8_t appJsStart[] asm("_binary_web_app_js_start");
extern const uint8_t appJsEnd[] asm("_binary_web_app_js_end");
extern const uint8_t styleCssStart[] asm("_binary_web_style_css_start");
extern const uint8_t styleCssEnd[] asm("_binary_web_style_css_end");

namespace webui {

static WebServer server(80);
static Api api;
static bool mdnsStarted = false;

static const char* kJson = "application/json; charset=utf-8";

static void logRequest() {
    Serial.printf("HTTP %s %s\n", server.method() == HTTP_GET ? "GET" : "other",
                  server.uri().c_str());
}

// Sends a file that is built into the firmware.
static void sendEmbedded(const uint8_t* start, const uint8_t* end, const char* contentType) {
    logRequest();
    server.send_P(200, contentType, reinterpret_cast<const char*>(start), end - start);
}

static void handleNotFound() {
    logRequest();
    if (server.uri().startsWith("/api/")) {
        // Adding/deleting trades and the symbol search come in the next steps.
        server.send(501, "text/plain; charset=utf-8",
                    "Not available on the board yet - use the dev server for this for now.");
        return;
    }
    server.send(404, "text/plain; charset=utf-8", "not found");
}

void begin(const Api& handlers) {
    api = handlers;

    server.on("/", HTTP_GET, [] {
        sendEmbedded(indexHtmlStart, indexHtmlEnd, "text/html; charset=utf-8");
    });
    server.on("/index.html", HTTP_GET, [] {
        sendEmbedded(indexHtmlStart, indexHtmlEnd, "text/html; charset=utf-8");
    });
    server.on("/app.js", HTTP_GET, [] {
        sendEmbedded(appJsStart, appJsEnd, "application/javascript; charset=utf-8");
    });
    server.on("/style.css", HTTP_GET, [] {
        sendEmbedded(styleCssStart, styleCssEnd, "text/css; charset=utf-8");
    });

    server.on("/api/trades", HTTP_GET, [] {
        logRequest();
        server.send(200, kJson, api.tradesJson());
    });
    server.on("/api/portfolio", HTTP_GET, [] {
        logRequest();
        server.send(200, kJson, api.portfolioJson());
    });

    server.onNotFound(handleNotFound);
    server.begin();
    Serial.println("Web server started on port 80");
}

void onWifiConnected() {
    if (mdnsStarted) return;  // mDNS follows WiFi reconnects by itself
    if (MDNS.begin(kHostName)) {
        MDNS.addService("http", "tcp", 80);
        mdnsStarted = true;
        Serial.printf("mDNS: http://%s.local\n", kHostName);
    } else {
        Serial.println("mDNS failed to start - use the IP address");
    }
}

void handle() {
    server.handleClient();
}

}  // namespace webui
