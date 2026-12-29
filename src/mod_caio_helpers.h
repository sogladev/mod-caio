/*
 * This file is part of mod-caio.
 *
 * This program is free software; you can redistribute it and/or modify
 * it under the terms of the GNU General Public License as published by
 * the Free Software Foundation; either version 2 of the License, or
 * (at your option) any later version.
 *
 * This program is distributed in the hope that it will be useful,
 * but WITHOUT ANY WARRANTY; without even the implied warranty of
 * MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE. See the
 * GNU General Public License for more details.
 *
 * You should have received a copy of the GNU General Public License along
 * with this program. If not, see <http://www.gnu.org/licenses/>.
 */

#pragma once

#include "Define.h"
#include "ObjectGuid.h"
#include "smallfolk.h"
#include <charconv>
#include <cmath>
#include <limits>
#include <optional>
#include <string_view>
#include <system_error>

namespace ModCaio
{
    static inline std::optional<uint64> ParseUnsignedDecimal(std::string_view text)
    {
        if (text.empty() || text.front() < '0' || text.front() > '9')
            return std::nullopt;

        uint64 value = 0;
        auto const result = std::from_chars(text.data(), text.data() + text.size(), value);
        if (result.ec != std::errc{} || result.ptr != text.data() + text.size())
            return std::nullopt;

        return value;
    }

    static inline std::optional<ObjectGuid::LowType> LuaValToLowGuid(LuaVal const& value)
    {
        if (value.isnumber())
        {
            double num = value.num();
            if (std::isfinite(num) && num >= 0.0 && std::floor(num) == num &&
                num <= static_cast<double>(std::numeric_limits<ObjectGuid::LowType>::max()))
                return ObjectGuid::LowType(static_cast<uint64>(num));

            return std::nullopt;
        }

        if (value.isstring())
        {
            std::optional<uint64> const number = ParseUnsignedDecimal(value.str());
            if (!number || *number > std::numeric_limits<ObjectGuid::LowType>::max())
                return std::nullopt;

            return ObjectGuid::LowType(*number);
        }

        return std::nullopt;
    }

    static inline std::optional<ObjectGuid> LuaValToObjectGuid(LuaVal const& value)
    {
        if (value.isnumber())
        {
            double num = value.num();
            if (std::isfinite(num) && num >= 0.0 && std::floor(num) == num && num < std::ldexp(1.0, 64))
            {
                uint64 low = static_cast<uint64>(num);
                if (low <= std::numeric_limits<ObjectGuid::LowType>::max())
                    return ObjectGuid::Create<HighGuid::Player>(ObjectGuid::LowType(low));
                return ObjectGuid(low);
            }

            return std::nullopt;
        }

        if (value.isstring())
        {
            std::optional<uint64> const number = ParseUnsignedDecimal(value.str());
            if (!number)
                return std::nullopt;

            if (*number <= std::numeric_limits<ObjectGuid::LowType>::max())
                return ObjectGuid::Create<HighGuid::Player>(ObjectGuid::LowType(*number));
            return ObjectGuid(*number);
        }

        return std::nullopt;
    }
}
