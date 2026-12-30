#pragma once

#include "terminology.h"
#include <QStringList>
#include <tl/expected.hpp>

struct DictionarySense {
    QString partOfSpeech;
    QString definition;
    QString example;
    QString exampleTranslation;

    bool operator==(const DictionarySense &other) const
    {
        return partOfSpeech == other.partOfSpeech && definition == other.definition
            && example == other.example && exampleTranslation == other.exampleTranslation;
    }
};

struct DictionaryEntry {
    QString term;
    QString pronunciation;
    QList<DictionarySense> senses;
    QStringList collocations;

    bool operator==(const DictionaryEntry &other) const
    {
        return term == other.term && pronunciation == other.pronunciation
            && senses == other.senses && collocations == other.collocations;
    }
};

// A single provider response can populate either or both views.
struct LookupOutput {
    QString translation;
    QList<DictionaryEntry> entries;
    QList<TermObservation> observations;
    TermUsage termUsage;

    bool operator==(const LookupOutput &other) const
    {
        return translation == other.translation && entries == other.entries && observations == other.observations
            && termUsage == other.termUsage;
    }
};

using LookupResult = tl::expected<LookupOutput, QString>;
