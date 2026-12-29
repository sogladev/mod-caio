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

#include "mod_caio.h"

#include "Chat.h"
#include "Config.h"
#include "Log.h"
#include "Player.h"
#include "SharedDefines.h"
#include "WorldPacket.h"
#include "WorldSession.h"
#include "WorldSessionMgr.h"
#include "lua_minify.h"
#include <algorithm>
#include <boost/crc.hpp>
#include <cmath>
#include <cstddef>
#include <fstream>
#include <iterator>
#include <limits>
#include <string>
#include <utility>

namespace
{
    constexpr uint32 MIN_MESSAGE_PARTS = 2;
    constexpr uint32 MAX_MESSAGE_PARTS = 64;
    constexpr std::size_t MAX_CLIENT_PAYLOAD_BYTES = 16 * 1024;
    constexpr std::size_t MAX_PLAYER_MESSAGE_BUFFERS = 16;
    constexpr std::size_t MAX_PLAYER_BUFFERED_BYTES = 64 * 1024;
    constexpr uint32 MAX_BLOCK_ARG_COUNT = 15;

    uint32 ReadBoundedOption(char const* key, uint32 defaultValue, uint32 minValue, uint32 maxValue)
    {
        uint32 const value = sConfigMgr->GetOption<uint32>(key, defaultValue);
        if (value < minValue || value > maxValue)
        {
            LOG_ERROR("module", "{} = {} is outside the supported range {}..{}; using default {}", key, value, minValue, maxValue, defaultValue);
            return defaultValue;
        }

        return value;
    }

    std::size_t BufferByteCount(LongMessageBuffer const& buffer)
    {
        std::size_t bytes = 0;
        for (auto const& entry : buffer.Data)
            bytes += entry.second.size();

        return bytes;
    }

    bool IsValidAddonRelativePath(std::string const& path)
    {
        if (path.empty() || path.front() == '/' || path.front() == '\\')
            return false;

        if (path.size() >= 2 && path[1] == ':')
            return false;

        std::size_t start = 0;
        while (start <= path.size())
        {
            std::size_t const end = path.find_first_of("/\\", start);
            std::size_t const length = (end == std::string::npos ? path.size() : end) - start;
            if (length == 2 && path[start] == '.' && path[start + 1] == '.')
                return false;

            if (end == std::string::npos)
                break;

            start = end + 1;
        }

        return true;
    }
}

void CaioService::ReloadFromConfig()
{
    std::lock_guard<std::mutex> lock(_lock);

    // `CAIO.Enable` decides whether this realm serves CAIO at all, and it is read first so every
    // other key below is a setting for a module that may be off. A client addon is what registers
    // the slash command it serves, so a realm that serves no addon exposes no CAIO feature either,
    // even if a dependent module is still loaded.
    _config.Enable = sConfigMgr->GetOption<bool>("CAIO.Enable", true);

    _config.Prefix = sConfigMgr->GetOption<std::string>("CAIO.Prefix", "CAIO");
    if (_config.Prefix.empty() || _config.Prefix.size() > 15)
    {
        LOG_ERROR("module", "CAIO.Prefix must be 1 to 15 characters; using default 'CAIO'");
        _config.Prefix = "CAIO";
    }

    _config.ClientScriptPath = sConfigMgr->GetOption<std::string>("CAIO.ClientScriptPath", "caio_client_scripts");
    _config.MaxParts = ReadBoundedOption("CAIO.MaxParts", 4, MIN_MESSAGE_PARTS, MAX_MESSAGE_PARTS);
    _config.InitTimeoutMs = ReadBoundedOption("CAIO.InitTimeoutMs", 5000, 1, std::numeric_limits<uint32>::max());
    _config.BufferTimeoutMs = ReadBoundedOption("CAIO.BufferTimeoutMs", 30000, 1, std::numeric_limits<uint32>::max());
    _config.ErrorTimeoutMs = ReadBoundedOption("CAIO.ErrorTimeoutMs", 5000, 1, std::numeric_limits<uint32>::max());
    _config.MaxCacheSize = ReadBoundedOption("CAIO.MaxCacheSize", 1000, 1, std::numeric_limits<uint32>::max());
    _config.Obfuscate = sConfigMgr->GetOption<bool>("CAIO.Obfuscate", false);

    if (sConfigMgr->GetOption<bool>("CAIO.Compress", false))
        LOG_ERROR("module", "CAIO.Compress = 1 is not supported: CAIO messages cannot carry NUL bytes; leaving addon content uncompressed");

    if (!_config.Enable)
        LOG_INFO("module", "CAIO.Enable = 0: this realm serves no addon, runs no handler and accepts no client message.");
}

