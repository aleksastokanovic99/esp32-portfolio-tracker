#include "WebUi.h"

#include <ESPmDNS.h>
#include <WebServer.h>
#include <uri/UriBraces.h>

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
static const char* kText = "text/plain; charset=utf-8";

// A trade or the settings are a few hundred bytes of JSON. A backup is
// ~250 bytes per trade: 48 KB = ~190 trades, still easy for the RAM.
static const size_t kMaxBodyBytes = 2048;
static const size_t kMaxImportBytes = 48 * 1024;

static const char* methodName() {
    switch (server.method()) {
        case HTTP_GET:    return "GET";
        case HTTP_POST:   return "POST";
        case HTTP_PUT:    return "PUT";
        case HTTP_DELETE: return "DELETE";
        default:          return "other";
    }
}

static void logRequest() {
    Serial.printf("HTTP %s %s\n", methodName(), server.uri().c_str());
}

static void sendReply(const Reply& reply) {
    Serial.printf("  -> %d\n", reply.status);
    if (reply.status == 204) {
        server.send(204);
    } else {
        server.send(reply.status, reply.status < 300 ? kJson : kText, reply.body);
    }
}

// Sends a file that is built into the firmware.
static void sendEmbedded(const uint8_t* start, const uint8_t* end, const char* contentType) {
    logRequest();
    server.send_P(200, contentType, reinterpret_cast<const char*>(start), end - start);
}

// Passes the JSON body of the request to `handler`, after basic checks.
static void handleBody(Reply (*handler)(const String&), size_t maxBytes) {
    logRequest();
    // The WebServer library puts a JSON body into the argument "plain".
    const String& body = server.arg("plain");
    if (body.isEmpty()) {
        sendReply({400, "missing JSON body"});
        return;
    }
    if (body.length() > maxBytes) {
        sendReply({413, "request too large"});
        return;
    }
    sendReply(handler(body));
}

static void handleDeleteTrade() {
    logRequest();
    String idText = server.pathArg(0);  // the {} in /api/trades/{}
    int id = idText.toInt();            // 0 if it isn't a number
    if (id <= 0) {
        sendReply({400, "invalid trade id"});
        return;
    }
    sendReply(api.deleteTrade(id));
}

static void handleNotFound() {
    logRequest();
    bool isApi = server.uri().startsWith("/api/");
    server.send(404, kText, isApi ? "unknown endpoint" : "not found");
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
    server.on("/api/trades", HTTP_POST, [] { handleBody(api.addTrade, kMaxBodyBytes); });
    server.on("/api/trades/import", HTTP_POST,
              [] { handleBody(api.importTrades, kMaxImportBytes); });
    server.on(UriBraces("/api/trades/{}"), HTTP_DELETE, handleDeleteTrade);
    server.on("/api/portfolio", HTTP_GET, [] {
        logRequest();
        server.send(200, kJson, api.portfolioJson());
    });

    server.on("/api/search", HTTP_GET, [] {
        logRequest();
        sendReply(api.search(server.arg("type"), server.arg("q")));
    });

    server.on("/api/settings", HTTP_GET, [] {
        logRequest();
        server.send(200, kJson, api.settingsJson());
    });
    server.on("/api/settings", HTTP_PUT, [] { handleBody(api.saveSettings, kMaxBodyBytes); });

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
