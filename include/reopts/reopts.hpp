#pragma once

//
//                                                             ░██
//                                                             ░██
//                ░██░████  ░███████   ░███████  ░████████  ░████████  ░███████
// ░█████  ░█████ ░███     ░██    ░██ ░██    ░██ ░██    ░██    ░██    ░██
//                ░██      ░█████████ ░██    ░██ ░██    ░██    ░██     ░███████
//                ░██      ░██        ░██    ░██ ░███   ░██    ░██           ░██
//                ░██       ░███████   ░███████  ░██░█████      ░████  ░███████
//                                               ░██
//                                               ░██
//

//   SPDX-FileCopyrightText: 2026 Carlos Nihelton <cn@olivec.dev>
//   SPDX-License-Identifier: Apache-2.0
//

// Umbrella facade for the full public API: `parse()` into `Parsed<T>`
// (prog stripping + shape dispatch), annotations (user vocabulary), styles
// (config, concepts, `GNUStyle`) with `parse_value` and errors, and help
// rendering. The engine underneath (`detail::parse_struct` et al.) is
// internal. Include the individual headers directly for a smaller surface:
// `parser.hpp` when no member needs chrono, `chrono.hpp` for `Format`
// members, `help.hpp` for `help_message`, and `annotations.hpp`/`style.hpp`
// for vocabulary/custom styles. Keep parsing in a CLI-specific TU (the
// shared loop instantiates per TU); expect full rebuilds on header touch.
// `detail/` headers are internal and unstable: never include them directly.
#include "reopts/annotations.hpp"
#include "reopts/style.hpp"
#include "reopts/parser.hpp"
#include "reopts/chrono.hpp"
#include "reopts/help.hpp"
