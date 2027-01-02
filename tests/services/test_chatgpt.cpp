#include "storage/sqliteglossary.h"
#include "core/application/glossaryservice.h"
#include "storage/appsettings.h"
#include "services/inference/chatgpt/client.h"
#include "services/providers.h"
#include "support/fakenetwork.h"
#include "support/fakes.h"
#include <mbedtls/rsa.h>
#include <QNetworkProxy>
#include <QTcpSocket>
#include <QUrlQuery>
#include <QtTest>

namespace {
constexpr auto scope = "openid profile email offline_access resource.invoke chatgpt.tokens.use.direct";
constexpr auto catalog = R"({"models":[
    {"visibility":"hidden","slug":"private"},
    {"visibility":"list","slug":"model-z","display_name":"Z"},
    {"visibility":"list","slug":"model-a","display_name":"A"}]})";

QByteArray encode(const QByteArray &bytes)
{
    return bytes.toBase64(QByteArray::Base64UrlEncoding | QByteArray::OmitTrailingEquals);
}

QByteArray json(QJsonObject obj)
{
    return QJsonDocument(obj).toJson(QJsonDocument::Compact);
}

int randomBytes(void *, unsigned char *bytes, size_t length)
{
    for (size_t i = 0; i < length; ++i)
        bytes[i] = QRandomGenerator::system()->generate() & 255;
    return 0;
}

Settings settings()
{
    Settings result;
    result.translator = result.dictionary = "chatgpt";
    result.baseUrls = {{"openai-responses", "https://proxy.example"}, {"chatgpt", "http://localhost:9090"}};
    result.apiKeys = {{"OPENAI_API_KEY", "never-use"}, {"", "also-wrong"}};
    result.model = "api-key-model";
    result.reasoningEfforts = {{"chatgpt", "medium"}, {"openai-responses", "low"}};
    return result;
}

QString value(const QUrlQuery &query, const QString &key)
{
    return query.queryItemValue(key, QUrl::FullyDecoded);
}

void callback(const QUrlQuery &query, const QByteArray &params, bool valid = true)
{
    const QUrl url(value(query, "redirect_uri"));
    QTcpSocket socket;
    socket.setProxy(QNetworkProxy::NoProxy);
    socket.connectToHost(QHostAddress::LocalHost, url.port());
    QVERIFY(socket.waitForConnected(1000));
    socket.write("GET /auth/callback?state=" + (valid ? value(query, "state").toLatin1() : QByteArray("bad"))
                 + '&' + params + " HTTP/1.1\r\nHost: " + url.authority().toLatin1() + "\r\n\r\n");
    QTRY_VERIFY_WITH_TIMEOUT(socket.bytesAvailable(), 1000);
    QVERIFY(socket.readAll().startsWith(valid ? "HTTP/1.1 200" : "HTTP/1.1 400"));
}
}

class Tests : public QObject
{
    Q_OBJECT
    mbedtls_rsa_context key;
    QJsonObject jwks;

    QString sign(QJsonObject claims)
    {
        const auto data = encode(R"({"alg":"RS256","kid":"test"})") + '.' + encode(json(claims));
        const auto hash = QCryptographicHash::hash(data, QCryptographicHash::Sha256);
        unsigned char signature[256];
        if (mbedtls_rsa_rsassa_pkcs1_v15_sign(&key, randomBytes, nullptr, MBEDTLS_MD_SHA256, hash.size(),
                reinterpret_cast<const unsigned char *>(hash.constData()), signature) != 0)
            return {};
        return QString::fromLatin1(data + '.' + encode(QByteArray(reinterpret_cast<char *>(signature), 256)));
    }

    QJsonObject identity(const QString &nonce, const QString &id = "oaiapp_first", const QString &sub = "subject")
    {
        return {{"iss", "https://auth.openai.com"}, {"sub", sub}, {"nonce", nonce}, {"aud", id},
                {"exp", QDateTime::currentSecsSinceEpoch() + 300}, {"email", "person@example.com"}};
    }

