#include "apicatalog.h"

QUrl parseBaseUrl(const QString &value)
{
    const QUrl url(value.trimmed(), QUrl::StrictMode);
    const auto host = url.host();
    const bool local = host == "localhost" || host == "127.0.0.1" || host == "::1";
    if (!url.isValid() || host.isEmpty() || url.authority().contains('@') ||
        url.hasQuery() || url.hasFragment() || url.port() == 0 ||
        (url.scheme() != "https" && !(local && url.scheme() == "http")))
        return {};

    // Resolve relative API routes under the configured path, including any proxy prefix.
    auto encoded = url.toEncoded();
    while (encoded.endsWith('/'))
        encoded.chop(1);
    return QUrl::fromEncoded(encoded + '/');
}
