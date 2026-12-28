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

#include <boost/crc.hpp>
#include "Chat.h"
#include "Common.h"
#include "Define.h"
#include <functional>
#include <initializer_list>
#include <map>
#include <mutex>
#include "Player.h"
#include "ScriptMgr.h"
#include "smallfolk.h"
#include <string>
#include <string_view>
#include <unordered_map>
#include <vector>
#include "WorldSessionMgr.h"

struct CaioAddon
{
    std::string Name;
    std::string File;
    std::string Code;
    uint32 Crc = 0;
    AccountTypes Security = SEC_PLAYER;
};

struct LongMessageBuffer
{
    uint32 Parts = 0;
    uint32 Timer = 0;
    std::map<uint32, std::string> Data;
};

struct CaioPlayerState
{
    bool Initialized = false;
    uint32 InitCooldownLeftMs = 0;
    uint32 ErrorCooldownLeftMs = 0;
    uint16 MessageIdIndex = 1;
    std::map<uint16, LongMessageBuffer> MessageBuffers;
};

struct CaioConfig
{
    bool Enable = true;
    std::string Prefix = "CAIO";
    std::string ClientScriptPath = "caio_client_scripts";
    uint32 MaxParts = 4;
    uint32 InitTimeoutMs = 5000;
    uint32 BufferTimeoutMs = 30000;
    uint32 ErrorTimeoutMs = 5000;
    uint32 MaxCacheSize = 1000;
    bool Obfuscate = false;
    bool Compress = false;
};

using namespace Acore::ChatCommands;

using CaioHandler = std::function<void(Player*, LuaVal const&)>;

struct CaioHandlerRegistration
{
    std::string ScriptKey;
    std::string HandlerKey;
    CaioHandler Handler;
};

constexpr double CAIO_VERSION = 1.74;
constexpr uint16 MAX_MESSAGE_ID = 64769;

class CaioService
{
public:
    static CaioService& Instance()
    {
        static CaioService service;
        return service;
    }

    void ReloadFromConfig();
    bool IsEnabled();
    void OnPlayerUpdate(Player* player, uint32 diff);
    void OnLogout(Player* player);
    bool HandleAddonMessage(Player* sender, uint32 type, std::string& msg, Player* receiver);
    bool RegisterHandler(std::string const& scriptKey, std::string const& handlerKey, CaioHandler handler);
    bool RegisterHandlerIfMissing(std::string const& scriptKey, std::string const& handlerKey, CaioHandler handler);
    bool RegisterHandlers(std::initializer_list<CaioHandlerRegistration> registrations);
    bool RegisterHandlersIfMissing(std::initializer_list<CaioHandlerRegistration> registrations);
    void SendSimple(Player* target, std::string const& payload);
    // Up to eight arguments after the handler key: mod-voice-chat's session reply carries seven
    // (token, host, port, frameMs, sampleRate, tokenSeconds, session key) and every other caller
    // keeps the defaults.
    void Send(Player* target, std::string_view scriptKey, std::string_view handlerKey, LuaVal const& a1 = LuaVal::nil,
        LuaVal const& a2 = LuaVal::nil, LuaVal const& a3 = LuaVal::nil, LuaVal const& a4 = LuaVal::nil, LuaVal const& a5 = LuaVal::nil,
        LuaVal const& a6 = LuaVal::nil, LuaVal const& a7 = LuaVal::nil, LuaVal const& a8 = LuaVal::nil);
    void ForceReload(Player* player);
    void ForceReset(Player* player);
    void ForceReloadAll(AccountTypes minSecurity);
    void ForceResetAll(AccountTypes minSecurity);
    bool AddAddon(std::string const& addonName, std::string const& addonFile, AccountTypes security);
    bool AddAddonIfMissing(std::string const& addonName, std::string const& addonFile, AccountTypes security);
    bool RemoveAddon(std::string const& addonName);
    bool ReloadAddons();

private:
    static uint16 Decode2(char first, char second);
    static std::string Encode2(uint16 value);
    static void SendAddonPacket(Player* target, std::string const& message);

    void HandleClientPayload(Player* sender, std::string const& payload);
    void HandleInit(Player* sender, LuaVal const& block);
    void HandleError(Player* sender, LuaVal const& block);
    uint32 PrepareClientAddons(Player* player, LuaVal const& clientData, LuaVal& addonsTable, LuaVal& cacheTable);
    bool LoadAddonCode(CaioAddon& addon) const;
    void SendHandle(Player* target, std::string_view scriptKey, std::string_view handlerKey);

public:
    static uint32 GetBlockArgCount(LuaVal const& block);
    static LuaVal const& GetBlockArg(LuaVal const& block, uint32 argIndex);

    CaioService();

    std::mutex _lock;
    CaioConfig _config;
    std::vector<CaioAddon> _addons;
    std::unordered_map<std::string, std::unordered_map<std::string, CaioHandler>> _handlers;
    std::unordered_map<ObjectGuid::LowType, CaioPlayerState> _playerStates;
};

#define sCaioService CaioService::Instance()
