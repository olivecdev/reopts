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

// Umbrella facade for the full API: the lexer (Token, Lexer, styles) and the
// parser (parse_value, ParamSpec, parse_struct). Include the individual
// headers directly for a smaller surface.
#include "reopts/lexer.hpp"
#include "reopts/parser.hpp"
#include "reopts/help.hpp"
