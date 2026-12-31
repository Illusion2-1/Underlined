#pragma once

#include <QNetworkAccessManager>
#include <QNetworkReply>

namespace Http {
struct Policy {
    int deadlineMs;
    int idleMs = 0;
    bool identifyClient = true;
};

inline constexpr Policy lookup{45000};
inline constexpr Policy account{45000, 45000};
inline constexpr Policy stream{120000, 45000};
// Long translations can keep producing tokens well past a fixed deadline.
inline constexpr Policy translationStream{0, 180000};
inline constexpr Policy quota{15000};
inline constexpr Policy vectorSearch{15000, 0, false};
inline constexpr Policy download{0, 45000, false};

// No body means GET. POST defaults to JSON unless the adapter specifies a content type.
QNetworkReply *send(QNetworkAccessManager &network, QNetworkRequest request, Policy policy,
                    const QByteArray &body = {});
}
