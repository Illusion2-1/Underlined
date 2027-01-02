#pragma once

#include "core/domain/modelinfo.h"
#include <QObject>
#include <QUrl>

class InferenceModels : public QObject
{
    Q_OBJECT
public:
    virtual void load(const QUrl &baseUrl, const QString &key, bool refresh) = 0;
    virtual QVariantMap state() const = 0;
    virtual ModelInfo find(const QUrl &baseUrl, const QString &key, const QString &id) const = 0;

signals:
    void changed();
};
