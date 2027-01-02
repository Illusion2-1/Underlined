#include "stream.h"
#include "core/log.h"
#include "services/providers.h"
#include "../models.h"

namespace {
class ApiStream final : public OpenAI::Stream
{
public:
    ApiStream(QNetworkAccessManager &network, const InferenceInput &input)
        : Stream(network, input, Route::ApiKey),
          request(input.baseUrl.resolved(QUrl("responses")))
    {
        request.setRawHeader("Authorization", "Bearer " + input.apiKey.trimmed().toUtf8());
    }
    void startTurn() override { post(request); }

private:
    QNetworkRequest request;
};
}

void registerOpenAI(ApiFactory &factory, QNetworkAccessManager &network)
{
    ApiInfo info{"openai-responses", "OpenAI Responses", "OPENAI_API_KEY", "OpenAI", "https://api.openai.com/v1"};
    info.models = std::make_shared<Inference::Models>(network, Inference::Models::OpenAI);
    info.defaultModel = "gpt-4.1-mini";
    factory.addInference(info, [&network](const InferenceInput &input) -> CreatedRequest {
        if (input.model.trimmed().isEmpty()) {
            Log::write(Log::Warning, "openai.model_missing");
            return tl::make_unexpected(qtTrId("error.model"));
        }
        if (!HttpRequester::validKey(input.apiKey))
            return tl::make_unexpected(qtTrId("error.key"));
        return std::unique_ptr<Requester>(new ApiStream(network, input));
    }, ApiFactory::defaultInference | Capability::ImageInput);
}
