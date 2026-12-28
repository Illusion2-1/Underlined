#include "client.h"
#include "storage/appsettings.h"
#include "core/log.h"
#include "services/inference/openai/stream.h"
#include "services/providers.h"

namespace {
class ChatGptStream final : public OpenAI::Stream
{
public:
    ChatGptStream(QNetworkAccessManager &network, const std::shared_ptr<ChatGpt::Client> &client,
                  const InferenceInput &input)
        : Stream(network, input, Route::ChatGpt), client(client)
    {
        connect(client.get(), &ChatGptAccount::accountChanged, this, [this] {
            fail({qtTrId("chatgpt.signInRequired"), false, "account_changed"});
        });
    }

    void start() override
    {
        client->access(this, [this](TextResult token) {
            if (!token)
                return fail({token.error(), false, "access_unavailable"});
            post(ChatGpt::request(QUrl("https://api.openai.com/v1/responses"), *token));
        });
    }

private:
    Failure failure(QNetworkReply *reply, const QJsonObject &body) override
    {
        return client->failure(reply, body);
    }

    const std::shared_ptr<ChatGpt::Client> client;
};
}

void registerChatGpt(ApiFactory &factory, QNetworkAccessManager &network)
{
    auto client = std::make_shared<ChatGpt::Client>(network, AppSettings::directory());
    factory.addInference({"chatgpt", "ChatGPT", {}, "ChatGPT", {}, {}, {}, client},
                         [&network, client](const InferenceInput &input) -> CreatedRequest {
        const auto problem = client->problem();
        if (!problem.isEmpty()) {
            Log::write(Log::Warning, "chatgpt.not_ready");
            return tl::make_unexpected(problem);
        }
        auto selected = input;
        selected.model = client->model();
        if (input.task == InferenceTask::Glossary && !input.resolution.model.isEmpty()) {
            const auto models = client->state()["models"].toList();
            for (const auto &model : models)
                if (model.toMap()["id"] == input.resolution.model)
                    selected.model = input.resolution.model;
            if (selected.model != input.resolution.model)
                return tl::make_unexpected(qtTrId("chatgpt.modelsError"));
        }
        return std::unique_ptr<Requester>(new ChatGptStream(network, client, selected));
    }, ApiFactory::defaultInference | Capability::ImageInput);
}
