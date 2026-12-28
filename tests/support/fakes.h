#pragma once

#include "core/application/session.h"
#include <QPointer>

class FakeCapture final : public Capture
{
public:
    quint64 current = 0;
    void start(quint64 id, CaptureMode, const QString &) override { current = id; }
    void cancel() override {}
    void select(const QString &text)
    {
        emit reading(current, {33, 77});
        emit finished(current, text);
    }
};

class FakeRequester final : public Requester
{
public:
    void start() override { started = true; }
    bool started = false;
};

class FakeFactory final : public RequestFactory
{
public:
    Capabilities features;
    Capabilities translationCapabilities(const QString &) const override { return features; }
    mutable QPointer<FakeRequester> current;
    mutable QList<Lookup> calls;
    CreatedRequest create(const Lookup &query) const override
    {
        calls.append(query);
        auto request = std::make_unique<FakeRequester>();
        current = request.get();
        return std::unique_ptr<Requester>(std::move(request));
    }
};

inline DictionaryEntry sampleEntry()
{
    return {"underlined", "/ˌʌndəˈlaɪnd/",
            {{"形容词", "标有下划线的", "Read the underlined text.", "阅读带下划线的文字。"},
             {"动词", "强调，突出", "She underlined the importance of rest.", "她强调了休息的重要性。"}},
            {"underlined text", "underlined words"}};
}
