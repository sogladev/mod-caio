/**
 * Lightweight Lua source minifier.
 * Strips comments and excess whitespace while preserving string literals.
 */

#pragma once

#include <string>

namespace lua_minify
{
    /// Minify Lua source code by stripping comments, collapsing whitespace,
    /// and removing blank lines. String literals (single, double, long) are
    /// preserved verbatim.
    std::string minify(std::string const& input);

} // namespace lua_minify
