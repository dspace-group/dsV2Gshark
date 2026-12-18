#!/bin/sh
set -eu
export LC_ALL=C

root=$(CDPATH= cd "$(dirname "$0")/.." && pwd)
platform=${1:-}

fail() {
    printf '%s\n' "$*" >&2
    exit 1
}

case "$platform" in
    windows) ext=dll ;;
    linux|macos) ext=so ;;
    *) fail "Unsupported Lua platform: $platform" ;;
esac
decoders=$(awk -v platform="$platform" -v ext="$ext" '
    { sub(/\r$/, ""); sub(/#.*/, "") }
    NF == 0 || $1 == "default" { next }
    NF != 7 || ($6 != "yes" && $6 != "no") {
        print "Invalid Lua configuration row: " $0 > "/dev/stderr"
        exit 1
    }
    index("," $3 ",", "," platform ",") {
        abi = $1
        gsub(/\./, "", abi)
        printf "%s|v2gLib_%s.%s|%s\n", $1, abi, ext, ($6 == "yes" ? "battery_data_exchange_" abi "." ext : "")
    }
' "$root/lua-versions.conf")

stage_file() {
    [ -f "$1" ] || fail "Missing package input: $1"
    cp "$1" "$dist/$2"
}

dist=$root/dist/$platform
[ ! -L "$root/dist" ] && [ ! -L "$dist" ] || fail "Staging directory must not be a symlink: $dist"
rm -rf "$dist"
mkdir -p "$dist/plugins"

stage_file "$root/LICENSE" dsV2Gshark_LICENSE.txt
stage_file "$root/OSSAcknowledgements.txt" dsV2Gshark_OSSAcknowledgements.txt
readme=$dist/dsV2Gshark_README.txt
awk '{ sub(/\r$/, ""); print }' "$root/README.md" > "$readme"
printf '\n## Decoder libraries in this package (%s)\n\n' "$platform" >> "$readme"
printf '| Lua | EXI | Battery Data Exchange |\n| --- | --- | --- |\n' >> "$readme"
decoder_count=0
while IFS='|' read -r version exi battery; do
    decoder=$root/V2G_Libraries/v2gLib/bin/$exi
    if [ ! -f "$decoder" ]; then
        printf 'Skipping Lua %s: missing decoder input: %s\n' "$version" "$decoder" >&2
        continue
    fi
    stage_file "$decoder" "$exi"
    battery_entry=${battery:-Not supported}
    if [ -n "$battery" ]; then
        battery_input=$root/V2G_Libraries/battery-data-exchange/target/dist/$battery
        if [ -e "$battery_input" ] || [ -L "$battery_input" ]; then
            stage_file "$battery_input" "$battery"
        else
            printf 'Skipping Battery Data Exchange for Lua %s: missing optional decoder input: %s\n' "$version" "$battery_input" >&2
            battery_entry="Not included"
        fi
    fi
    printf '| %s | %s | %s |\n' "$version" "$exi" "$battery_entry" >> "$readme"
    decoder_count=$((decoder_count + 1))
done <<EOF
$decoders
EOF
[ "$decoder_count" -gt 0 ] || fail "No Lua decoder libraries available for $platform"

plugins=$root/Wireshark/plugins
[ -d "$plugins" ] || fail "Missing plugin directory: $plugins"
for plugin in "$plugins"/*.lua; do
    if [ -e "$plugin" ] || [ -L "$plugin" ]; then
        stage_file "$plugin" "plugins/${plugin##*/}"
    fi
done
