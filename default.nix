with (import <nixpkgs> {});
mkShell {
  buildInputs = [ ruby bundler ];
  # Native extensions link against the exact Ruby build from the Nix store.
  BUNDLE_APP_CONFIG = ".bundle/nix";
  BUNDLE_PATH = "vendor/bundle/${builtins.baseNameOf ruby.outPath}";
  shellHook = ''
    serve() {
      bundle install && ./_source/serve.sh
    }
    if [[ $- == *i* ]]; then
      serve
    fi
  '';
}
