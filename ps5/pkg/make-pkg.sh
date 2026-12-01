#!/usr/bin/env bash
# Builds Keisho's PS5 title folder into an installable fake package (fPKG),
# with drakmor's LibProsperoPkg in the official .NET 10 SDK container.
#
#   ps5/pkg/make-pkg.sh <title folder> <output folder>
#
# LIBPROSPEROPKG_DIR: a checkout of https://github.com/drakmor/LibProsperoPkg
#   (default: ~/Applications/ps5-dev/LibProsperoPkg).
# DOTNET_IMAGE: the SDK image (default: mcr.microsoft.com/dotnet/sdk:10.0).
#
# The tool is built under the output folder, so the source tree stays clean;
# NuGet's cache is kept in ~/.nuget between runs.
set -euo pipefail

here="$(cd "$(dirname "$(readlink -f "$0")")" && pwd)"
[ $# -eq 2 ] || { echo "usage: $0 <title folder> <output folder>" >&2; exit 2; }
title_dir="$(readlink -f "$1")"
mkdir -p "$2"
out_dir="$(readlink -f "$2")"
lib="$(readlink -f "${LIBPROSPEROPKG_DIR:-$HOME/Applications/ps5-dev/LibProsperoPkg}")"
image="${DOTNET_IMAGE:-mcr.microsoft.com/dotnet/sdk:10.0}"

[ -f "$title_dir/eboot.bin" ] && [ -f "$title_dir/sce_sys/param.json" ] ||
    { echo "$title_dir is not a title folder (eboot.bin, sce_sys/param.json)" >&2; exit 1; }
[ -f "$lib/src/LibProsperoPkg/LibProsperoPkg.csproj" ] ||
    { echo "LibProsperoPkg not found at $lib (set LIBPROSPEROPKG_DIR)" >&2; exit 1; }

tool_src="$out_dir/.pkgtool/src"
mkdir -p "$tool_src" "$HOME/.nuget"
cp "$here/KeishoPkg.csproj" "$here/Program.cs" "$tool_src/"

# The package replaces any earlier one for the same content id and version.
rm -f "$out_dir"/*.pkg

docker run --rm -i --user "$(id -u):$(id -g)" \
    -v "$title_dir:$title_dir:ro" -v "$out_dir:$out_dir" -v "$lib:$lib" -v "$HOME/.nuget:/nuget" \
    -e HOME=/tmp -e DOTNET_CLI_HOME=/tmp -e NUGET_PACKAGES=/nuget/packages \
    -e DOTNET_CLI_TELEMETRY_OPTOUT=1 -e DOTNET_NOLOGO=1 -e DOTNET_SKIP_FIRST_TIME_EXPERIENCE=1 \
    -w "$tool_src" "$image" bash -c '
        set -e
        dotnet build -c Release -nologo -v quiet -p:LIBPROSPEROPKG_DIR="$1" \
            -p:BaseIntermediateOutputPath="$2/.pkgtool/obj/" -o "$2/.pkgtool/bin" > "$2/.pkgtool/build.log" 2>&1 ||
            { cat "$2/.pkgtool/build.log"; exit 1; }
        dotnet "$2/.pkgtool/bin/KeishoPkg.dll" "$3" "$2"
    ' _ "$lib" "$out_dir" "$title_dir"
