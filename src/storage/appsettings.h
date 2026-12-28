#pragma once

#include <QSettings>

class AppSettings final : public QSettings
{
public:
    AppSettings();
    static QString directory();
    QString logLevel() const;
};
