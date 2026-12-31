#pragma once

#include <QStringList>
#include <tl/expected.hpp>

class TextPreprocessor
{
public:
    struct Rejection {
        const char *reason;
        QString message;
    };
    static tl::expected<TextPreprocessor, QString> parse(const QString &script);
    tl::expected<QString, Rejection> apply(const QString &input) const;

private:
    enum Operation { Join, JoinTight, Dehyphenate, Squeeze, Replace };
    struct Rule {
        Operation operation;
        QString from;
        QString to;
    };
    QList<Rule> rules;
};