// Registration and addon loading stay available while the module is off. The enabled checks on
// the send/receive paths gate serving, handler execution and messages, so a reload that turns the
// module back on needs no re-registration.
bool CaioService::IsEnabled()
{
    std::lock_guard<std::mutex> lock(_lock);
    return _config.Enable;
}

void CaioService::OnPlayerUpdate(Player* player, uint32 diff)
{
    std::lock_guard<std::mutex> lock(_lock);

    if (!_config.Enable)
        return;

    CaioPlayerState& state = _playerStates[player->GetGUID().GetCounter()];

    if (state.InitCooldownLeftMs > diff)
        state.InitCooldownLeftMs -= diff;
    else
        state.InitCooldownLeftMs = 0;

    if (state.ErrorCooldownLeftMs > diff)
        state.ErrorCooldownLeftMs -= diff;
    else
        state.ErrorCooldownLeftMs = 0;

    for (auto it = state.MessageBuffers.begin(); it != state.MessageBuffers.end();)
    {
        LongMessageBuffer& buffer = it->second;
        buffer.Timer += diff;

        if (buffer.Timer >= _config.BufferTimeoutMs)
        {
            state.BufferedBytes -= BufferByteCount(buffer);
            it = state.MessageBuffers.erase(it);
        }
        else
            ++it;
    }
}

void CaioService::OnLogout(Player* player)
{
    std::lock_guard<std::mutex> lock(_lock);
    _playerStates.erase(player->GetGUID().GetCounter());
}

bool CaioService::HandleAddonMessage(Player* sender, uint32 type, std::string& msg, Player* receiver)
{
    if (!sender)
        return false;

    if (type != CHAT_MSG_WHISPER || !receiver || sender != receiver)
        return false;

    std::string fullPayload;
    {
        std::lock_guard<std::mutex> lock(_lock);
        std::size_t delimiter = msg.find('\t');
        if (delimiter == std::string::npos)
            return false;

        std::string expectedPrefix = "C" + _config.Prefix;
        if (msg.substr(0, delimiter) != expectedPrefix)
            return false;

        // Swallowed while the module is off: only CAIO's own messages are suppressed, so a client
        // that keeps retrying its Init does not reach the chat path, while other addons' whisper
        // traffic still passes through.
        if (!_config.Enable)
            return true;

        std::size_t metadataStart = delimiter + 1;
        if (msg.size() < metadataStart + 2)
            return true;

        uint16 messageId = Decode2(msg[metadataStart], msg[metadataStart + 1]);
        if (messageId == 0)
        {
            fullPayload = msg.substr(metadataStart + 2);
        }
        else
        {
            if (msg.size() < metadataStart + 6)
                return true;

            uint16 parts = Decode2(msg[metadataStart + 2], msg[metadataStart + 3]);
            uint16 partId = Decode2(msg[metadataStart + 4], msg[metadataStart + 5]);
            if (parts < 2 || parts > _config.MaxParts || partId < 1 || partId > parts)
                return true;

            CaioPlayerState& state = _playerStates[sender->GetGUID().GetCounter()];
            auto bufferItr = state.MessageBuffers.find(messageId);
            if (bufferItr == state.MessageBuffers.end())
            {
                if (state.MessageBuffers.size() >= MAX_PLAYER_MESSAGE_BUFFERS)
                    return true;

                bufferItr = state.MessageBuffers.emplace(messageId, LongMessageBuffer()).first;
            }

            LongMessageBuffer& buffer = bufferItr->second;
            if (buffer.Parts != 0 && buffer.Parts != parts)
            {
                state.BufferedBytes -= BufferByteCount(buffer);
                buffer = LongMessageBuffer();
            }

            std::string partPayload = msg.substr(metadataStart + 6);
            auto const oldPart = buffer.Data.find(partId);
            std::size_t const oldBytes = oldPart != buffer.Data.end() ? oldPart->second.size() : 0;
            std::size_t const newBytes = state.BufferedBytes - oldBytes + partPayload.size();
            if (newBytes > MAX_PLAYER_BUFFERED_BYTES)
            {
                if (buffer.Data.empty())
                    state.MessageBuffers.erase(bufferItr);

                return true;
            }

            buffer.Data[partId] = std::move(partPayload);
            buffer.Parts = parts;
            buffer.Timer = 0;
            state.BufferedBytes = newBytes;

            if (buffer.Data.size() < buffer.Parts)
                return true;

            for (uint32 index = 1; index <= buffer.Parts; ++index)
            {
                auto const part = buffer.Data.find(index);
                if (part == buffer.Data.end())
                    return true;

                fullPayload += part->second;
            }

            state.BufferedBytes -= BufferByteCount(buffer);
            state.MessageBuffers.erase(messageId);
        }
    }

    HandleClientPayload(sender, fullPayload);
    return true;
}