    static QUrlQuery login(ChatGptAccount &client, int index = -1, bool consent = false)
    {
        const auto url = std::make_shared<QUrl>();
        client.signIn(index, consent, [url](const QUrl &target) { *url = target; return true; });
        return QUrlQuery(*url);
    }

    void authorize(FakeNetwork &network, const QUrlQuery &query, const QString &id = "oaiapp_first",
                   const QString &granted = scope, const QString &sub = "subject")
    {
        callback(query, value(query, "client_id") == "dynamic_agent_client"
                        ? "code=short%2Bcode&client_id=" + id.toLatin1() : QByteArray("code=short%2Bcode"));
        QCOMPARE(network.request.url(), QUrl("https://auth.openai.com/api/accounts/oauth/token"));
        QCOMPARE(network.request.rawHeader("Content-Type"), "application/x-www-form-urlencoded");
        const QUrlQuery fields(QString::fromLatin1(network.body));
        QCOMPARE(value(fields, "client_id"), id);
        QCOMPARE(value(fields, "code"), "short+code");
        QCOMPARE(value(fields, "grant_type"), "authorization_code");
        QCOMPARE(value(fields, "redirect_uri"), value(query, "redirect_uri"));
        QCOMPARE(value(fields, "resource"), "https://api.openai.com/v1");
        QVERIFY(!fields.hasQueryItem("client_secret"));
        const auto digest = QCryptographicHash::hash(value(fields, "code_verifier").toLatin1(),
                                                      QCryptographicHash::Sha256);
        QCOMPARE(QString::fromLatin1(encode(digest)), value(query, "code_challenge"));
        const auto jwt = sign(identity(value(query, "nonce"), id, sub));
        network.reply->respond(json({{"token_type", "Bearer"}, {"access_token", "access-secret"},
                                     {"refresh_token", "refresh-secret"}, {"id_token", jwt},
                                     {"scope", granted}, {"expires_in", 3600}}));
        QCOMPARE(network.request.url(), QUrl("https://auth.openai.com/.well-known/jwks.json"));
        network.reply->respond(json(jwks));
    }

    void prepare(ChatGptAccount &client, FakeNetwork &network, bool expiring = false)
    {
        ChatGpt::Profiles profiles(AppSettings::directory());
        QVERIFY(profiles.begin());
        profiles.data["active"] = "oaiapp_first";
        QJsonObject tokens{{"scope", scope}, {"expires_in", expiring ? 5 : 3600}, {"saved_at", QDateTime::currentSecsSinceEpoch()},
                           {"access_token", "access-secret"}, {"refresh_token", "refresh-secret"}};
        profiles.put("oaiapp_first", {{"tokens", tokens}, {"sub", "subject"}, {"model", "model-a"}});
        QVERIFY(profiles.save());
        profiles.end();
        client.prepare();
        QVERIFY(network.reply);
        if (!expiring)
            network.reply->respond(catalog);
    }

private slots:
    void initTestCase()
    {
        QStandardPaths::setTestModeEnabled(true);
        mbedtls_rsa_init(&key);
        QCOMPARE(mbedtls_rsa_gen_key(&key, randomBytes, nullptr, 2048, 65537), 0);
        unsigned char n[256];
        QCOMPARE(mbedtls_rsa_export_raw(&key, n, 256, nullptr, 0, nullptr, 0, nullptr, 0, nullptr, 0), 0);
        const auto modulus = encode(QByteArray(reinterpret_cast<char *>(n), 256));
        jwks = {{"keys", QJsonArray{QJsonObject{{"kty", "RSA"}, {"alg", "RS256"}, {"use", "sig"},
                         {"kid", "test"}, {"e", "AQAB"}, {"n", QString::fromLatin1(modulus)}}}}};
    }

