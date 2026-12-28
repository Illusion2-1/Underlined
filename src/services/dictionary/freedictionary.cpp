#include "services/providers.h"
#include "core/log.h"
#include "services/network/httprequester.h"
#include <QJsonArray>
#include <QJsonObject>
#include <QRegularExpression>

namespace {
LookupResult parse(const QJsonDocument &response)
{
    LookupOutput output;
    for (const QJsonValue entry : response.array()) {
        DictionaryEntry word;
        word.term = entry["word"].toString();
        word.pronunciation = entry["phonetic"].toString();
        for (const QJsonValue meaning : entry["meanings"].toArray()) {
            for (const QJsonValue sense : meaning["definitions"].toArray()) {
                const auto text = sense["definition"].toString().trimmed();
                if (!text.isEmpty())
                    word.senses.append({meaning["partOfSpeech"].toString(), text,
                                        sense["example"].toString(), {}});
            }
        }
        if (!word.senses.isEmpty())
            output.entries.append(word);
    }
    if (output.entries.isEmpty())
        return tl::make_unexpected(qtTrId("error.noDefinition"));
    return output;
}
}

void registerFreeDictionary(ApiFactory &factory, QNetworkAccessManager &network)
{
    factory.addDictionary({"free-dictionary", "Free Dictionary", {}, {}},
                          [&network](const DictionaryInput &input) -> CreatedRequest {
        static const QRegularExpression word("^[a-zA-Z][a-zA-Z'-]{0,79}$");
        if (!word.match(input.term).hasMatch()) {
            Log::write(Log::Warning, "dictionary.invalid_term", {{"reason", "single_word_required"}});
            return tl::make_unexpected(qtTrId("error.singleWord"));
        }
        const QUrl url("https://api.dictionaryapi.dev/api/v2/entries/en/" + input.term.toLower());
        return HttpRequester::get(network, url, parse, qtTrId("error.notFound"));
    });
}
