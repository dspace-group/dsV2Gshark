#!/bin/sh
set -eu
export LC_ALL=C

lua_dir=$(CDPATH= cd "$(dirname "$0")" && pwd)
root=$(CDPATH= cd "$lua_dir/../../.." && pwd)

fail() {
    printf '%s\n' "$*" >&2
    exit 1
}

case $# in
    0) archives= ;;
    1) archives=$(CDPATH= cd "$1" && pwd) ;;
    *) fail "Usage: sh update_headers.sh [archive-directory]" ;;
esac
releases=$(awk '
    { sub(/\r$/, ""); sub(/#.*/, "") }
    NF && $1 != "default" {
        gsub(/\./, "", $1)
        print $1, $2, tolower($7)
    }
' "$root/lua-versions.conf")
work=$(mktemp -d)
trap 'rm -rf "$work"' EXIT
trap 'exit 1' HUP INT TERM

update_release() {
    release=lua-$2
    if [ -n "$archives" ]; then
        archive=$archives/$release.tar.gz
        [ -f "$archive" ] || fail "Missing Lua archive: $archive"
    else
        archive=$work/$release.tar.gz
        printf 'Downloading %s.tar.gz\n' "$release" >&2
        curl --fail --silent --show-error --location --max-time 90 \
            --output "$archive" "https://www.lua.org/ftp/$release.tar.gz"
    fi

    if command -v sha256sum >/dev/null 2>&1; then
        sum=$(sha256sum < "$archive")
    elif command -v shasum >/dev/null 2>&1; then
        sum=$(shasum -a 256 < "$archive")
    else
        fail "Updating Lua headers needs sha256sum or shasum"
    fi
    [ "${sum%% *}" = "$3" ] || fail "SHA-256 mismatch for $archive"

    include=$work/lua-$1/include
    mkdir -p "$include"
    set -- lua.h luaconf.h lauxlib.h lualib.h
    tar -xzf "$archive" -C "$include" --strip-components 2 \
        "$release/src/$1" "$release/src/$2" "$release/src/$3" "$release/src/$4"
    for header do
        file=$include/$header
        [ -f "$file" ] && [ ! -L "$file" ] && [ -s "$file" ] ||
            fail "Missing or invalid $header in $archive"
    done
}

while read -r abi version sha; do
    update_release "$abi" "$version" "$sha"
done <<EOF
$releases
EOF

for include in "$work"/lua-*/include; do
    destination=$lua_dir/${include#"$work"/}
    mkdir -p "$destination"
    cp "$include"/*.h "$destination/"
done
