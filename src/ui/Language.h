#pragma once

#include "storage/Settings.h"

// The texts in the source code are German; translations/ holds the other languages.
namespace Language {

// Anything but German is shown in English. To be called once, before the first window.
void apply(Settings::Language language);

} // namespace Language
