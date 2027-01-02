#include "codec.h"
#include "core/domain/types.h"
#include <QSet>
#include <utility>

namespace Gemini {
namespace {
QJsonObject thinkingConfig(const InferenceInput &input)
{
    const auto &effort = input.reasoningEffort;
    QJsonObject config;
    if (input.wantsSummary())
        config["includeThoughts"] = true;
    if (!Settings::effortLevels.contains(effort))
        return config;

    if (input.model.startsWith("gemini-3")) {
        // Gemini 3 cannot turn thinking off. Pro models have a higher minimum than Flash.
        const bool pro = input.model.contains("-pro");
        if (effort == "minimal" || effort == "none")
            config["thinkingLevel"] = pro ? "LOW" : "MINIMAL";
        else if (effort == "low" || effort == "medium")
            config["thinkingLevel"] = effort.toUpper();
        else
            config["thinkingLevel"] = "HIGH";
    } else {
        static const QHash<QString, int> budgets{{"none", 0}, {"minimal", 512}, {"low", 1024},
            {"medium", 4096}, {"high", 8192}, {"xhigh", 16384}, {"max", 24576}};
        config["thinkingBudget"] = budgets.value(effort);
    }
    return config;
}
}

Codec::Codec(const InferenceInput &input)
    : run(input), thinking(thinkingConfig(input)), streamArguments(input.model.startsWith("gemini-3"))
{
    QJsonArray parts{QJsonObject{{"text", plan().content}}};
    if (!plan().jpeg.isEmpty()) {
        QJsonObject image{{"mimeType", "image/jpeg"}, {"data", QString::fromLatin1(plan().jpeg.toBase64())}};
        parts.append(QJsonObject{{"inlineData", image}});
    }
    contents.append(QJsonObject{{"role", "user"}, {"parts", parts}});
}

bool Codec::streamsTranslation() const
{
    // Argument streaming applies to every declared tool. Both translation
    // functions share the same single-string schema.
    return streamArguments && plan().preview != Inference::PreviewMode::None
        && plan().tools.specs.size() == 2 && plan().tools.find(Inference::appendTranslation().name);
}

QJsonObject Codec::requestBody(bool includeExamples) const
{
    QJsonArray declarations;
    for (const auto *tool : plan().tools.specs) {
        declarations.append(QJsonObject{{"name", tool->name}, {"description", tool->description},
                                        {"parametersJsonSchema", tool->parameters}});
    }
    const QJsonObject instruction{{"parts", QJsonArray{QJsonObject{{"text", plan().instructions}}}}};
    QJsonObject calling{{"mode", "ANY"}};
    if (streamsTranslation())
        calling["streamFunctionCallArguments"] = true;
    auto replay = contents;
    if (!includeExamples && examplesIndex >= 0) {
        auto result = replay.at(examplesIndex)["parts"][0]["functionResponse"].toObject();
        result["response"] = QJsonObject{{"examples", QJsonArray{}}};
        replay[examplesIndex] = QJsonObject{{"role", "user"},
            {"parts", QJsonArray{QJsonObject{{"functionResponse", result}}}}};
    }
    QJsonObject body{{"systemInstruction", instruction}, {"contents", replay},
                     {"tools", QJsonArray{QJsonObject{{"functionDeclarations", declarations}}}},
                     {"toolConfig", QJsonObject{{"functionCallingConfig", calling}}}};
    QJsonObject config;
    if (!thinking.isEmpty())
        config["thinkingConfig"] = thinking;
    if (plan().outputLimit)
        config["maxOutputTokens"] = plan().outputLimit;
    if (!config.isEmpty())
        body["generationConfig"] = config;
    return body;
}

Inference::Outcome Codec::complete(const QJsonArray &parts)
{
    QList<Inference::ToolCall> calls;
    QSet<QString> ids;
    for (const QJsonValue part : parts) {
        const auto call = part["functionCall"];
        if (call.isUndefined()) {
            if (!part["text"].isString() && !part["thoughtSignature"].isString())
                return run.invalid("error.tool");
            continue;
        }
        if (part["thought"].toBool() || !call["args"].isObject() || call["willContinue"].toBool()
            || !call["partialArgs"].isUndefined())
            return run.invalid("error.tool");
        if (!call["id"].isUndefined()) {
            const auto id = call["id"].toString();
            if (id.isEmpty() || ids.contains(id))
                return run.invalid("error.tool");
            ids.insert(id);
        }
        calls.append({call["name"].toString(), call["args"].toObject()});
    }
    auto outcome = run.advance(calls);
    if (segmentStart >= 0 && std::holds_alternative<Inference::Correction>(outcome)) {
        while (contents.size() > segmentStart)
            contents.removeLast();
        segmentStart = -1;
    }
    const auto *reply = std::get_if<Inference::ToolReply>(&outcome);
    if (reply || std::holds_alternative<Inference::HistorySearch>(outcome)) {
        if (segmentStart < 0 && !run.plan().prefix.isEmpty())
            segmentStart = contents.size();
        // Signatures belong to their original parts, not to the turn or the function name.
        contents.append(QJsonObject{{"role", "model"}, {"parts", parts}});
        for (const QJsonValue part : parts)
            if (part["functionCall"].isObject())
                pending.append(part["functionCall"]);
        if (reply)
            appendOutput(reply->output);
    }
    return outcome;
}

void Codec::appendOutput(const QJsonObject &output)
{
    if (output.contains("examples"))
        examplesIndex = contents.size();
    QJsonArray parts;
    for (const QJsonValue call : std::as_const(pending)) {
        QJsonObject response{{"name", call["name"]}, {"response", output}};
        if (call["id"].isString())
            response["id"] = call["id"];
        parts.append(QJsonObject{{"functionResponse", response}});
    }
    contents.append(QJsonObject{{"role", "user"}, {"parts", parts}});
    pending = {};
}
}
