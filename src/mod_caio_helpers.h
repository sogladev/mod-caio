#pragma once

#include <cmath>
#include <limits>
#include <optional>
#include <string>
#include "ObjectGuid.h"
#include "smallfolk.h"

namespace ModCaio
{
    static inline std::optional<ObjectGuid::LowType> LuaValToLowGuid(LuaVal const& value)
    {
        if (value.isnumber())
        {
            double num = value.num();
            if (std::isfinite(num) && num >= 0.0 && num <= static_cast<double>(std::numeric_limits<ObjectGuid::LowType>::max()))
                return ObjectGuid::LowType(static_cast<uint64>(num));

            return std::nullopt;
        }

        if (value.isstring())
        {
            try
            {
                uint64 number = std::stoull(value.str());
                return ObjectGuid::LowType(number);
            }
            catch (...)
            {
                return std::nullopt;
            }
        }

        return std::nullopt;
    }

    static inline std::optional<ObjectGuid> LuaValToObjectGuid(LuaVal const& value)
    {
        if (value.isnumber())
        {
            double num = value.num();
            if (std::isfinite(num) && num >= 0.0 && num < 18446744073709551616.0)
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
            try
            {
                uint64 number = std::stoull(value.str());
                if (number <= std::numeric_limits<ObjectGuid::LowType>::max())
                    return ObjectGuid::Create<HighGuid::Player>(ObjectGuid::LowType(number));
                return ObjectGuid(number);
            }
            catch (...)
            {
                return std::nullopt;
            }
        }

        return std::nullopt;
    }
}
