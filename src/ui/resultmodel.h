#pragma once

#include "core/application/session.h"
#include "uimodels.h"
#include <QtQml/qqmlregistration.h>

// One immutable snapshot per presentation. Text and progress may change
// independently, including while a combined request is showing the other view.
class ResultModel
{
    Q_GADGET
    QML_VALUE_TYPE(resultModel)
    Q_PROPERTY(bool active READ active)
    Q_PROPERTY(bool dictionary READ dictionary)
    Q_PROPERTY(bool switchable READ switchable)
    Q_PROPERTY(bool error READ error)
    Q_PROPERTY(bool retryable READ retryable)
    Q_PROPERTY(bool preview READ preview)
    Q_PROPERTY(bool complete READ complete)
    Q_PROPERTY(bool streamed READ streamed)
    Q_PROPERTY(QString content READ content)
    Q_PROPERTY(QStringList progress READ progress)
    Q_PROPERTY(QVariantList entries READ entries)
public:
    ResultModel() = default;
    explicit ResultModel(const Presentation &data)
        : data(data), rows(UiModels::dictionary(data.entries)) {}

    QPoint anchor() const { return data.anchor; }
    bool active() const { return data.state != ResultState::Hidden; }
    bool dictionary() const { return data.view == View::Dictionary; }
    bool switchable() const { return data.switchable; }
    bool error() const { return data.state == ResultState::Failed; }
    bool retryable() const { return error() && data.retryable; }
    bool preview() const { return data.state == ResultState::Preview; }
    bool complete() const { return data.state == ResultState::Complete; }
    bool streamed() const { return data.streamed; }
    const QString &content() const { return data.content; }
    const QStringList &progress() const { return data.progress; }
    const QVariantList &entries() const { return rows; }

private:
    Presentation data;
    QVariantList rows;
};
