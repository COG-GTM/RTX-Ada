// ado-utils -- Utility operations for ADO (C++ port of ADO.Utils)
// SPDX-License-Identifier: Apache-2.0
#pragma once

#include <cstddef>
#include <optional>
#include <string>
#include <vector>

#include "ado/ado.hpp"

namespace ado::utils {

// Util.Beans.Objects.Object is modelled as an optional 64-bit integer:
// a disengaged optional is the Null_Object.
using Object = std::optional<long long>;

Object to_object(Identifier id);
Identifier to_identifier(const Object& value);

std::size_t hash(Identifier key);

using IdentifierVector = std::vector<Identifier>;

// Comma separated list of identifiers.  Each identifier is rendered with
// Ada's Integer'Image convention (a leading space for non-negative values).
std::string to_parameter_list(const IdentifierVector& list);

// Ada 'Image of an integer: leading space when non-negative.
std::string ada_image(long long value);

}  // namespace ado::utils
