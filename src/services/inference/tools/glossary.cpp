#include "tool.h"
#include <QJsonArray>

namespace Inference {
namespace {
constexpr int maxCandidates = 32;
constexpr int maxOtherSenses = 64;
constexpr int maxQuote = 320;

DecodedTool decode(const QJsonObject &args)
{
    const auto terms = args["terms"];
    const auto senses = args["other_senses"];
    if (!terms.isArray() || terms.toArray().size() > maxCandidates
        || args.size() != (senses.isUndefined() ? 1 : 2)
        || (!senses.isUndefined() && (!senses.isArray() || senses.toArray().size() > maxOtherSenses)))
        return tl::make_unexpected("error.glossaryArgs");
    Candidates candidates;
    for (const QJsonValue value : senses.toArray()) {
        const auto term = value["term"].toString().trimmed();
        const auto quote = value["quote"].toString().trimmed();
        const int sense = value["sense"].isUndefined() ? 0 : value["sense"].toInt(-1);
        if (value.toObject().size() != (value["sense"].isUndefined() ? 2 : 3)
            || sense < 0 || sense > TermUsage::maxAlternatives || term.isEmpty() || term.size() > 160
            || quote.isEmpty() || quote.size() > maxQuote)
            return tl::make_unexpected("error.glossaryArgs");
        candidates.otherSenses.append({term, quote, sense});
    }
    for (const QJsonValue value : terms.toArray()) {
        const auto term = value["term"].toString().trimmed();
        const auto context = value["context"].toString().simplified();
        const auto kind = value["kind"].toString();
        if (value.toObject().size() != 3 || (kind != "name" && kind != "term" && kind != "uncertain")
            || term.isEmpty() || term.size() > 160 || term.contains('\n')
            || term.contains('\r') || !value["context"].isString() || context.size() > 480)
            return tl::make_unexpected("error.glossaryArgs");
        candidates.terms.append({term, context, kind == "name"});
    }
    return ToolValue{std::move(candidates)};
}
}

const ToolSpec &lookupGlossary()
{
    static const QJsonObject text{{"type", "string"}};
    static const QJsonObject kind{{"type", "string"}, {"enum", QJsonArray{"name", "term", "uncertain"}},
        {"description", "name: unambiguous proper name of a specific entity; term: specialist expression; "
                        "uncertain: insufficient evidence. Capitalization alone is not evidence."}};
    static const auto item = fields({{"term", text}, {"context", text}, {"kind", kind}});
    static const auto exception = fields({
        {"term", QJsonObject{{"type", "string"}, {"description", "Exact inflected key from matches."}}},
        {"sense", QJsonObject{{"type", "integer"}, {"minimum", 0}, {"maximum", TermUsage::maxAlternatives},
            {"description", "1-based index in this term's alternatives; 0 if none applies."}}},
        {"quote", QJsonObject{{"type", "string"}, {"maxLength", maxQuote},
            {"description", "Short unique source phrase containing this occurrence of the term once."}}}
    });
    static const ToolSpec tool{"glossary",
        "Check the sense of each glossary match and collect context for unresolved terms.",
        fields({{"other_senses", QJsonObject{{"type", "array"}, {"items", exception}, {"maxItems", maxOtherSenses},
                    {"description", "Only occurrences where the established rendering means something else. Otherwise []."}}},
                {"terms", QJsonObject{{"type", "array"}, {"items", item}, {"maxItems", maxCandidates}}}}),
        decode};
    return tool;
}
}
