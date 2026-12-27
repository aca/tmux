{
  description = "tmux with Zig SIMD acceleration";

  inputs.nixpkgs.url = "github:NixOS/nixpkgs/nixpkgs-unstable";

  outputs =
    { self, nixpkgs }:
    let
      forAllSystems = nixpkgs.lib.genAttrs [
        "aarch64-darwin"
        "aarch64-linux"
        "x86_64-linux"
      ];
    in
    {
      packages = forAllSystems (
        system:
        let
          pkgs = nixpkgs.legacyPackages.${system};
          tmux = pkgs.tmux.overrideAttrs (old: {
            version = "next-3.9";
            src = ./.;
            # Let Autotools drive the build without Zig's build.zig hooks.
            env.ZIG = "${pkgs.zig}/bin/zig";
            buildInputs =
              old.buildInputs
              ++ [
                pkgs.zlib
                pkgs.libpng
                pkgs.jemalloc
              ]
              ++ pkgs.lib.optional pkgs.stdenv.hostPlatform.isDarwin pkgs.darwin.libresolv;
            configureFlags = old.configureFlags ++ [
              "--disable-debug"
              "--enable-zig"
              "--enable-jemalloc"
            ];
            preBuild = ''
              export ZIG_GLOBAL_CACHE_DIR="$TMPDIR/zig-cache"
            '';
            doCheck = true;
          });
        in
        {
          inherit tmux;
          default = tmux;
        }
      );

      checks = forAllSystems (system: {
        inherit (self.packages.${system}) tmux;
      });

      devShells = forAllSystems (system: {
        default = import ./shell.nix { pkgs = nixpkgs.legacyPackages.${system}; };
      });
    };
}