    void cleanupTestCase() { mbedtls_rsa_free(&key); }
    void cleanup() { QDir(AppSettings::directory()).removeRecursively(); }

    void verifyIdentity()
    {
        const auto check = [this](const QString &jwt) {
            return !ChatGpt::verifyIdentity(jwt, jwks, "oaiapp_first", "nonce").isEmpty();
        };
        const auto claims = identity("nonce");
        auto jwt = sign(claims);
        QVERIFY(check(jwt));
        const auto pos = jwt.lastIndexOf('.') + 2;
        jwt[pos] = jwt[pos] == 'x' ? 'y' : 'x';
        QVERIFY(!check(jwt));
        for (const auto &field : {"iss", "aud", "nonce", "exp", "sub"}) {
            auto invalid = claims;
            invalid[field] = "";
            QVERIFY(!check(sign(invalid)));
        }
    }

    void registrationAndAccounts()
    {
        FakeNetwork network;
        auto factory = makeApiFactory(network);
        const auto *info = factory.catalog().find(View::Dictionary, "chatgpt");
        QVERIFY(info);
        const auto client = info->chatgpt;
        QVERIFY(client);
        QSignalSpy welcome(client.get(), &ChatGptAccount::welcome);
        QVERIFY(!factory.create({View::Translation, "stone", settings()}));
        QUrl url;
        client->signIn(-1, false, [&](const QUrl &target) { url = target; return true; });
        QCOMPARE(url.adjusted(QUrl::RemoveQuery), QUrl("https://auth.openai.com/api/accounts/authorize"));
        QUrlQuery query(url);
        QCOMPARE(value(query, "client_id"), "dynamic_agent_client");
        QCOMPARE(value(query, "agent_name_hint"), "Underlined");
        QCOMPARE(value(query, "scope"), scope);
        QCOMPARE(value(query, "resource"), "https://api.openai.com/v1");
        QCOMPARE(value(query, "code_challenge_method"), "S256");
        QVERIFY(value(query, "ext_agent_host_id").startsWith("urn:uuid:"));
        QCOMPARE(QUrl(value(query, "redirect_uri")).host(), "127.0.0.1");
        QCOMPARE(QUrl(value(query, "redirect_uri")).path(), "/auth/callback");
        callback(query, "code=ignored&client_id=oaiapp_first", false);
        QVERIFY(!network.reply);
        authorize(network, query);
        QCOMPARE(network.request.url(), QUrl("https://api.openai.com/v1/models"));
        QCOMPARE(network.request.rawHeader("Authorization"), "Bearer access-secret");
        network.reply->respond(catalog);
        QCOMPARE(welcome.size(), 1);
        QCOMPARE(client->state()["model"].toString(), "model-z");
        QCOMPARE(client->state()["models"].toList().size(), 2);
        client->chooseModel("model-a");
        QCOMPARE(client->state()["model"].toString(), "model-a");
        QVERIFY(!QJsonDocument::fromVariant(client->state()).toJson().contains("secret"));
        QVERIFY(!QFile::exists(AppSettings::directory() + "/settings.ini"));
#ifdef Q_OS_UNIX
        const auto permissions = QFileInfo(AppSettings::directory() + "/chatgpt.json").permissions();
        QVERIFY(!(permissions & (QFile::ReadOther | QFile::WriteOther | QFile::ReadGroup | QFile::WriteGroup)));
#endif
        const auto again = login(*client, 0);
        QCOMPARE(value(again, "client_id"), "oaiapp_first");
        QCOMPARE(value(again, "ext_agent_host_id"), value(query, "ext_agent_host_id"));
        QVERIFY(!again.hasQueryItem("agent_name_hint") && again.hasQueryItem("id_token_hint"));
        for (const auto &field : {"state", "nonce", "code_challenge"})
            QVERIFY(value(query, field) != value(again, field));
        callback(again, "code=ignored&client_id=someone_else");
        QCOMPARE(client->state()["error"].toString(), "chatgpt.loginError");
        QVERIFY(client->state()["ready"].toBool());
        authorize(network, login(*client, 0), "oaiapp_first", scope, "different");
        QCOMPARE(client->state()["error"].toString(), "chatgpt.identityError");
        QVERIFY(client->state()["ready"].toBool());
        authorize(network, login(*client), "oaiapp_second", "openid email profile");
        QVERIFY(client->state()["signedIn"].toBool());
        QVERIFY(!client->state()["enabled"].toBool());
        QVERIFY(!factory.create({View::Dictionary, "stone", settings()}));
        QCOMPARE(client->state()["accounts"].toStringList().size(), 2);
        const auto consent = login(*client, 1, true);
        QCOMPARE(value(consent, "prompt"), "consent");
        authorize(network, consent, "oaiapp_second");
        network.reply->respond(catalog);
        QCOMPARE(welcome.size(), 1);
        client->signOut();
        QCOMPARE(network.request.url(), QUrl("https://auth.openai.com/api/accounts/oauth/revoke"));
        QVERIFY(network.body.contains("token=refresh-secret") && network.body.contains("client_id=oaiapp_second"));
        network.reply->respond({});
        QVERIFY(!client->state()["signedIn"].toBool());
        const auto retry = login(*client, 1);
        QVERIFY(!retry.hasQueryItem("id_token_hint"));
        QCOMPARE(value(retry, "client_id"), "oaiapp_second");
        client->cancel();
        authorize(network, login(*client, 0));
        network.reply->respond(catalog);
        QCOMPARE(client->state()["model"].toString(), "model-a");
    }

