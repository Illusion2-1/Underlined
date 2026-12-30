#include "streambody.h"

namespace Inference {
bool StreamBody::looksLikeJson() const
{
    return !startedEvents && QByteArrayView(buffer).trimmed().startsWith('{');
}

std::optional<QJsonObject> StreamBody::nextEvent()
{
    // Decode only complete SSE frames so UTF-8 sequences may span network reads.
    while (true) {
        const auto newline = buffer.indexOf('\n', offset);
        if (newline < 0) {
            buffer.remove(0, offset);
            offset = 0;
            return std::nullopt;
        }
        const auto line = QByteArrayView(buffer).sliced(offset, newline - offset).trimmed();
        offset = newline + 1;
        if (line.startsWith("data:")) {
            startedEvents = true;
            if (!data.isEmpty())
                data += '\n';
            data += line.sliced(5).trimmed();
        } else if (line.isEmpty() && !data.isEmpty()) {
            const auto event = QJsonDocument::fromJson(data).object();
            data.clear();
            return event;
        }
    }
}
}
