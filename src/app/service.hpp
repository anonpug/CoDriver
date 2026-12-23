// SPDX-License-Identifier: MPL-2.0
#ifndef CREW_APP_SERVICE_HPP
#define CREW_APP_SERVICE_HPP

#include "app/car.hpp"
#include "core/link.hpp"
#include "nbt/app/lifecycle.hpp"

namespace crew {
/* The background process (NBT_ROLE=service): until told to stop. */
int run_service(nbt::app::Lifecycle& lifecycle, Car& car, const Link& link);
void apply_settings(const nbt::app::Lifecycle& lifecycle);
}  // namespace crew

#endif
