{
  description = "C++ environment for reopts with Nix";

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
      in
      {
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
