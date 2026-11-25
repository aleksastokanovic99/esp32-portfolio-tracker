#include "Search.h"

#include <cstring>

#include "HttpFetch.h"
#include "secrets.h"

namespace search {

bool find(const String& type, const String& query, std::vector<SymbolMatch>& matches,
          String& error) {
    String q = urlEncode(query.c_str()).c_str();
    String body;

    if (type == "CRYPTO") {
        String url = "https://api.coingecko.com/api/v3/search?query=" + q;
        // Same optional demo key as the price requests (template value = no key).
        bool hasKey = std::strncmp(COINGECKO_API_KEY, "your-", 5) != 0;
        if (!httpsGet(url.c_str(), body, error, hasKey ? "x-cg-demo-api-key" : nullptr,
                      hasKey ? COINGECKO_API_KEY : nullptr)) {
            return false;
        }
        if (!parseCoinGeckoSearch(body.c_str(), matches)) {
            Serial.println("  unexpected response: " + body.substring(0, 200));
            error = "unexpected CoinGecko response";
            return false;
        }
        return true;
    }

    String url = "https://query1.finance.yahoo.com/v1/finance/search?q=" + q +
                 "&quotesCount=10&newsCount=0&listsCount=0";
    // Yahoo rejects requests that don't look like a browser (HTTP 429).
    if (!httpsGet(url.c_str(), body, error, "User-Agent", "Mozilla/5.0")) {
        return false;
    }
    if (!parseYahooSearch(body.c_str(), matches)) {
        Serial.println("  unexpected response: " + body.substring(0, 200));
        error = "unexpected Yahoo response";
        return false;
    }
    return true;
}

}  // namespace search
