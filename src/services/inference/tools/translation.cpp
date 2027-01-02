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

DecodedTool decodeGlossary(const QJsonObject &args)
{
    if (args.size() == 1)
        return decodeText<GlossaryTranslation>(args);
    auto details = args;
    const auto translation = details.take("translation").toString().trimmed();
    const auto usage = TermUsage::parse(details);
    if (translation.isEmpty() || !usage || !usage->validFor(translation))
        return tl::make_unexpected("error.translationArgs");
    return ToolValue{GlossaryTranslation{translation, *usage}};
}
}

const ToolSpec &writeTranslation()
{
    static const ToolSpec tool{"write_translation",
        "Write the complete translation, or just the final segment after append_translation. Preserve line breaks.",
        translationFields(), decodeText<Translation>};
    return tool;
}

const ToolSpec &appendTranslation()
{
    static const ToolSpec tool{"append_translation",
        "Save one non-final segment of a long translation. Call alone. Include boundary whitespace. "
        "Continue in the next turn and finish with write_translation.",
        translationFields(), decodeText<TranslationPart>};
    return tool;
}

const ToolSpec &writeGlossary()
{
    static const QJsonObject meaning{{"type", "string"}, {"maxLength", 240}};
    static const QJsonObject translation{{"type", "string"}, {"maxLength", 320}};
    static const auto sense = fields({{"meaning", meaning}, {"translation", translation}});
    static const QJsonObject alternatives{{"type", "array"}, {"items", sense},
                                          {"maxItems", TermUsage::maxAlternatives}};
    static const ToolSpec tool{"write_glossary",
        "Save a primary rendering and only distinct additional senses evidenced in the contexts.",
        fields({{"translation", translation}, {"meaning", meaning}, {"alternatives", alternatives}}), decodeGlossary};
    return tool;
}
}
