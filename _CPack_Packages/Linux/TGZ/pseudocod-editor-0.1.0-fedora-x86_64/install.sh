#!/usr/bin/env bash
set -euo pipefail

package_dir="$(cd -- "$(dirname -- "$0")" && pwd)"
install_dir="${HOME}/.local/opt/pseudocod-editor"
applications_dir="${XDG_DATA_HOME:-${HOME}/.local/share}/applications"

mkdir -p "$install_dir" "$applications_dir"
install -m 755 "$package_dir/bin/pseudocod-editor" "$install_dir/"
install -m 755 "$package_dir/bin/pseudocode_interpreter" "$install_dir/"

cat > "$applications_dir/pseudocod-editor.desktop" <<EOF
[Desktop Entry]
Type=Application
Name=Pseudocod Editor
Comment=Editor and runner for pseudocod programs
Exec="$install_dir/pseudocod-editor"
Icon=accessories-text-editor
Terminal=false
Categories=Development;IDE;
EOF

echo "Installed Pseudocod Editor. It should appear in your application menu."
