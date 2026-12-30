#pragma once
#include <cstdint>
#include <string>
#include <string_view>
#include "pl/Signature.h"

namespace pl::memory {
inline std::uintptr_t resolveSignature(std::string_view signature, const char* module) {
    return pl::signature::pl_resolve_signature(std::string(signature).c_str(), module);
}
}  // namespace pl::memory
