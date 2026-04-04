# Lua_minify

This is a conservative, simplified minifier, not a faithful/full port of luasrcdiet <https://github.com/jirutka/luasrcdiet>.

It does NOT implement token-aware transformations (safe-space removal between tokens), optional semicolon removal, identifier mangling/obfuscation, or other advanced optimizations that luasrcdiet provides.

## Optional LuaSrcDiet integration

`mod-caio` now supports an optional build-time LuaSrcDiet step (disabled by default) that can process Lua client scripts and copy them into the runtime client script directory.

See `modules/mod-caio/README.md` for CMake options:
- `CAIO_ENABLE_LUASRCDIET`
- `CAIO_LUASRCDIET_SOURCE_DIR`
- `CAIO_LUASRCDIET_OUTPUT_DIR`

When this is enabled, the build-time LuaSrcDiet output can be used as the source for `CAIO.ClientScriptPath`.