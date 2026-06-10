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
            # glib-networking 提供 GIO 的 TLS 后端（GnuTLS/OpenSSL 模块）。
            # 缺少它时 GIO 只有占位的 GDummyTlsBackend，所有走 GIO TLS 的功能
            # （src/server/gemini.c 的 g_tls_server_connection_new 等）都会报
            # "TLS support is not available"。需配合下方 GIO_EXTRA_MODULES 使用。
            glib-networking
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
            # 让 GIO 在非 NixOS（含 macOS）下也能找到 glib-networking 的 TLS 模块，
            # 否则 g_tls_backend_get_default() 仍返回 GDummyTlsBackend。
            # Nix 在求值时把 ''${pkgs.glib-networking} 插值为其 store 路径。
            # 现状：已在 aarch64-darwin 上验证可用，默认后端为 GTlsBackendGnutls，
            # tests/test_config.c 的 /config/app/starts-with-gemini 真正运行通过。
            # 该测试中针对 "TLS support is not available" 的 skip 仅作兜底，
            # 留给缺少 glib-networking 模块的环境（如沙箱/精简 CI）。
            export GIO_EXTRA_MODULES="${pkgs.glib-networking}/lib/gio/modules"
            echo "Entered philatelist dev shell"
          '';
        };
      });
}
