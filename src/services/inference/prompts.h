#pragma once

#include "input.h"
#include "translationconstraints.h"

namespace Inference::Prompts {
QString content(const InferenceInput &input);
QString instructions(const InferenceInput &input, bool combined);
QString source(const QString &language);
QString discovery(const QString &strategy);
QString translationRules();
QString thinking(const TranslationConstraints &constraints, bool hasMatches);
QString review(int maxTurns);
QString correction(TranslationConstraints::Issue issue);
}