    void deniedAndExpiredCode()
    {
        FakeNetwork network;
        ChatGpt::Client client(network, AppSettings::directory());
        connect(&client, &ChatGptAccount::changed, &client, &ChatGptAccount::cancel, Qt::SingleShotConnection);
        QVERIFY(login(client).isEmpty());
        QVERIFY(!client.state()["busy"].toBool());
        callback(login(client), "error=access_denied");
        QCOMPARE(client.state()["error"].toString(), "chatgpt.denied");
        callback(login(client), "code=unregistered");
        QVERIFY(!network.reply);
        QUrl url;
        client.signIn(-1, false, [&](const QUrl &target) { url = target; return true; });
        const QUrlQuery first(url);
        callback(first, "code=expired&client_id=oaiapp_saved");
        QVERIFY(network.reply);
        network.reply->respond(R"({"error":"invalid_grant"})", 400);
        const QUrlQuery retry(url);
        QCOMPARE(value(retry, "client_id"), "oaiapp_saved");
        QVERIFY(value(retry, "state") != value(first, "state"));
        callback(retry, "code=expired-again");
        network.reply->respond(R"({"error":"invalid_grant"})", 400);
        QCOMPARE(client.state()["error"].toString(), "chatgpt.newCode");
        ChatGpt::Client restarted(network, AppSettings::directory());
        restarted.prepare();
        QCOMPARE(value(login(restarted, 0), "client_id"), "oaiapp_saved");
        restarted.cancel();
    }

