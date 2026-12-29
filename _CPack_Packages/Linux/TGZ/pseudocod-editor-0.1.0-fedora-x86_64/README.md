# Pseudocod Editor for Fedora

This package is for Fedora Linux x86_64. It contains the editor and its
interpreter. Qt 6 runtime libraries are required.

On Fedora, install the runtime if needed:

```sh
sudo dnf install qt6-qtbase-gui
```

## Install

Extract the archive, open a terminal in the extracted folder, and run:

```sh
./install.sh
```

This installs the app under `~/.local/opt/pseudocod-editor` and adds it to
your user application menu. It does not require administrator privileges.

You can also run it directly from the extracted archive with:

```sh
./bin/pseudocod-editor
```
