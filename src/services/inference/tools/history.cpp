#include "tool.h"

namespace Inference {
namespace {
template<bool remote>
DecodedTool search(const QJsonObject &args)
{
    const auto query = args["query"].toString().simplified();
    if (args.size() != 1 || query.isEmpty() || query.size() > 256)
        return tl::make_unexpected("error.tool");
    return ToolValue{HistorySearch{query, remote}};
}

const auto parameters = fields({{"query", QJsonObject{{"type", "string"}, {"maxLength", 256},
    {"description", "A short phrase from the source to look up."}}}});
}

const ToolSpec &localHistory()
{
    static const ToolSpec tool{"vector_similarity_rrf",
        "Find previous translations by local character vectors and keyword matching with reciprocal rank fusion.",
        parameters, search<false>};
    return tool;
}

const ToolSpec &semanticHistory()
{
    static const ToolSpec tool{"vectored_sematic_search",
        "Find related translations using embedding and reranking models on a shortlist of historical examples.",
        parameters, search<true>};
    return tool;
}
}
