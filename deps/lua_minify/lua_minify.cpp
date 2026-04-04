/**
 * Lightweight Lua source minifier.
 * Strips comments and excess whitespace while preserving string literals.
 */

#include "lua_minify.h"

#include <string>

namespace lua_minify
{
    namespace
    {
        // Count consecutive '=' characters starting at pos.
        int CountEquals(std::string const& s, size_t pos)
        {
            int n = 0;
            while (pos < s.size() && s[pos] == '=')
            {
                ++n;
                ++pos;
            }
            return n;
        }

    } // anonymous namespace

    std::string minify(std::string const& input)
    {
        enum State
        {
            NORMAL,
            DQUOTE,
            SQUOTE,
            LONG_STRING,
            LINE_COMMENT,
            BLOCK_COMMENT
        };

        std::string out;
        out.reserve(input.size());

        size_t const len = input.size();
        State state = NORMAL;
        int longLevel = 0;
        bool lastWasSpace = false;
        bool lineStart = true;

        for (size_t i = 0; i < len; ++i)
        {
            char c = input[i];

            // Skip \r globally (normalise line endings).
            if (c == '\r')
                continue;

            switch (state)
            {
                case NORMAL:
                {
                    // -- comment?
                    if (c == '-' && i + 1 < len && input[i + 1] == '-')
                    {
                        size_t j = i + 2;
                        // --[=*[ block comment?
                        if (j < len && input[j] == '[')
                        {
                            int level = CountEquals(input, j + 1);
                            size_t k = j + 1 + static_cast<size_t>(level);
                            if (k < len && input[k] == '[')
                            {
                                state = BLOCK_COMMENT;
                                longLevel = level;
                                i = k; // loop ++i will advance past '['
                                continue;
                            }
                        }
                        state = LINE_COMMENT;
                        i += 1; // skip second '-', loop ++i goes to first comment char
                        continue;
                    }

                    // [=*[ long string?
                    if (c == '[')
                    {
                        int level = CountEquals(input, i + 1);
                        size_t k = i + 1 + static_cast<size_t>(level);
                        if (k < len && input[k] == '[')
                        {
                            state = LONG_STRING;
                            longLevel = level;
                            for (size_t x = i; x <= k; ++x)
                                out += input[x];
                            i = k;
                            lastWasSpace = false;
                            lineStart = false;
                            continue;
                        }
                    }

                    if (c == '"')
                    {
                        state = DQUOTE;
                        out += c;
                        lastWasSpace = false;
                        lineStart = false;
                    }
                    else if (c == '\'')
                    {
                        state = SQUOTE;
                        out += c;
                        lastWasSpace = false;
                        lineStart = false;
                    }
                    else if (c == '\n')
                    {
                        // Strip trailing horizontal whitespace.
                        while (!out.empty() && (out.back() == ' ' || out.back() == '\t'))
                            out.pop_back();
                        // Skip blank lines.
                        if (!lineStart)
                            out += '\n';
                        lastWasSpace = false;
                        lineStart = true;
                    }
                    else if (c == ' ' || c == '\t')
                    {
                        // Skip leading whitespace; collapse runs to one space.
                        if (!lineStart && !lastWasSpace)
                        {
                            out += ' ';
                            lastWasSpace = true;
                        }
                    }
                    else
                    {
                        out += c;
                        lastWasSpace = false;
                        lineStart = false;
                    }
                    break;
                }

                case DQUOTE:
                {
                    out += c;
                    if (c == '\\' && i + 1 < len)
                    {
                        ++i;
                        out += input[i];
                    }
                    else if (c == '"')
                    {
                        state = NORMAL;
                        lastWasSpace = false;
                    }
                    break;
                }

                case SQUOTE:
                {
                    out += c;
                    if (c == '\\' && i + 1 < len)
                    {
                        ++i;
                        out += input[i];
                    }
                    else if (c == '\'')
                    {
                        state = NORMAL;
                        lastWasSpace = false;
                    }
                    break;
                }

                case LONG_STRING:
                {
                    out += c;
                    if (c == ']')
                    {
                        int level = CountEquals(input, i + 1);
                        size_t k = i + 1 + static_cast<size_t>(level);
                        if (k < len && input[k] == ']' && level == longLevel)
                        {
                            for (size_t x = i + 1; x <= k; ++x)
                                out += input[x];
                            i = k;
                            state = NORMAL;
                            lastWasSpace = false;
                        }
                    }
                    break;
                }

                case LINE_COMMENT:
                {
                    if (c == '\n')
                    {
                        state = NORMAL;
                        while (!out.empty() && (out.back() == ' ' || out.back() == '\t'))
                            out.pop_back();
                        if (!lineStart)
                            out += '\n';
                        lastWasSpace = false;
                        lineStart = true;
                    }
                    break;
                }

                case BLOCK_COMMENT:
                {
                    if (c == ']')
                    {
                        int level = CountEquals(input, i + 1);
                        size_t k = i + 1 + static_cast<size_t>(level);
                        if (k < len && input[k] == ']' && level == longLevel)
                        {
                            i = k;
                            state = NORMAL;
                        }
                    }
                    break;
                }
            }
        }

        // Remove trailing whitespace.
        while (!out.empty() && (out.back() == ' ' || out.back() == '\t' || out.back() == '\n'))
            out.pop_back();

        if (!out.empty())
            out += '\n';

        return out;
    }

} // namespace lua_minify