    void refreshAndRecovery()
    {
        FakeNetwork network;
        ChatGpt::Client client(network, AppSettings::directory());
        bool idle = false;
        connect(&client, &ChatGptAccount::changed, &client, [&] { idle |= !client.state()["busy"].toBool(); });
        prepare(client, network, true);
        auto *refresh = network.reply;
        QCOMPARE(network.request.url(), QUrl(ChatGpt::tokenUrl));
        QVERIFY(network.body.contains("grant_type=refresh_token") && network.body.contains("refresh_token=refresh-secret"));
        QVERIFY(!network.body.contains("scope"));
        QString token;
        client.access(this, [&](TextResult result) { if (result) token = *result; });
        {
            QObject cancelled;
            client.access(&cancelled, [](TextResult) { QFAIL("Destroyed refresh waiter called"); });
        }
        QCOMPARE(network.reply, refresh);
        refresh->respond(R"({"token_type":"Bearer","access_token":"new","refresh_token":"rotated","expires_in":15})");
        QCOMPARE(token, "new");
        QCOMPARE(network.request.rawHeader("Authorization"), "Bearer new");
        QVERIFY(!idle);
        network.reply->respond(catalog);
        QVERIFY(idle);
        client.loadModels();
        QVERIFY(network.body.contains("refresh_token=rotated"));
        network.reply->respond("{}", 503);
        QVERIFY(client.state()["signedIn"].toBool());
        client.loadModels();
        network.reply->respond(R"({"error":{"code":"refresh_token_reused"}})", 400);
        QVERIFY(!client.state()["signedIn"].toBool());
        QVERIFY(client.state()["models"].toList().isEmpty());
        QCOMPARE(value(login(client, 0), "client_id"), "oaiapp_first");
        client.cancel();
    }

    void closeDuringSignOut()
    {
        FakeNetwork network;
        {
            ChatGpt::Client client(network, AppSettings::directory());
            prepare(client, network);
            client.signOut();
            network.reply->respond({}, 503);
            network.reply = nullptr;
            QTRY_VERIFY_WITH_TIMEOUT(network.reply, 1500);
            QCOMPARE(network.request.url(), QUrl("https://auth.openai.com/api/accounts/oauth/revoke"));
        }
        ChatGpt::Client restarted(network, AppSettings::directory());
        restarted.prepare();
        QVERIFY(!restarted.state()["signedIn"].toBool());
        QCOMPARE(restarted.state()["error"].toString(), "chatgpt.localOnly");
        QCOMPARE(value(login(restarted, 0), "client_id"), "oaiapp_first");
        restarted.cancel();
    }

    void glossaryToolTurns()
    {
        FakeNetwork network;
        auto factory = makeApiFactory(network);
        const auto *info = factory.catalog().find(View::Dictionary, "chatgpt");
        QVERIFY(info && info->chatgpt);
        prepare(*info->chatgpt, network);
        FakeCapture capture;
        SqliteGlossary repository;
        GlossaryService glossary(factory, repository);
        Session session(capture, factory, &glossary);
        const auto config = settings();
        glossary.configure(config);
        QVERIFY(glossary.saveBook(0, "Stars", "Astronomy", 1, "model-z", "low"));
        session.begin(CaptureMode::Text, config);
        capture.select("Eos rises");
        const auto body = [&] { return QJsonDocument::fromJson(network.body); };
        const auto send = [&](const QString &name, const QString &arguments) {
            const QJsonObject call{{"type", "function_call"}, {"name", name}, {"namespace", "underlined"},
                                   {"call_id", "call-x"}, {"arguments", arguments}};
            const QJsonObject root{{"status", "completed"}, {"output", QJsonArray{call}}};
            network.reply->respond("data: " + json({{"type", "response.completed"}, {"response", root}}) + "\n\n");
        };
        QCOMPARE(body()["model"].toString(), "model-a");
        QCOMPARE(body()["tools"][0]["tools"][0]["name"].toString(), "glossary");
        QCOMPARE(body()["reasoning"]["effort"].toString(), "medium");
        QVERIFY(body()["input"][0]["content"].toString().contains("Astronomy"));
        send("glossary", R"({"terms":[{"term":"Eos","kind":"name","context":"a star"}]})");
        QCOMPARE(body()["tools"][0]["tools"][0]["name"].toString(), "write_translation");
        QCOMPARE(body()["input"][2]["type"].toString(), "function_call_output");
        QCOMPARE(body()["input"][2]["call_id"].toString(), "call-x");
        auto *final = network.reply;
        send("write_translation", R"({"translation":"Eos 升起了。"})");
        QTRY_VERIFY(network.reply != final);
        QCOMPARE(body()["model"].toString(), "model-z");
        QCOMPARE(body()["reasoning"]["effort"].toString(), "low");
        QCOMPARE(body()["tools"][0]["tools"][0]["name"].toString(), "write_glossary");
        QCOMPARE(network.request.rawHeader("Authorization"), "Bearer access-secret");
        QCOMPARE(network.request.url(), QUrl("https://api.openai.com/v1/responses"));
        send("write_glossary", R"({"translation":"晨星"})");
        QCOMPARE(glossary.lookup("Eos").matches.first().translation, "晨星");
        QCOMPARE(info->chatgpt->state()["model"].toString(), "model-a");
    }

