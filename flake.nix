#
#                                                             ░██               
#                                                             ░██               
#                ░██░████  ░███████   ░███████  ░████████  ░████████  ░███████  
#░██████ ░██████ ░███     ░██    ░██ ░██    ░██ ░██    ░██    ░██    ░██        
#                ░██      ░█████████ ░██    ░██ ░██    ░██    ░██     ░███████  
#                ░██      ░██        ░██    ░██ ░███   ░██    ░██           ░██ 
#                ░██       ░███████   ░███████  ░██░█████      ░████  ░███████  
#                                               ░██                             
#                                               ░██                             
#
#   SPDX-FileCopyrightText: 2026 Carlos Nihelton <cn@olivec.dev>
#   SPDX-License-Identifier: Apache-2.0
#
{
  description = "reopts - C++26 static-reflection command line parser (headers and dev shell)";

  inputs = {
    nixpkgs.url = "github:NixOS/nixpkgs/nixos-unstable";
    utils.url = "github:numtide/flake-utils";
  };

  outputs =
    {
      self,
      nixpkgs,
      utils,
    }:
    utils.lib.eachDefaultSystem (
      system:
      let
        pkgs = import nixpkgs { inherit system; };

        reopts = pkgs.gcc16Stdenv.mkDerivation {
          pname = "reopts";
          # Must match project(VERSION ...) in CMakeLists.txt.
          version = "0.0.1";

          # Tracked sources only (build/ is gitignored, so no local build
          # trees leak into the store).
          src = self;

          nativeBuildInputs = with pkgs; [
            cmake
            ninja
          ];

          # Header-only: no runtime dependencies. The test suite stays off
          # (it needs the reflection-capable compiler plus the ut mirror
          # network); downstream suites exercise the headers.
          cmakeFlags = [
            "-DCMAKE_BUILD_TYPE=Release"
            "-DREOPTS_BUILD_TESTS=OFF"
          ];

          meta = with pkgs.lib; {
            description = "C++26 static-reflection command line parser (header-only)";
            homepage = "https://github.com/olivecdev/reopts";
            license = licenses.asl20;
            platforms = platforms.linux;
          };
        };
      in
      {
        packages.reopts = reopts;
        packages.default = reopts;

        devShells.default = pkgs.mkShell {
          # Development time executables
          nativeBuildInputs = with pkgs; [
            # AFL++ engine fuzzing: the gcc plugin must be built against the
            # same GCC that compiles the target. The derivation builds it
            # with stdenvNoCC + an explicit `gcc` input (not `stdenv`), so
            # override THAT (a plain prebuilt aflplusplus links older GCC
            # internals and its plugin fails to load under gcc16).
            (aflplusplus.override { gcc = gcc16; })
            llvmPackages_22.clang-tools
            llvmPackages_22.clang
            cmake
            cppcheck
            gdb
            gcc16
            git
            linuxPackages.perf # Hardware counters (perf stat/record)
            ninja
            nixfmt
          ];

          # Development and runtime libraries
          buildInputs = with pkgs; [
            ut # Unit testing library
          ];

          shellHook = ''
            export CPM_USE_LOCAL_PACKAGES=1
            echo "Welcome to the reopts development shell!"
          '';
        };
      }
    );
}
