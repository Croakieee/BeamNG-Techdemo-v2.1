#pragma once

#include <string_view>

namespace beamng {

bool matchesWildcard(std::string_view pattern, std::string_view text);

}
