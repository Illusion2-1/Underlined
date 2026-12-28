#include "tool.h"
#include <QJsonArray>

namespace Inference {
namespace {
QJsonObject dictionaryFields()
{
    const QJsonObject text{{"type", "string"}};
    const auto sense = fields({{"part_of_speech", text}, {"definition", text},
                               {"example", text}, {"example_translation", text}});
    return fields({
        {"term", text}, {"pronunciation", text},
        {"senses", QJsonObject{{"type", "array"}, {"items", sense}, {"minItems", 1}}},
        {"collocations", QJsonObject{{"type", "array"}, {"items", text}}}
    });
}

DecodedTool decode(const QJsonObject &args)
{
    if (args.size() != 4 || !args["pronunciation"].isString() || !args["collocations"].isArray())
        return tl::make_unexpected("error.dictionaryArgs");
    DictionaryEntry entry;
    entry.term = args["term"].toString().trimmed();
    entry.pronunciation = args["pronunciation"].toString().trimmed();
    for (const QJsonValue value : args["senses"].toArray()) {
        const auto item = value.toObject();
        if (item.size() != 4 || !item["part_of_speech"].isString() ||
            !item["example"].isString() || !item["example_translation"].isString())
            return tl::make_unexpected("error.dictionaryArgs");
        DictionarySense sense{item["part_of_speech"].toString().trimmed(),
                              item["definition"].toString().trimmed(),
                              item["example"].toString().trimmed(),
                              item["example_translation"].toString().trimmed()};
        if (sense.definition.isEmpty() || sense.example.isEmpty() != sense.exampleTranslation.isEmpty())
            return tl::make_unexpected("error.dictionaryArgs");
        entry.senses.append(sense);
    }
    if (entry.term.isEmpty() || entry.senses.isEmpty())
        return tl::make_unexpected("error.dictionaryArgs");
    for (const QJsonValue phrase : args["collocations"].toArray()) {
        const auto text = phrase.toString().trimmed();
        if (text.isEmpty())
            return tl::make_unexpected("error.dictionaryArgs");
        entry.collocations.append(text);
    }
    return ToolValue{std::move(entry)};
}
}

const ToolSpec &writeDictionary()
{
    static const ToolSpec tool{"write_dictionary",
        "Write a dictionary entry with distinct senses, usage examples and "
        "their translations. For a sentence, explain its key terms in context. "
        "Use empty strings for inapplicable pronunciation, part of speech or "
        "example pairs and an empty array when there are no collocations.",
        dictionaryFields(), decode};
    return tool;
}
}
