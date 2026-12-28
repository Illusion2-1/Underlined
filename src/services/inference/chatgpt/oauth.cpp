#include "oauth.h"
#include "core/log.h"
#include <mbedtls/rsa.h>
#include <QCryptographicHash>
#include <QDateTime>
#include <QJsonArray>
#include <QJsonDocument>
#include <QNetworkProxy>
#include <QRandomGenerator>
#include <QTcpSocket>
#include <QTimer>
#include <QUrlQuery>

namespace ChatGpt {
namespace {
constexpr auto registration = "dynamic_agent_client";
constexpr auto encoding = QByteArray::Base64UrlEncoding | QByteArray::OmitTrailingEquals;

QString randomValue()
{
    quint32 words[8];
    QRandomGenerator::system()->fillRange(words);
    return QString::fromLatin1(QByteArray(reinterpret_cast<const char *>(words), sizeof(words)).toBase64(encoding));
}

QByteArray decode(const QByteArray &text)
{
    auto bytes = QByteArray::fromBase64(text, QByteArray::Base64UrlEncoding | QByteArray::AbortOnBase64DecodingErrors);
    return bytes.toBase64(encoding) == text ? bytes : QByteArray{};
}

const unsigned char *raw(const QByteArray &data)
{
    return reinterpret_cast<const unsigned char *>(data.constData());
}

bool validSignature(const QJsonObject &key, const QByteArray &signedData, const QByteArray &signature)
{
    const auto n = decode(key["n"].toString().toLatin1());
    const auto e = decode(key["e"].toString().toLatin1());
    if (n.size() < 256 || e.isEmpty() || signature.size() != n.size())
        return false;
    const auto hash = QCryptographicHash::hash(signedData, QCryptographicHash::Sha256);
    mbedtls_rsa_context rsa;
    mbedtls_rsa_init(&rsa);
    const bool valid = mbedtls_rsa_import_raw(&rsa, raw(n), n.size(), nullptr, 0, nullptr, 0,
                                               nullptr, 0, raw(e), e.size()) == 0
        && mbedtls_rsa_complete(&rsa) == 0 && mbedtls_rsa_check_pubkey(&rsa) == 0
        && mbedtls_rsa_get_len(&rsa) == size_t(signature.size())
        && mbedtls_rsa_rsassa_pkcs1_v15_verify(&rsa, MBEDTLS_MD_SHA256, hash.size(),
                                               raw(hash), raw(signature)) == 0;
    mbedtls_rsa_free(&rsa);
    return valid;
}
}

QJsonObject verifyIdentity(const QString &jwt, const QJsonObject &jwks, const QString &clientId,
                           const QString &nonce)
{
    const auto parts = jwt.toLatin1().split('.');
    if (parts.size() != 3 || clientId.isEmpty())
        return {};
    const auto header = QJsonDocument::fromJson(decode(parts[0])).object();
    const auto kid = header["kid"].toString();
    if (header["alg"] != "RS256" || kid.isEmpty() || header.contains("crit"))
        return {};
    bool verified = false;
    for (const QJsonValue key : jwks["keys"].toArray()) {
        if (key["kid"] == kid && key["kty"] == "RSA" && key["alg"].toString("RS256") == "RS256"
            && key["use"].toString("sig") == "sig") {
            verified = validSignature(key.toObject(), parts[0] + '.' + parts[1], decode(parts[2]));
            break;
        }
    }
    if (!verified)
        return {};
    const auto claims = QJsonDocument::fromJson(decode(parts[1])).object();
    const auto aud = claims["aud"];
    const auto now = QDateTime::currentSecsSinceEpoch();
    if (claims["iss"] != issuer || claims["sub"].toString().isEmpty()
        || (aud != clientId && !aud.toArray().contains(clientId))
        || ((aud.toArray().size() > 1 || claims.contains("azp")) && claims["azp"] != clientId)
        || claims["exp"].toInteger() <= now || claims["nbf"].toInteger() > now
        || (!nonce.isEmpty() && claims["nonce"] != nonce))
        return {};
    return claims;
}

QNetworkRequest request(const QUrl &url, const QString &token)
{
    QNetworkRequest req(url);
    req.setAttribute(QNetworkRequest::RedirectPolicyAttribute, QNetworkRequest::ManualRedirectPolicy);
    req.setAttribute(QNetworkRequest::CookieLoadControlAttribute, QNetworkRequest::Manual);
    req.setAttribute(QNetworkRequest::CookieSaveControlAttribute, QNetworkRequest::Manual);
    req.setAttribute(QNetworkRequest::AuthenticationReuseAttribute, QNetworkRequest::Manual);
    req.setTransferTimeout(45000);
    req.setRawHeader("User-Agent", "Underlined/0.1");
    if (!token.isEmpty())
        req.setRawHeader("Authorization", "Bearer " + token.toUtf8());
    return req;
}

QByteArray form(const QMap<QString, QString> &fields)
{
    QByteArrayList parts;
    for (auto it = fields.cbegin(); it != fields.cend(); ++it)
        parts << it.key().toLatin1() + '=' + QUrl::toPercentEncoding(it.value());
    return parts.join('&');
}

Authorization::Authorization(QObject *parent) : QObject(parent)
{
    server.setProxy(QNetworkProxy::NoProxy);
    connect(&server, &QTcpServer::newConnection, this, &Authorization::accept);
}

void Authorization::start(const QString &hostId, const QString &clientId, const QJsonObject &profile,
                          bool consent, const ChatGptAccount::Browser &open)
{
    if (!server.listen(QHostAddress::LocalHost, 0)) {
        Log::write(Log::Warning, "oauth.listen_failed", {{"socket_error", int(server.serverError())}});
        return complete({}, qtTrId("chatgpt.browserError"));
    }
    redirect = QString("http://127.0.0.1:%1/auth/callback").arg(server.serverPort());
    state = randomValue();
    nonce = randomValue();
    verifier = randomValue();
    client = clientId;
    const auto digest = QCryptographicHash::hash(verifier.toLatin1(), QCryptographicHash::Sha256);
    QMap<QString, QString> fields{
        {"client_id", client.isEmpty() ? registration : client}, {"ext_agent_host_id", hostId},
        {"redirect_uri", redirect}, {"response_type", "code"}, {"resource", resource},
        {"scope", "openid profile email offline_access resource.invoke chatgpt.tokens.use.direct"},
        {"state", state}, {"nonce", nonce}, {"code_challenge_method", "S256"},
        {"code_challenge", QString::fromLatin1(digest.toBase64(encoding))}
    };
    if (client.isEmpty()) {
        fields["agent_name_hint"] = "Underlined";
    } else {
        const auto hint = profile["tokens"]["id_token"].toString();
        if (!hint.isEmpty())
            fields["id_token_hint"] = hint;
        if (consent)
            fields["prompt"] = "consent";
    }
    QTimer::singleShot(300000, this, [this] {
        Log::write(Log::Warning, "oauth.callback_timeout");
        complete({}, qtTrId("error.timeout"));
    });
    if (!open(QUrl::fromEncoded("https://auth.openai.com/api/accounts/authorize?" + form(fields)))) {
        Log::write(Log::Warning, "oauth.browser_open_failed");
        complete({}, qtTrId("chatgpt.browserError"));
    }
}

void Authorization::accept()
{
    auto *socket = server.nextPendingConnection();
    socket->setReadBufferSize(16384);
    QTimer::singleShot(5000, socket, &QTcpSocket::abort);
    connect(socket, &QTcpSocket::disconnected, socket, &QObject::deleteLater);
    connect(socket, &QTcpSocket::readyRead, this, [this, socket] {
        const auto headers = socket->peek(16384);
        if (!headers.contains("\r\n\r\n"))
            return;
        socket->disconnect(this);
        const auto line = headers.left(headers.indexOf("\r\n")).split(' ');
        auto url = QUrl::fromEncoded(line.value(1).replace('+', "%20"), QUrl::StrictMode);
        const QUrlQuery query(url);
        const auto value = [&](const QString &key) { return query.queryItemValue(key, QUrl::FullyDecoded); };
        const auto host = "\r\nhost: " + QUrl(redirect).authority().toLatin1() + "\r\n";
        if (done || line.size() != 3 || line.first() != "GET" || !headers.toLower().contains(host)
            || !url.isValid() || !url.isRelative() || !url.authority().isEmpty() || url.hasFragment()
            || url.path() != "/auth/callback" || value("state") != state
            || query.allQueryItemValues("state").size() != 1) {
            socket->write("HTTP/1.1 400 Bad Request\r\nConnection: close\r\n\r\n");
            return socket->disconnectFromHost();
        }
        // The attempt is destroyed as soon as it returns. Let the socket flush independently.
        socket->setParent(parent());
        socket->write("HTTP/1.1 200 OK\r\nContent-Type: text/plain; charset=utf-8\r\n"
                      "Cache-Control: no-store\r\nReferrer-Policy: no-referrer\r\nConnection: close\r\n\r\n");
        socket->write(qtTrId("chatgpt.return").toUtf8());
        socket->disconnectFromHost();
        if (query.hasQueryItem("error"))
            return complete({}, qtTrId(value("error") == "access_denied" ? "chatgpt.denied" : "chatgpt.loginError"));
        const auto issued = value("client_id");
        if (value("code").isEmpty() || query.allQueryItemValues("code").size() != 1
            || query.allQueryItemValues("client_id").size() > 1 || issued == registration
            || (client.isEmpty() ? issued.isEmpty() : query.hasQueryItem("client_id") && issued != client)
            || (query.hasQueryItem("iss") && value("iss") != issuer))
            return complete({}, qtTrId("chatgpt.loginError"));
        if (client.isEmpty())
            client = issued;
        complete(value("code"), {});
    });
}

void Authorization::complete(const QString &code, const QString &error)
{
    if (done)
        return;
    done = true;
    server.close();
    Log::write(Log::Debug, "oauth.authorization_finished", {{"success", error.isEmpty()}});
    emit returned(code, error);
}
}
