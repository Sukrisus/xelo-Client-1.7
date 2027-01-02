#pragma once

#include <string>

namespace via::bridge {

bool load(const std::string& configDir);
bool enable();
bool disable();

}  // namespace via::bridge
