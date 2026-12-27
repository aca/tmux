{ pkgs ? import <nixpkgs> {} }:

pkgs.mkShell ({
  nativeBuildInputs = with pkgs; [
    autoconf automake bison gnumake pkg-config zig
  ];
  buildInputs = with pkgs; [
    libevent ncurses utf8proc
  ] ++ lib.optional stdenv.hostPlatform.isDarwin jemalloc;

  # Keep the generated Makefile usable outside the development shell.
  ZIG = "${pkgs.zig}/bin/zig";
} // pkgs.lib.optionalAttrs pkgs.stdenv.hostPlatform.isDarwin {
  # The Nix SDK supplies resolv.h and libresolv as separate packages.
  CPPFLAGS = "-isystem ${pkgs.darwin.libresolv.dev}/include";
  LDFLAGS = "-L${pkgs.darwin.libresolv}/lib";
})