    void accountChangeInvalidatesPausedReview()
    {
        FakeNetwork network;
        auto factory = makeApiFactory(network);
        const auto *info = factory.catalog().find(View::Translation, "chatgpt");
        QVERIFY(info && info->chatgpt);
        prepare(*info->chatgpt, network);
        auto config = settings();
        config.translationPolicy.loopConfirm = true;
        auto request = factory.create({View::Translation, "stone", config});
        QVERIFY(request);
        QSignalSpy done(request->get(), &Requester::finished);
        (*request)->start();
        const QJsonObject call{{"type", "function_call"}, {"namespace", "underlined"}, {"call_id", "write"},
                               {"name", "write_translation"}, {"arguments", R"({"translation":"石头"})"}};
        const QJsonObject response{{"status", "completed"}, {"output", QJsonArray{call}}};
        network.reply->respond("data: " + json({{"type", "response.completed"}, {"response", response}}) + "\n\n");
        network.reply->header("Retry-After", "300");
        network.reply->respond({}, 503);
        QVERIFY((*request)->canResume());
        emit info->chatgpt->accountChanged();
        QVERIFY(!(*request)->canResume());
        network.reply = nullptr;
        (*request)->start();
        QVERIFY(!network.reply);
        QCOMPARE(done.size(), 1);
    }