bool CaioService::RegisterHandler(std::string const& scriptKey, std::string const& handlerKey, CaioHandler handler)
{
    if (scriptKey.empty() || handlerKey.empty() || !handler)
        return false;

    std::lock_guard<std::mutex> lock(_lock);
    auto& handlers = _handlers[scriptKey];
    if (handlers.find(handlerKey) != handlers.end())
        return false;

    handlers.emplace(handlerKey, std::move(handler));
    return true;
}

bool CaioService::RegisterHandlerIfMissing(std::string const& scriptKey, std::string const& handlerKey, CaioHandler handler)
{
    if (scriptKey.empty() || handlerKey.empty() || !handler)
        return false;

    std::lock_guard<std::mutex> lock(_lock);
    auto& handlers = _handlers[scriptKey];
    if (handlers.find(handlerKey) != handlers.end())
        return true;

    handlers.emplace(handlerKey, std::move(handler));
    return true;
}

bool CaioService::RegisterHandlers(std::initializer_list<CaioHandlerRegistration> registrations)
{
    return std::ranges::all_of(registrations, [this](CaioHandlerRegistration const& registration) {
        return RegisterHandler(registration.ScriptKey, registration.HandlerKey, registration.Handler);
    });
}

bool CaioService::RegisterHandlersIfMissing(std::initializer_list<CaioHandlerRegistration> registrations)
{
    return std::ranges::all_of(registrations, [this](CaioHandlerRegistration const& registration) {
        return RegisterHandlerIfMissing(registration.ScriptKey, registration.HandlerKey, registration.Handler);
    });
}

void CaioService::Send(Player* target, std::string_view scriptKey, std::string_view handlerKey, LuaVal const& a1, LuaVal const& a2, LuaVal const& a3, LuaVal const& a4, LuaVal const& a5, LuaVal const& a6, LuaVal const& a7, LuaVal const& a8)
{
    if (!target || scriptKey.empty() || handlerKey.empty())
        return;

    if (!IsEnabled())
        return;

    LuaVal message(TTABLE);
    LuaVal block(TTABLE);
    uint32 nArgs = 1;
    block[LuaVal(1)] = LuaVal(0);
    block[LuaVal(2)] = LuaVal::string(std::string(scriptKey));
    block[LuaVal(3)] = LuaVal::string(std::string(handlerKey));

    if (!a1.isnil())
    {
        block.insert(a1);
        ++nArgs;
    }

    if (!a2.isnil())
    {
        block.insert(a2);
        ++nArgs;
    }

    if (!a3.isnil())
    {
        block.insert(a3);
        ++nArgs;
    }

    if (!a4.isnil())
    {
        block.insert(a4);
        ++nArgs;
    }

    if (!a5.isnil())
    {
        block.insert(a5);
        ++nArgs;
    }

    if (!a6.isnil())
    {
        block.insert(a6);
        ++nArgs;
    }

    if (!a7.isnil())
    {
        block.insert(a7);
        ++nArgs;
    }

    if (!a8.isnil())
    {
        block.insert(a8);
        ++nArgs;
    }

    block[LuaVal(1)] = LuaVal(nArgs);
    message[LuaVal(1)] = block;
    SendSimple(target, message.dumps());
}

