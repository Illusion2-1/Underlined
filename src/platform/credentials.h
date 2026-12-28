#pragma once

#include "core/ports/credentialstore.h"
#include <memory>

// Implemented by the selected platform backend.
std::shared_ptr<CredentialStore> systemCredentialStore();
