#include "services/providers.h"
#include "core/log.h"
#include "services/network/httprequester.h"
#include <QJsonArray>
#include <QJsonObject>
#include <QRegularExpression>
#include <QSet>
#include <QTimer>
#include <QXmlStreamReader>
#include <QXmlStreamWriter>

namespace {
Quota characters(const QJsonObject &data, const QString &prefix)
{
    const auto count = data[prefix + "character_count"].toInteger(-1);
    const auto limit = data[prefix + "character_limit"].toInteger(-1);
    if (count < 0 || limit < 0)
        return {};
    // DeepL returns 10^12 when no cost control limit has been set.
    return {count, limit == 1000000000000LL ? -1 : limit};
}

void fetchUsage(QNetworkAccessManager &network, const QUrl &base, const QString &key,
                QObject *context, QuotaCallback done)
{
    if (key.trimmed().isEmpty() || key.contains('\r') || key.contains('\n')) {
        Log::write(Log::Debug, "deepl.quota_failed", {{"reason", "invalid_key"}});
        return done(tl::make_unexpected(qtTrId("error.key")));
    }
    QNetworkRequest request(base.resolved(QUrl("usage")));
    request.setAttribute(QNetworkRequest::RedirectPolicyAttribute, QNetworkRequest::ManualRedirectPolicy);
    request.setRawHeader("Authorization", "DeepL-Auth-Key " + key.trimmed().toUtf8());
    request.setRawHeader("User-Agent", "Underlined/0.1");
    auto *reply = network.get(request);
    QTimer::singleShot(15000, reply, &QNetworkReply::abort);
    QObject::connect(context, &QObject::destroyed, reply, [reply, context] {
        reply->disconnect(context);
        if (!reply->isFinished())
            reply->abort();
    });
    QObject::connect(reply, &QNetworkReply::finished, reply, &QObject::deleteLater);
    QObject::connect(reply, &QNetworkReply::finished, context, [reply, done] {
        const auto error = HttpRequester::error(reply);
        if (!error.message.isEmpty()) {
            Log::write(Log::Debug, "deepl.quota_failed", {{"reason", error.reason},
                       {"http_status", reply->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt()},
                       {"network_error", int(reply->error())}});
            return done(tl::make_unexpected(error.message));
        }
        const auto data = QJsonDocument::fromJson(reply->readAll()).object();
        Quotas quotas;
        quotas.characters = characters(data, {});
        quotas.keyCharacters = characters(data, "api_key_");
        if (quotas.characters.used < 0) {
            Log::write(Log::Debug, "deepl.quota_failed", {{"reason", "invalid_response"}});
            return done(tl::make_unexpected(qtTrId("quota.invalid")));
        }
        done(quotas);
    });
}

QString protectTerms(const TranslationInput &input)
{
    QString xml;
    QXmlStreamWriter writer(&xml);
    writer.writeStartElement("text");
    qsizetype offset = 0;
    int index = 0;
    for (const auto &match : input.matches) {
        writer.writeCharacters(input.text.mid(offset, match.offset - offset));
        writer.writeStartElement("term");
        writer.writeAttribute("id", QString::number(index++));
        writer.writeCharacters(match.source);
        writer.writeEndElement();
        offset = match.offset + match.source.size();
    }
    writer.writeCharacters(input.text.mid(offset));
    writer.writeEndElement();
    return xml;
}

QString withoutMarkers(QString text)
{
    // A damaged response can still contain a complete translation. Strip only
    // our transport tags, before decoding escaped literals from the selection.
    static const QRegularExpression marker(R"(</?(?:text|term)(?:\s[^<>]*)?/?>)");
    text.remove(marker);
    return text.replace("&lt;", "<").replace("&gt;", ">").replace("&quot;", "\"")
        .replace("&apos;", "'").replace("&amp;", "&");
}

QString restoreTerms(const QString &text, const QList<TermMatch> &matches)
{
    // DeepL can return an XML fragment, or plain text without any of our tags.
    if (!text.contains('<') && !text.contains('&'))
        return text;
    // A document declaration or DTD must stay outside the synthetic root.
    const bool document = text.startsWith("<?xml") || text.startsWith("<!DOCTYPE");
    QXmlStreamReader xml(document ? text : "<text>" + text + "</text>");
    QString translated;
    QSet<int> seen;
    while (!xml.atEnd()) {
        xml.readNext();
        if (xml.isDTD())
            return {};
        if (xml.isCharacters()) {
            translated += xml.text();
        } else if (xml.isStartElement() && xml.name() == u"term") {
            bool valid = false;
            auto index = xml.attributes().value("id").toInt(&valid);
            const auto content = xml.readElementText();
            if (!valid || index < 0 || index >= matches.size() || seen.contains(index)) {
                // Without a usable id, only an exact, still-unclaimed source
                // spelling inside the tag is a reliable replacement anchor.
                index = 0;
                while (index < matches.size() && (seen.contains(index) || matches[index].source != content))
                    ++index;
            }
            if (index < matches.size()) {
                seen.insert(index);
                translated += matches[index].rendering();
            } else {
                translated += content;
            }
        } else if (xml.isStartElement() && xml.name() != u"text") {
            return withoutMarkers(text);
        }
    }
    // Never discard a translation or retry it solely because tags went missing.
    return xml.hasError() ? withoutMarkers(text) : translated;
}

LookupResult parse(const QJsonDocument &response, const QList<TermMatch> &matches)
{
    auto text = response.object()["translations"][0]["text"].toString().trimmed();
    if (!matches.isEmpty())
        text = restoreTerms(text, matches).trimmed();
    if (text.isEmpty())
        return tl::make_unexpected(qtTrId("error.noText"));
    return LookupOutput{text, {}};
}
}

void registerDeepL(ApiFactory &factory, QNetworkAccessManager &network)
{
    const auto adapter = [&network](const TranslationInput &input) {
        QJsonObject payload{{"text", QJsonArray{input.text}}, {"target_lang", input.language}};
        // DeepL accepts region/script variants for targets, but only base codes for sources.
        if (input.sourceLanguage != "AUTO")
            payload["source_lang"] = input.sourceLanguage.section('-', 0, 0);
        if (!input.matches.isEmpty()) {
            payload["text"] = QJsonArray{protectTerms(input)};
            payload["tag_handling"] = "xml";
            payload["ignore_tags"] = QJsonArray{"term"};
        }
        return HttpRequester::postJson(network, input.baseUrl.resolved(QUrl("translate")),
                                       "DeepL-Auth-Key", input.apiKey, payload,
                                       [matches = input.matches](const QJsonDocument &response) {
            return parse(response, matches);
        });
    };
    const auto usage = [&network](const QUrl &base, const QString &key, QObject *context, QuotaCallback done) {
        fetchUsage(network, base, key, context, done);
    };
    factory.addTranslation({"deepl-free", "DeepL Free", "DEEPL_AUTH_KEY", "DeepL",
                            "https://api-free.deepl.com/v2", usage}, adapter);
    factory.addTranslation({"deepl-pro", "DeepL Pro", "DEEPL_AUTH_KEY", "DeepL",
                            "https://api.deepl.com/v2", usage}, adapter);
}
