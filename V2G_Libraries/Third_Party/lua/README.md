# Lua headers

Lua headers taken from https://www.lua.org/ftp/

## Updating the headers

Update the [Lua matrix](../../../lua-versions.conf) using the exact release and SHA-256 from the [official Lua download page](https://www.lua.org/ftp/). Then run `sh ./update_headers.sh` from this directory. The updater requires `curl`, `tar`, and either `sha256sum` or `shasum` in addition to the usual shell utilities. If you already have all the pinned archives, pass their directory as the sole argument to use them without downloading.