void CaioService::SendSimple(Player* target, std::string const& payload)
{
    if (!target || payload.empty())
        return;

    std::lock_guard<std::mutex> lock(_lock);
    if (!_config.Enable)
        return;

    CaioPlayerState& state = _playerStates[target->GetGUID().GetCounter()];

    std::string baseHeader = "S" + _config.Prefix + "\t";
    std::size_t const shortLen = payload.size() + _config.Prefix.size() + 4;

    if (shortLen <= 2600)
    {
        std::string message = baseHeader;
        message.push_back(static_cast<char>(1));
        message.push_back(static_cast<char>(1));
        message += payload;
        SendAddonPacket(target, message);
        return;
    }

    uint32 const chunkSize = 2600 - static_cast<uint32>(baseHeader.size()) - 6;
    std::size_t const partCount = (payload.size() + chunkSize - 1) / chunkSize;
    if (partCount < 2 || partCount > MAX_MESSAGE_ID)
    {
        LOG_ERROR("module", "CAIO payload of {} bytes exceeds the {} part limit; message not sent", payload.size(), MAX_MESSAGE_ID);
        return;
    }

    uint16 messageId = state.MessageIdIndex;
    if (state.MessageIdIndex >= MAX_MESSAGE_ID)
        state.MessageIdIndex = 1;
    else
        ++state.MessageIdIndex;

    auto const parts = static_cast<uint16>(partCount);
    std::string messageIdEnc = Encode2(messageId);
    std::string partsEnc = Encode2(parts);

    std::size_t cursor = 0;
    for (uint16 partId = 1; partId <= parts; ++partId)
    {
        std::string message = baseHeader;
        message += messageIdEnc;
        message += partsEnc;
        message += Encode2(partId);
        message += payload.substr(cursor, chunkSize);
        cursor += chunkSize;
        SendAddonPacket(target, message);
    }
}

void CaioService::ForceReload(Player* player)
{
    SendHandle(player, "CAIO", "ForceReload");
}

void CaioService::ForceReset(Player* player)
{
    SendHandle(player, "CAIO", "ForceReset");
}

void CaioService::ForceReloadAll(AccountTypes minSecurity)
{
    sWorldSessionMgr->DoForAllOnlinePlayers([this, minSecurity](Player* player)
    {
        if (player->GetSession()->GetSecurity() >= minSecurity)
            ForceReload(player);
    });
}

void CaioService::ForceResetAll(AccountTypes minSecurity)
{
    sWorldSessionMgr->DoForAllOnlinePlayers([this, minSecurity](Player* player)
    {
        if (player->GetSession()->GetSecurity() >= minSecurity)
            ForceReset(player);
    });
}

bool CaioService::AddAddon(std::string const& addonName, std::string const& addonFile, AccountTypes security)
{
    std::lock_guard<std::mutex> lock(_lock);

    if (addonName.empty())
        return false;

    for (CaioAddon const& addon : _addons)
        if (addon.Name == addonName)
            return false;

    CaioAddon addon;
    addon.Name = addonName;
    addon.File = addonFile;
    addon.Security = security;

    if (!LoadAddonCode(addon))
        return false;

    _addons.push_back(std::move(addon));
    return true;
}

bool CaioService::AddAddonIfMissing(std::string const& addonName, std::string const& addonFile, AccountTypes security)
{
    std::lock_guard<std::mutex> lock(_lock);

    if (addonName.empty())
        return false;

    auto const it = std::find_if(_addons.begin(), _addons.end(), [&addonName](CaioAddon const& addon) { return addon.Name == addonName; });

    if (it != _addons.end())
        return it->File == addonFile && it->Security == security;

    CaioAddon addon;
    addon.Name = addonName;
    addon.File = addonFile;
    addon.Security = security;

    if (!LoadAddonCode(addon))
        return false;

    _addons.push_back(std::move(addon));
    return true;
}

bool CaioService::RemoveAddon(std::string const& addonName)
{
    std::lock_guard<std::mutex> lock(_lock);
    auto const it = std::find_if(_addons.begin(), _addons.end(), [&addonName](CaioAddon const& addon) { return addon.Name == addonName; });

    if (it == _addons.end())
        return false;

    _addons.erase(it);
    return true;
}

bool CaioService::ReloadAddons()
{
    std::lock_guard<std::mutex> lock(_lock);

    std::vector<CaioAddon> reloaded;
    reloaded.reserve(_addons.size());

    for (CaioAddon const& current : _addons)
    {
        CaioAddon copy = current;
        if (!LoadAddonCode(copy))
            return false;

        reloaded.push_back(std::move(copy));
    }

    _addons.swap(reloaded);
    return true;
}

