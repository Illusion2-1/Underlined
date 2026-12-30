#pragma once

#include "apifactory.h"

class QNetworkAccessManager;

void registerOpenAI(ApiFactory &factory, QNetworkAccessManager &network);
void registerGemini(ApiFactory &factory, QNetworkAccessManager &network);
void registerChatGpt(ApiFactory &factory, QNetworkAccessManager &network);
void registerDeepL(ApiFactory &factory, QNetworkAccessManager &network);
void registerBergamot(ApiFactory &factory, QNetworkAccessManager &network);
void registerFreeDictionary(ApiFactory &factory, QNetworkAccessManager &network);

inline ApiFactory makeApiFactory(QNetworkAccessManager &network)
{
    ApiFactory factory;
    registerOpenAI(factory, network);
    registerDeepL(factory, network);
    registerChatGpt(factory, network);
    registerBergamot(factory, network);
    registerFreeDictionary(factory, network);
    registerGemini(factory, network);
    return factory;
}
