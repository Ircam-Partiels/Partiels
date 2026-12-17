#!/bin/sh

ThisPath="$( cd -- "$(dirname "$0")" >/dev/null 2>&1 ; pwd -P )"
Uninstall=0
UseHome=0

while [ $# -gt 0 ]; do
    case "$1" in
        --home)
            UseHome=1
        ;;
        --uninstall)
            Uninstall=1
        ;;
        --help)
            echo "Usage: $0 with optional arguments"
            echo "  --uninstall (uninstall the Partiels application, its desktop integration and the Partiels command)"
            echo "  --home (install for the current user in \"\$HOME/opt/Partiels\" with the Partiels command in \"\$HOME/.local/bin\", without root access)"
            exit 0
        ;;
        *)
            printf '\033[0;31m%s\033[0m\n' "Unknown option $1 (see --help)"
            exit 1
        ;;
    esac
    shift
done

if [ "$UseHome" = "1" ]; then
    if [ "$(id -u)" = "0" ]; then
        printf '\033[0;31m%s\033[0m\n' "Running as root, if you wish to do a user-local install, please run this installer as a regular user."
        exit 1
    fi
    Sudo=""
    InstallPath="$HOME/opt/Partiels"
    BinPath="$HOME/.local/bin"
    DesktopPath="${XDG_DATA_HOME:-$HOME/.local/share}/applications"
else
    if [ "$(id -u)" = "0" ]; then
        Sudo=""
    elif command -v sudo >/dev/null 2>&1; then
        Sudo="sudo"
    else
        printf '\033[0;31m%s\033[0m\n' "Running as a regular user, if you wish to do a global install, please run this installer as root (or install sudo), or use the --home option."
        exit 1
    fi
    InstallPath="/opt/Partiels"
    BinPath="/usr/bin"
    DesktopPath="/usr/share/applications"
fi

if [ "$Uninstall" = "1" ]; then
    printf '\033[0;34m%s\033[0m\n' "Uninstalling Partiels from $InstallPath, its desktop integration and the Partiels command"
    $Sudo rm -rf "$InstallPath" || exit 1
    $Sudo rm -f "$BinPath/Partiels" "$DesktopPath/Partiels.desktop" || exit 1
else
    printf '\033[0;34m%s\033[0m\n' "Installing Partiels to $InstallPath with its desktop integration and the Partiels command in $BinPath"
    $Sudo mkdir -p "$InstallPath" "$BinPath" "$DesktopPath" || exit 1
    $Sudo cp -rf "$ThisPath/." "$InstallPath/" || exit 1
    $Sudo ln -sf "$InstallPath/Partiels" "$BinPath/Partiels" || exit 1
    # The desktop entry refers to the Partiels command and to the icon of the installation directory
    sed -e "s|/usr/bin/Partiels|$BinPath/Partiels|" -e "s|/opt/Partiels/|$InstallPath/|" "$ThisPath/Partiels.desktop" | $Sudo tee "$DesktopPath/Partiels.desktop" > /dev/null || exit 1
    case ":$PATH:" in
        *":$BinPath:"*)
        ;;
        *)
            printf '\033[0;33m%s\033[0m\n' "Add $BinPath to the PATH to run the Partiels command from a terminal."
        ;;
    esac
fi
