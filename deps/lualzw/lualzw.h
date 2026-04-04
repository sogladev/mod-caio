/**
 * C++ port of lualzw-zeros (https://github.com/Rochet2/lualzw)
 * LZW compression compatible with the Lua decompressor used by AIO client.
 *
 * MIT License - Copyright (c) 2016 Rochet2
 */

#pragma once

#include <string>

namespace lualzw
{
    /// Compress input using the lualzw-zeros algorithm.
    /// Returns a string starting with 'c' (compressed data) or 'u' (uncompressed
    /// passthrough if compression did not reduce size).
    std::string compress(std::string const& input);

} // namespace lualzw
