#pragma once
#include <array>
#include <string>
namespace dtm {
// Implemented in platform/macos/keys.cpp using the pinned Windows parser.
std::array<std::string,4> bindings(const std::string& text);
std::string keyName(const std::string& text);
std::string canonical(const std::string& text);
}