    void fixedEndpointAndStreaming()
    {
        FakeNetwork network;
        auto factory = makeApiFactory(network);
        const auto *info = factory.catalog().find(View::Dictionary, "chatgpt");
        QVERIFY(info && info->chatgpt);
        QVERIFY(info->defaultBaseUrl.isEmpty() && info->keyEnv.isEmpty());
        prepare(*info->chatgpt, network);
        FakeCapture capture;
        Session session(capture, factory);
        Presentation last{};
        RequestUsage usage{};
        connect(&session, &Session::present, this, [&](Presentation value) { last = value; });
        connect(&session, &Session::measured, this, [&](RequestUsage value) { usage = value; });
        const auto start = [&] {
            session.begin(CaptureMode::Text, settings());
            capture.select("stone");
        };
        start();
        QCOMPARE(network.request.url(), QUrl("https://api.openai.com/v1/responses"));
        QCOMPARE(network.request.rawHeader("Authorization"), "Bearer access-secret");
        QCOMPARE(network.request.attribute(QNetworkRequest::RedirectPolicyAttribute).toInt(),
                 int(QNetworkRequest::ManualRedirectPolicy));
        for (auto attr : {QNetworkRequest::CookieLoadControlAttribute, QNetworkRequest::CookieSaveControlAttribute,
                          QNetworkRequest::AuthenticationReuseAttribute})
            QCOMPARE(network.request.attribute(attr).toInt(), int(QNetworkRequest::Manual));
        const auto body = QJsonDocument::fromJson(network.body);
        QCOMPARE(body["model"].toString(), "model-a");
        QCOMPARE(body["reasoning"]["effort"].toString(), "medium");
        QCOMPARE(body["reasoning"]["summary"].toString(), "auto");
        QVERIFY(!body["store"].toBool(true) && body["stream"].toBool());
        QCOMPARE(body["input"][0]["content"].toString(), "stone");
        QCOMPARE(body["tools"][0]["type"].toString(), "namespace");
        QCOMPARE(body["tools"][0]["tools"].toArray().size(), 3);
        const QJsonObject call{{"type", "function_call"}, {"namespace", "underlined"},
                               {"name", "write_translation"}, {"arguments", R"({"translation":"石头"})"}};
        const QJsonObject response{{"status", "completed"}, {"usage", QJsonObject{{"total_tokens", 40}}},
                                   {"output", QJsonArray{call}}};
        const auto event = "event: response.completed\ndata: "
            + json({{"type", "response.completed"}, {"response", response}}) + "\n\n";
        const auto startItem = QJsonObject{{"type", "function_call"}, {"name", "write_translation"},
                                            {"namespace", "underlined"}, {"id", "translation"}};
        const auto draft = "data: " + json({{"type", "response.output_item.added"}, {"output_index", 0},
                                           {"item", startItem}}) + "\n\ndata: "
            + json({{"type", "response.function_call_arguments.delta"}, {"output_index", 0},
                    {"item_id", "translation"}, {"delta", "{\"translation\":\"临时"}}) + "\n\n";
        auto foreign = startItem;
        foreign["namespace"] = "another";
        const auto invalid = "data: " + json({{"type", "response.output_item.added"}, {"item", foreign}}) + "\n\n";
        network.reply->chunk(invalid);
        QVERIFY(last.state == ResultState::Waiting && last.progress.isEmpty());
        network.reply->chunk(draft);
        QVERIFY(last.state == ResultState::Preview);
        QCOMPARE(last.content, "临时");
        QVERIFY(last.progress.last().endsWith("write_translation"));
        const auto split = event.indexOf("石") + 1;
        network.reply->chunk(event.left(split));
        QVERIFY(last.content != "石头");
        network.reply->respond(event.mid(split));
        QCOMPARE(last.content, "石头");
        QCOMPARE(usage.tokens, 40);
        QVERIFY(last.state == ResultState::Complete && last.progress.isEmpty());
        QCOMPARE(usage.received, invalid.size() + draft.size() + event.size());
        QVERIFY(!usage.failureReason);
        session.toggle();
        const auto tools = QJsonDocument::fromJson(network.body)["tools"][0]["tools"].toArray();
        QVERIFY(QJsonDocument::fromJson(network.body)["reasoning"].isUndefined());
        network.reply->chunk(draft);
        QVERIFY(last.view == View::Dictionary && last.state == ResultState::Waiting && last.progress.isEmpty());
        QCOMPARE(tools.size(), 1);
        QCOMPARE(tools.at(0)["name"].toString(), "write_dictionary");
        network.reply->respond("data: {\"type\":\"response.created\"}\r\n\r\n");
        QVERIFY(last.state == ResultState::Failed && last.retryable);
        QCOMPARE(usage.failureReason, "incomplete_stream");
        start();
        auto *cancelled = network.reply;
        session.dismiss();
        QVERIFY(cancelled->aborted);
        start();
        network.reply->respond(R"({"detail":"not allowed"})", 403);
        QVERIFY(last.state == ResultState::Failed && !last.retryable && last.content.contains("403"));
        QCOMPARE(usage.failureReason, "authorization_failed");
        start();
        network.reply->respond(R"({"error":{"code":"unsupported_parameter","param":"reasoning"}})", 400);
        QCOMPARE(usage.failureReason, "unsupported_reasoning_effort");
        QVERIFY(last.state == ResultState::Failed && !last.retryable);
        start();
        network.reply->respond(R"(data: {"type":"response.failed","response":{"error":{"code":"subscription_sharing_usage_limit_exceeded"}}}

)");
        QVERIFY(last.state == ResultState::Failed && !last.retryable && info->chatgpt->state()["limited"].toBool());
        QCOMPARE(usage.failureReason, "usage_limit");
        QVERIFY(!factory.create({View::Translation, "stone", settings()}));
    }
};

QTEST_GUILESS_MAIN(Tests)
#include "test_chatgpt.moc"
