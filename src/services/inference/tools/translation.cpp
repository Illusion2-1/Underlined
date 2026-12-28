#include "tool.h"

namespace Inference {
namespace {
template<class Value>
DecodedTool decodeText(const QJsonObject &args)
{
    const auto text = args["translation"].toString();
    if (args.size() != 1 || text.trimmed().isEmpty())
        return tl::make_unexpected("error.translationArgs");
    return ToolValue{Value{text}};
}

QJsonObject translationFields()
{
    return fields({{"translation", QJsonObject{{"type", "string"}}}});
}
}

const ToolSpec &writeTranslation()
{
    static const ToolSpec tool{"write_translation",
        "Write only the translated text, preserving line breaks.",
        translationFields(), decodeText<Translation>};
    return tool;
}

const ToolSpec &writeGlossary()
{
    static const ToolSpec tool{"write_glossary",
        "Save the single preferred rendering for this pending term.",
        translationFields(), decodeText<GlossaryTranslation>};
    return tool;
}
}
