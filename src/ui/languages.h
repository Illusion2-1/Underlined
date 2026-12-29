#pragma once

#include <QJsonObject>
#include <QTranslator>

class Languages final : public QTranslator
{
public:
    Languages();
    QString uiLanguage() const { return current; }
    void select(const QString &id);
    QVariantList options(const QString &group) const;
    QString supportedId(const QString &group, const QString &id) const;
    QString translate(const char *context, const char *sourceText,
                      const char *disambiguation = nullptr, int n = -1) const override;
    bool isEmpty() const override { return fallback.isEmpty(); }

private:
    const QJsonObject catalog;
    const QJsonObject fallback;
    const QJsonObject english;
    QJsonObject messages;
    QString current;
};
