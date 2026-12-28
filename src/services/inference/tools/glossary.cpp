#include "tool.h"
#include <QJsonArray>

namespace Inference {
namespace {
constexpr int maxCandidates = 32;

DecodedTool decode(const QJsonObject &args)
{
    const auto terms = args["terms"];
    if (args.size() != 1 || !terms.isArray() || terms.toArray().size() > maxCandidates)
        return tl::make_unexpected("error.glossaryArgs");
    Candidates candidates;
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
    static const ToolSpec tool{"glossary",
        "Look up source terms and collect context for unresolved ones.",
        fields({{"terms", QJsonObject{{"type", "array"}, {"items", item}, {"maxItems", maxCandidates}}}}),
        decode, ToolKind::Intermediate};
    return tool;
}
}
