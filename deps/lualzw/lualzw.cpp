/**
 * C++ port of lualzw-zeros (https://github.com/Rochet2/lualzw)
 * LZW compression compatible with the Lua decompressor used by AIO client.
 *
 * MIT License - Copyright (c) 2016 Rochet2
 */

#include "lualzw.h"

#include <cstdint>
#include <string>
#include <unordered_map>

namespace lualzw
{
    namespace
    {
        // Encode two byte values as a 2-character string (a code word).
        inline std::string MakeCode(uint8_t a, uint8_t b)
        {
            char buf[2];
            buf[0] = static_cast<char>(a);
            buf[1] = static_cast<char>(b);
            return std::string(buf, 2);
        }

        // Add a new entry to the compression dictionary.
        // Mirrors Lua dictAddA: assigns char(a, b) as the code for str.
        inline void DictAdd(std::string const& str, std::unordered_map<std::string, std::string>& dict, int& a, int& b)
        {
            if (a >= 256)
            {
                a = 1;
                b = b + 1;
                if (b >= 256)
                {
                    dict.clear();
                    b = 2;
                }
            }
            dict[str] = MakeCode(static_cast<uint8_t>(a), static_cast<uint8_t>(b));
            a = a + 1;
        }

    } // anonymous namespace

    std::string compress(std::string const& input)
    {
        size_t const len = input.size();
        if (len <= 1)
            return std::string("u") + input;

        // Base dictionary: single byte i -> code {i, 1}
        std::unordered_map<std::string, std::string> basedict;
        basedict.reserve(256);
        for (int i = 0; i < 256; ++i)
        {
            std::string key(1, static_cast<char>(i));
            basedict[key] = MakeCode(static_cast<uint8_t>(i), 1);
        }

        std::unordered_map<std::string, std::string> dict;
        int a = 1, b = 2;

        std::string result("c"); // compressed marker
        size_t resultLen = 1;

        std::string word;
        for (size_t i = 0; i < len; ++i)
        {
            std::string wc = word;
            wc += input[i];

            if (basedict.find(wc) == basedict.end() && dict.find(wc) == dict.end())
            {
                // wc not in any dictionary — output code for word
                auto it = basedict.find(word);
                std::string const& code = (it != basedict.end()) ? it->second : dict[word];
                result += code;
                resultLen += code.size();

                if (len <= resultLen)
                    return std::string("u") + input;

                DictAdd(wc, dict, a, b);

                word.assign(1, input[i]);
            }
            else
            {
                word = std::move(wc);
            }
        }

        // Output code for the remaining word
        {
            auto it = basedict.find(word);
            std::string const& code = (it != basedict.end()) ? it->second : dict[word];
            result += code;
            resultLen += code.size();
        }

        if (len <= resultLen)
            return std::string("u") + input;

        return result;
    }

} // namespace lualzw
