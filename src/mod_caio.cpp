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

#include <algorithm>
#include <cmath>
#include <fstream>
#include <limits>
#include "lualzw.h"
#include "lua_minify.h"
#include "mod_caio.h"

void CaioService::ReloadFromConfig()
{
    std::lock_guard<std::mutex> lock(_lock);

    // `CAIO.Enable` decides whether this realm serves CAIO at all, and it is read first so every
    // other key below is a setting for a module that may be off. A client addon is what registers
    // the slash command it serves, so a realm that serves no addon exposes no CAIO feature either,
    // even if a dependent module is still loaded.
    _config.Enable = sConfigMgr->GetOption<bool>("CAIO.Enable", true);

    _config.Prefix = sConfigMgr->GetOption<std::string>("CAIO.Prefix", "CAIO");
    if (_config.Prefix.size() > 15)
        _config.Prefix = _config.Prefix.substr(0, 15);

    _config.ClientScriptPath = sConfigMgr->GetOption<std::string>("CAIO.ClientScriptPath", "caio_client_scripts");
    _config.MaxParts = std::max<uint32>(2, sConfigMgr->GetOption<uint32>("CAIO.MaxParts", 4));
    _config.InitTimeoutMs = sConfigMgr->GetOption<uint32>("CAIO.InitTimeoutMs", 5000);
    _config.BufferTimeoutMs = sConfigMgr->GetOption<uint32>("CAIO.BufferTimeoutMs", 30000);
    _config.ErrorTimeoutMs = sConfigMgr->GetOption<uint32>("CAIO.ErrorTimeoutMs", 5000);
    _config.MaxCacheSize = std::max<uint32>(1, sConfigMgr->GetOption<uint32>("CAIO.MaxCacheSize", 1000));
    _config.Obfuscate = sConfigMgr->GetOption<bool>("CAIO.Obfuscate", false);
    _config.Compress = sConfigMgr->GetOption<bool>("CAIO.Compress", false);

    if (!_config.Enable)
        LOG_INFO("module", "CAIO.Enable = 0: this realm serves no addon, runs no handler and accepts no client message.");
}

// Every entry point below is a boundary rather than a registry clear, so a reload that turns the
// module off takes effect at once and a reload that turns it back on needs no re-registration:
// modules register their handlers once, while the scripts are registered.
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
            it = state.MessageBuffers.erase(it);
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
        // Swallowed while the module is off: the prefix is still CAIO's, and a client that keeps
        // retrying its Init would otherwise have every attempt reach the chat path as a whisper
        // no client shows.
        if (!_config.Enable)
            return true;

        std::size_t delimiter = msg.find('\t');
        if (delimiter == std::string::npos)
            return false;

        std::string expectedPrefix = "C" + _config.Prefix;
        if (msg.substr(0, delimiter) != expectedPrefix)
            return false;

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
            LongMessageBuffer& buffer = state.MessageBuffers[messageId];

            if (buffer.Parts != 0 && buffer.Parts != parts)
                buffer = LongMessageBuffer();

            buffer.Parts = parts;
            buffer.Timer = 0;
            buffer.Data[partId] = msg.substr(metadataStart + 6);

            if (buffer.Data.size() < buffer.Parts)
                return true;

            for (uint32 index = 1; index <= buffer.Parts; ++index)
            {
                auto const part = buffer.Data.find(index);
                if (part == buffer.Data.end())
                    return true;

                fullPayload += part->second;
            }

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
    if (!_config.Enable)
        return false;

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
    if (!_config.Enable)
        return false;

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
    auto shortLen = static_cast<uint32>(payload.size() + _config.Prefix.size() + 4);

    if (shortLen <= 2600)
    {
        std::string message = baseHeader;
        message.push_back(static_cast<char>(1));
        message.push_back(static_cast<char>(1));
        message += payload;
        SendAddonPacket(target, message);
        return;
    }

    uint16 messageId = state.MessageIdIndex;
    if (state.MessageIdIndex >= MAX_MESSAGE_ID)
        state.MessageIdIndex = 1;
    else
        ++state.MessageIdIndex;

    uint32 const chunkSize = 2600 - static_cast<uint32>(baseHeader.size()) - 6;
    auto parts = static_cast<uint16>((payload.size() + chunkSize - 1) / chunkSize);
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
    if (!_config.Enable)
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
    if (!_config.Enable)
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
    if (!_config.Enable)
        return false;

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
    WorldPacket data(SMSG_MESSAGECHAT, static_cast<uint32>(message.size() + 30));
    data << uint8(CHAT_MSG_WHISPER);
    data << int32(LANG_ADDON);
    data << target->GetGUID();
    data << uint32(0);
    data << target->GetGUID();
    data << uint32(message.size() + 1);
    data << message;
    data << uint8(0);
    target->GetSession()->SendPacket(&data);
}

void CaioService::HandleClientPayload(Player* sender, std::string const& payload)
{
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
            state.Initialized = true;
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

    if (_config.Compress)
        addon.Code = std::string("C") + lualzw::compress(content);
    else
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
    if (!std::isfinite(rawCount) || rawCount < 1.0 || rawCount > std::numeric_limits<uint32>::max())
        return 0;

    auto packedCount = static_cast<uint32>(rawCount);
    if (packedCount < 1)
        return 0;

    return packedCount - 1;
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