uint16 CaioService::Decode2(char first, char second)
{
    uint16 high = static_cast<uint8>(first);
    uint16 low = static_cast<uint8>(second);
    return static_cast<uint16>((high - 1) * 254 + (low - 1));
}

std::string CaioService::Encode2(uint16 value)
{
    std::string encoded;
    encoded.reserve(2);
    encoded.push_back(static_cast<char>((value / 254) + 1));
    encoded.push_back(static_cast<char>((value % 254) + 1));
    return encoded;
}

void CaioService::SendAddonPacket(Player* target, std::string const& message)
{
    if (!target)
        return;

    WorldSession* session = target->GetSession();
    if (!session)
        return;

    WorldPacket data;
    ChatHandler::BuildChatPacket(data, CHAT_MSG_WHISPER, LANG_ADDON, target->GetGUID(), target->GetGUID(), message, 0);
    session->SendPacket(&data);
}

void CaioService::HandleClientPayload(Player* sender, std::string const& payload)
{
    if (payload.size() > MAX_CLIENT_PAYLOAD_BYTES)
        return;

    LuaVal table = LuaVal::loads(payload);
    if (!table.istable())
        return;

    for (std::size_t i = 1; i <= table.tbl().size(); ++i)
    {
        LuaVal const& block = table.get(LuaVal(static_cast<unsigned int>(i)));
        if (!block.istable())
            continue;

        LuaVal const& scriptKey = block.get(LuaVal(2));
        LuaVal const& handlerKey = block.get(LuaVal(3));
        if (!scriptKey.isstring() || !handlerKey.isstring())
            continue;

        if (scriptKey.str() == "CAIO" && handlerKey.str() == "Init")
            HandleInit(sender, block);
        else if (scriptKey.str() == "CAIO" && handlerKey.str() == "Error")
            HandleError(sender, block);
        else
        {
            CaioHandler handler;
            {
                std::lock_guard<std::mutex> lock(_lock);
                auto const scriptItr = _handlers.find(scriptKey.str());
                if (scriptItr == _handlers.end())
                    continue;

                auto const handlerItr = scriptItr->second.find(handlerKey.str());
                if (handlerItr == scriptItr->second.end())
                    continue;

                handler = handlerItr->second;
            }

            handler(sender, block);
        }
    }
}

void CaioService::HandleInit(Player* sender, LuaVal const& block)
{
    LuaVal const& versionVal = block.get(LuaVal(4));
    LuaVal const& clientDataVal = block.get(LuaVal(5));
    if (!versionVal.isnumber() || !clientDataVal.istable())
        return;

    LuaVal reply(TTABLE);
    {
        std::lock_guard<std::mutex> lock(_lock);
        CaioPlayerState& state = _playerStates[sender->GetGUID().GetCounter()];
        if (state.InitCooldownLeftMs > 0)
            return;

        state.InitCooldownLeftMs = _config.InitTimeoutMs;

        LuaVal initBlock(TTABLE);
        if (versionVal.num() != CAIO_VERSION)
        {
            initBlock[LuaVal(1)] = LuaVal(2);
            initBlock[LuaVal(2)] = LuaVal::string("CAIO");
            initBlock[LuaVal(3)] = LuaVal::string("Init");
            initBlock[LuaVal(4)] = LuaVal(CAIO_VERSION);
            reply[LuaVal(1)] = initBlock;
        }
        else
        {
            LuaVal addonsTable(TTABLE);
            LuaVal cacheTable(TTABLE);
            uint32 total = PrepareClientAddons(sender, clientDataVal, addonsTable, cacheTable);

            initBlock[LuaVal(1)] = LuaVal(5);
            initBlock[LuaVal(2)] = LuaVal::string("CAIO");
            initBlock[LuaVal(3)] = LuaVal::string("Init");
            initBlock[LuaVal(4)] = LuaVal(CAIO_VERSION);
            initBlock[LuaVal(5)] = LuaVal(total);
            initBlock[LuaVal(6)] = addonsTable;
            initBlock[LuaVal(7)] = cacheTable;
            reply[LuaVal(1)] = initBlock;
        }
    }

    SendSimple(sender, reply.dumps());
}

