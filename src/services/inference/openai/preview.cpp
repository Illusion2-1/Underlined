#include "preview.h"
#include <QRegularExpression>

namespace {
// Only expose a string from write_translation. Close the unfinished string locally
// for Qt's JSON decoder, leaving split escapes for the next chunk.
QString translationPrefix(const QString &arguments)
{
    static const QRegularExpression prefix(R"(^\s*\{\s*"translation"\s*:\s*")");
    const auto match = prefix.match(arguments);
    if (!match.hasMatch())
        return {};
    const auto begin = match.capturedEnd();
    auto end = begin;
    while (end < arguments.size() && arguments[end] != '"') {
        if (arguments[end] != '\\') {
            ++end;
            continue;
        }
        const auto length = end + 1 < arguments.size() && arguments[end + 1] == 'u' ? 6 : 2;
        if (end + length > arguments.size())
            break;
        end += length;
    }
    const auto json = "[\"" + arguments.mid(begin, end - begin).toUtf8() + "\"]";
    auto value = QJsonDocument::fromJson(json)[0].toString();
    if (!value.isEmpty() && value.back().isHighSurrogate())
        value.chop(1);
    return value;
}
}

namespace OpenAI {
bool Preview::update(const QJsonObject &event, Route route, Inference::PreviewMode mode)
{
    if (mode == Inference::PreviewMode::None)
        return false;
    const auto type = event["type"].toString();
    if (mode == Inference::PreviewMode::TranslationOnly
        && (type == "response.output_text.delta" || type == "response.reasoning_summary_text.delta"))
        return false;
    if (type == "response.output_text.delta") {
        text += event["delta"].toString();
        return true;
    }
    if (type == "response.reasoning_summary_text.delta") {
        summary += event["delta"].toString();
        return true;
    }

    const auto index = event["output_index"].toInt(-1);
    if (type == "response.output_item.added" || type == "response.output_item.done") {
        const auto item = event["item"];
        if (item["type"] != "function_call" || item["name"] != Inference::writeTranslation().name
            || !validNamespace(route, item))
            return false;
        translationIndex = index;
        translationId = item["id"].toString();
        arguments = item["arguments"].toString();
        return true;
    }

    // Parallel dictionary calls can interleave their argument events with the translation.
    if (type != "response.function_call_arguments.delta" && type != "response.function_call_arguments.done")
        return false;
    const auto id = event["item_id"].toString();
    if (id.isEmpty() || translationId.isEmpty()) {
        if (index < 0 || index != translationIndex)
            return false;
    } else if (id != translationId || (index >= 0 && translationIndex >= 0 && index != translationIndex)) {
        return false;
    }
    if (type == "response.function_call_arguments.delta")
        arguments += event["delta"].toString();
    else
        arguments = event["arguments"].toString();
    return true;
}

QString Preview::takeChangedText()
{
    auto previewText = translationPrefix(arguments);
    if (previewText.isEmpty())
        previewText = text.isEmpty() ? summary : text;
    if (previewText.isEmpty() || previewText == lastPreview)
        return {};
    lastPreview = previewText;
    return previewText;
}
}
