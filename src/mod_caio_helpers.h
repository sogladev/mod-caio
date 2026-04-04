#pragma once

#include <optional>
#include <string>
#include <limits>
#include "ObjectGuid.h"
#include "smallfolk.h"

namespace ModCaio
{
    static inline std::optional<ObjectGuid::LowType> LuaValToLowGuid(LuaVal const& value)
    {
        if (value.isnumber())
            return ObjectGuid::LowType(uint64(value.num()));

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
            auto num = uint64(value.num());
            if (num <= std::numeric_limits<ObjectGuid::LowType>::max())
                return ObjectGuid::Create<HighGuid::Player>(ObjectGuid::LowType(num));
            return ObjectGuid(num);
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
