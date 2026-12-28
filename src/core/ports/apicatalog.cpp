#include "apicatalog.h"
#include <algorithm>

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

int ApiCatalog::count(View view) const
{
    return std::count_if(services.cbegin(), services.cend(), [view](const ApiInfo &s) { return s.supports(view); });
}

const ApiInfo *ApiCatalog::find(View view, const QString &id) const
{
    for (const auto &service : services)
        if (service.id == id && service.supports(view))
            return &service;
    return nullptr;
}

Capabilities ApiCatalog::capabilities(View view, const QString &id) const
{
    const auto *service = find(view, id);
    return service ? service->capabilities : Capabilities{};
}

bool ApiCatalog::offline(const Settings &settings) const
{
    return capabilities(View::Translation, settings.translator).testFlag(Capability::Offline);
}

bool ApiCatalog::usesChatGpt(const Settings &settings) const
{
    const auto *translator = find(View::Translation, settings.translator);
    const auto *dictionary = find(View::Dictionary, settings.dictionary);
    return !offline(settings) && ((translator && translator->chatgpt) || (dictionary && dictionary->chatgpt));
}
