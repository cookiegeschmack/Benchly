#include "Assets.h"
#include "Common.h"
#include <unordered_map>

std::string_view asset(const std::string &name) {
  static const std::unordered_map<std::string, int> ids = {
#include "assets.inc"
  };
  auto i = ids.find(name); return i == ids.end() ? std::string_view() : resource(i->second);
}
