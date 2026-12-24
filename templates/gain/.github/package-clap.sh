#!/usr/bin/env bash
# Turns each plugin in PACKAGE_DIR into the form that hosts load: a file that
# ends in `.clap` or, on macOS, a bundle, which is a directory that ends in
# `.clap`. The release workflows run it in the project's directory on each
# runner. RUNNER_OS is `Linux`, `macOS` or `Windows`, and TAG is the release's tag.
set -euo pipefail

plugin_id() {
    find "$1" -name '*.zn' -exec sed -nE 's/^[A-Za-z0-9]+\.id String\("([^"]+)"\);.*/\1/p' {} +
}

for plugin in "$PACKAGE_DIR"/*; do
    name=$(basename "${plugin%.*}")
    bundle=$PACKAGE_DIR/$name.clap
    if [[ "$RUNNER_OS" != macOS ]]; then
        mv "$plugin" "$bundle"
        continue
    fi
    # The id that the plugin type declares, as in `Gain.id String("org.example.gain");`,
    # in the plugin's own package or in a library package.
    id=$(plugin_id "bin/$name")
    if [[ -z "$id" && -d lib ]]; then id=$(plugin_id lib); fi
    if [[ ! "$id" =~ ^[A-Za-z0-9.-]+$ ]]; then
        echo "::error::Found no single plugin id for bin/$name, in bin/$name or lib, that consists of letters, digits, dots and hyphens."
        exit 1
    fi
    mkdir -p "$bundle/Contents/MacOS"
    mv "$plugin" "$bundle/Contents/MacOS/$name"
    cat > "$bundle/Contents/Info.plist" <<END
<?xml version="1.0" encoding="UTF-8"?>
<!DOCTYPE plist PUBLIC "-//Apple//DTD PLIST 1.0//EN" "http://www.apple.com/DTDs/PropertyList-1.0.dtd">
<plist version="1.0">
<dict>
  <key>CFBundleExecutable</key><string>$name</string>
  <key>CFBundleIdentifier</key><string>$id</string>
  <key>CFBundleName</key><string>$name</string>
  <key>CFBundlePackageType</key><string>BNDL</string>
  <key>CFBundleShortVersionString</key><string>${TAG#v}</string>
  <key>CFBundleVersion</key><string>${TAG#v}</string>
</dict>
</plist>
END
    # Signed without a developer certificate, as macOS needs at least.
    codesign --force --sign - "$bundle"
done
