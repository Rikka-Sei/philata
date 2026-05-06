{
  description = "Philatelist collection service development environment";

  inputs = {
    nixpkgs.url = "github:NixOS/nixpkgs/nixos-25.05";
    flake-utils.url = "github:numtide/flake-utils";
  };

  outputs = { self, nixpkgs, flake-utils }:
    flake-utils.lib.eachDefaultSystem (system:
      let
        pkgs = import nixpkgs {
          inherit system;
        };
        libgdaOrm = pkgs.libgda5.override {
          mysqlSupport = true;
          libmysqlclient = pkgs.mariadb-connector-c;
          postgresSupport = true;
          libpq = pkgs.postgresql;
        };
      in {
        devShells.default = pkgs.mkShell {
          packages = with pkgs; [
            autoconf
            automake
            bear
            gcc
            gdb
            glib
            imagemagick
            libgdaOrm
            libconfig
            libmicrohttpd
            libsodium
            libtool
            mariadb
            mariadb-connector-c
            nixfmt-rfc-style
            pkg-config
            postgresql
            python3
            sqlite
          ] ++ pkgs.lib.optionals pkgs.stdenv.isDarwin [
            libiconv
          ];

          shellHook = ''
            export LANG=C.UTF-8
            export LC_ALL=C.UTF-8
            echo "Entered philatelist dev shell"
          '';
        };
      });
}
