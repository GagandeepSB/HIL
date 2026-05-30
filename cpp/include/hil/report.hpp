#pragma once

#include <string>

#include "hil/domains.hpp"

namespace hil {

std::string render_readiness_report_json(const DomainProfile& profile);

}  // namespace hil