void CaioService::HandleError(Player* sender, LuaVal const& block)
{
    LuaVal const& messageVal = block.get(LuaVal(4));
    if (!messageVal.isstring())
        return;

    {
        std::lock_guard<std::mutex> lock(_lock);
        CaioPlayerState& state = _playerStates[sender->GetGUID().GetCounter()];
        if (state.ErrorCooldownLeftMs > 0)
            return;

        state.ErrorCooldownLeftMs = _config.ErrorTimeoutMs;
    }

    LOG_ERROR("module", "CAIO client error from {}: {}", sender->GetName(), messageVal.str());
}

uint32 CaioService::PrepareClientAddons(Player* player, LuaVal const& clientData, LuaVal& addonsTable, LuaVal& cacheTable)
{
    uint32 pos = 0;
    uint32 cacheItems = 0;

    for (CaioAddon const& addon : _addons)
    {
        if (player->GetSession()->GetSecurity() < addon.Security)
            continue;

        ++pos; // overall slot index for this addon (either code or cache)

        LuaVal const& crcVal = clientData.get(LuaVal::string(addon.Name));
        if (crcVal.isnumber() && crcVal.num() == static_cast<double>(addon.Crc) && cacheItems < _config.MaxCacheSize)
        {
            cacheTable[LuaVal(pos)] = LuaVal::string(addon.Name);
            ++cacheItems;
            continue;
        }

        LuaVal addonData(TTABLE);
        addonData[LuaVal::string("name")] = LuaVal::string(addon.Name);
        addonData[LuaVal::string("crc")] = LuaVal::number(addon.Crc);
        addonData[LuaVal::string("code")] = LuaVal::string(addon.Code);
        addonsTable[LuaVal(pos)] = addonData;
    }

    return pos;
}

bool CaioService::LoadAddonCode(CaioAddon& addon) const
{
    if (!IsValidAddonRelativePath(addon.File))
    {
        LOG_ERROR("module", "CAIO rejected addon '{}': file '{}' must be a relative path inside CAIO.ClientScriptPath", addon.Name, addon.File);
        return false;
    }

    auto ensureSeparator = [](std::string& value)
    {
        if (!value.empty() && value.back() != '/' && value.back() != '\\')
            value.push_back('/');
    };

    std::string relativePath = _config.ClientScriptPath;
    ensureSeparator(relativePath);
    relativePath += addon.File;

    std::string content;
    std::ifstream in(relativePath, std::ios::binary);
    if (in)
        content.assign(std::istreambuf_iterator<char>(in), std::istreambuf_iterator<char>());

    if (content.empty())
    {
        LOG_ERROR("module",
            "CAIO failed to load addon '{}' from configured path '{}'. Expected file: {}",
            addon.Name,
            _config.ClientScriptPath,
            relativePath);
        return false;
    }

    boost::crc_32_type crc;
    crc.process_bytes(content.data(), content.size());
    addon.Crc = crc.checksum();

    if (_config.Obfuscate)
        content = lua_minify::minify(content);

    addon.Code = std::string("U") + content;
    return true;
}

void CaioService::SendHandle(Player* target, std::string_view scriptKey, std::string_view handlerKey)
{
    Send(target, scriptKey, handlerKey);
}

uint32 CaioService::GetBlockArgCount(LuaVal const& block)
{
    if (!block.istable())
        return 0;

    LuaVal const& argCountVal = block.get(LuaVal(1));
    if (!argCountVal.isnumber())
        return 0;

    double rawCount = argCountVal.num();
    if (!std::isfinite(rawCount) || rawCount < 1.0 || rawCount > MAX_BLOCK_ARG_COUNT || std::floor(rawCount) != rawCount)
        return 0;

    uint32 const declaredArgs = static_cast<uint32>(rawCount) - 1;
    uint32 availableArgs = 0;
    for (auto const& entry : block.tbl())
    {
        if (!entry.first.isnumber())
            continue;

        double const key = entry.first.num();
        if (std::floor(key) != key || key < 4.0 || key > static_cast<double>(MAX_BLOCK_ARG_COUNT + 2))
            continue;

        availableArgs = std::max(availableArgs, static_cast<uint32>(key) - 3);
    }

    return std::min(declaredArgs, availableArgs);
}

LuaVal const& CaioService::GetBlockArg(LuaVal const& block, uint32 argIndex)
{
    if (!block.istable() || argIndex < 1)
        return LuaVal::nil;

    uint32 argCount = GetBlockArgCount(block);
    if (argIndex > argCount)
        return LuaVal::nil;

    return block.get(LuaVal(argIndex + 3));
}

CaioService::CaioService()
{
    ReloadFromConfig();
}
