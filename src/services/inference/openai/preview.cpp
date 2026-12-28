#include "preview.h"
#include <QCoreApplication>
#include <QJsonArray>
#include <QJsonDocument>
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
bool Preview::summary(const QString &id, int index, int part, const QString &fragment, bool append)
{
    // Summary parts can arrive as deltas, complete text, or a final reasoning item.
    // Keep only the start of the current part, never raw reasoning or encrypted content.
    const bool changed = !thinking || id != reasoningId || index != reasoningIndex || part != summaryIndex;
    thinking = true;
    reasoningId = id;
    reasoningIndex = index;
    summaryIndex = part;
    if (changed || !append) {
        heading.clear();
        headingComplete = false;
    }
    if (headingComplete)
        return changed;

    for (const auto ch : fragment) {
        if (heading.isEmpty() && ch.isSpace())
            continue;
        if (ch == '\n' || ch == '\r' || ch == QChar::LineSeparator || ch == QChar::ParagraphSeparator) {
            headingComplete = true;
            break;
        }
        heading += ch;
        if (heading.size() >= 120 || (heading.size() > 4 && heading.startsWith("**") && heading.endsWith("**"))) {
            headingComplete = true;
            break;
        }
    }
    return true;
}

bool Preview::item(const QJsonValue &item, int index, const Inference::ToolSpec *tool, Inference::PreviewMode mode)
{
    if (item["type"] == "reasoning") {
        const auto parts = item["summary"].toArray();
        if (!parts.isEmpty())
            return summary(item["id"].toString(), index, parts.size() - 1, parts.last()["text"].toString(), false);
        if (!thinking || reasoningId != item["id"].toString() || reasoningIndex != index)
            return summary(item["id"].toString(), index, 0, {}, false);
        return false;
    }
    if (!tool)
        return false;
    const bool announced = !tools.contains(tool->name);
    if (announced)
        tools.append(tool->name);
    if (mode == Inference::PreviewMode::None || tool != &Inference::writeTranslation())
        return announced;
    // Some gateways acknowledge a completed item without repeating its arguments.
    if (!announced && item["arguments"].toString().isEmpty())
        return false;
    translationIndex = index;
    translationId = item["id"].toString();
    arguments = item["arguments"].toString();
    return true;
}

bool Preview::update(const QJsonObject &event, Inference::PreviewMode mode)
{
    const auto type = event["type"].toString();
    const auto index = event["output_index"].toInt(-1);
    if (type == "response.reasoning_summary_text.delta" || type == "response.reasoning_summary_text.done"
        || type == "response.reasoning_summary_part.added" || type == "response.reasoning_summary_part.done") {
        const bool delta = type == "response.reasoning_summary_text.delta";
        const auto value = event.contains("part") ? event["part"]["text"] : event[delta ? "delta" : "text"];
        if (type.endsWith(".done") && value.toString().isEmpty())
            return false;
        return summary(event["item_id"].toString(), index, event["summary_index"].toInt(), value.toString(), delta);
    }
    if (mode == Inference::PreviewMode::None)
        return false;
    if (type == "response.output_text.delta" && mode == Inference::PreviewMode::WithTextFallback) {
        text += event["delta"].toString();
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
    else if (!event["arguments"].toString().isEmpty())
        arguments = event["arguments"].toString();
    else
        return false;
    return true;
}

QString Preview::translation() const
{
    const auto prefix = translationPrefix(arguments);
    return prefix.isEmpty() ? text : prefix;
}

QStringList Preview::progress(int turn) const
{
    auto title = heading.simplified();
    static const QRegularExpression markers(R"(^[ #*_]+|[ *_]+$)");
    title.remove(markers);
    if (!title.isEmpty() && title.back().isHighSurrogate())
        title.chop(1);
    QStringList lines;
    if (!title.isEmpty())
        lines.append(qtTrId("result.thinking") + " " + title);
    else if (thinking && tools.isEmpty())
        lines.append(qtTrId("result.thinking"));
    for (const auto &name : tools)
        lines.append(qtTrId("result.tool") + " #" + QString::number(turn) + " · " + name);
    return lines;
}
}
