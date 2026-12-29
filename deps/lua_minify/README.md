# Lua_minify

This is a conservative, simplified minifier, not a faithful/full port of luasrcdiet <https://github.com/jirutka/luasrcdiet>.

It does NOT implement token-aware transformations (safe-space removal between tokens), optional semicolon removal, identifier mangling/obfuscation, or other advanced optimizations that luasrcdiet provides.

## Optional LuaSrcDiet pre-processing

`mod-caio` ships `tools/run_luasrcdiet.sh` for optional ahead-of-time minification of Lua client scripts. It is run manually and has no CMake options; see `modules/mod-caio/README.md` for preparation steps.
