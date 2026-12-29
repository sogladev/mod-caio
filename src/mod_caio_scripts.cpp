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

#include "Chat.h"
#include "CommandScript.h"
#include "Log.h"
#include "Player.h"
#include "PlayerScript.h"
#include "SharedDefines.h"
#include "WorldScript.h"
#include "WorldSessionMgr.h"
#include "mod_caio.h"
#include <exception>
#include <string>

using namespace Acore::ChatCommands;

class CaioWorldScript : public WorldScript
{
public:
    CaioWorldScript() : WorldScript("caio_worldscript", {WORLDHOOK_ON_AFTER_CONFIG_LOAD}) { }

    void OnAfterConfigLoad(bool /*reload*/) override
    {
        sCaioService.ReloadFromConfig();
    }
};

class CaioPlayerScript : public PlayerScript
{
public:
    CaioPlayerScript() :
        PlayerScript("caio_playerscript", {
                                              PLAYERHOOK_CAN_PLAYER_USE_PRIVATE_CHAT,
                                              PLAYERHOOK_ON_UPDATE,
                                              PLAYERHOOK_ON_LOGOUT,
                                          })
    { }

    bool OnPlayerCanUseChat(Player* player, uint32 type, uint32 language, std::string& msg, Player* receiver) override
    {
        if (language != LANG_ADDON)
            return true;

        try
        {
            bool handled = sCaioService.HandleAddonMessage(player, type, msg, receiver);
            return !handled;
        }
        catch (std::exception const& e)
        {
            LOG_ERROR("module", "CAIO rejected malformed addon message from {}: {}", player ? player->GetName() : "<unknown>", e.what());
        }
        catch (...)
        {
            LOG_ERROR("module", "CAIO rejected malformed addon message from {}: unknown exception", player ? player->GetName() : "<unknown>");
        }

        return false;
    }

    void OnPlayerUpdate(Player* player, uint32 diff) override
    {
        try
        {
            sCaioService.OnPlayerUpdate(player, diff);
        }
        catch (std::exception const& e)
        {
            LOG_ERROR("module", "CAIO update failed for {}: {}", player ? player->GetName() : "<unknown>", e.what());
        }
        catch (...)
        {
            LOG_ERROR("module", "CAIO update failed for {}: unknown exception", player ? player->GetName() : "<unknown>");
        }
    }

    void OnPlayerLogout(Player* player) override
    {
        try
        {
            sCaioService.OnLogout(player);
        }
        catch (std::exception const& e)
        {
            LOG_ERROR("module", "CAIO logout failed for {}: {}", player ? player->GetName() : "<unknown>", e.what());
        }
        catch (...)
        {
            LOG_ERROR("module", "CAIO logout failed for {}: unknown exception", player ? player->GetName() : "<unknown>");
        }
    }
};

class CaioCommandScript : public CommandScript
{
public:
    CaioCommandScript() : CommandScript("caio_commandscript") { }

    [[nodiscard]] ChatCommandTable GetCommands() const override
    {
        static ChatCommandTable caioCommandTable = {
            {"version",        HandleVersion,        SEC_GAMEMASTER,    Console::Yes},
            {"send",           HandleSend,           SEC_ADMINISTRATOR, Console::Yes},
            {"sendall",        HandleSendAll,        SEC_ADMINISTRATOR, Console::Yes},
            {"forcereload",    HandleForceReload,    SEC_ADMINISTRATOR, Console::Yes},
            {"forcereset",     HandleForceReset,     SEC_ADMINISTRATOR, Console::Yes},
            {"forcereloadall", HandleForceReloadAll, SEC_ADMINISTRATOR, Console::Yes},
            {"forceresetall",  HandleForceResetAll,  SEC_ADMINISTRATOR, Console::Yes},
            {"reload",         HandleReloadAddons,   SEC_ADMINISTRATOR, Console::Yes},
            {"reloadaddons",   HandleReloadAddons,   SEC_ADMINISTRATOR, Console::Yes},
            {"addaddon",       HandleAddAddon,       SEC_ADMINISTRATOR, Console::Yes},
            {"removeaddon",    HandleRemoveAddon,    SEC_ADMINISTRATOR, Console::Yes},
        };

        static ChatCommandTable commandTable = {
            {"caio", caioCommandTable}
        };

        return commandTable;
    }

    // `CAIO.Enable = 0` leaves the commands registered, because a GM on that realm still wants to
    // ask why nothing arrives, and turns each one into a report instead of a send it cannot do.
    static bool RefuseIfDisabled(ChatHandler* handler)
    {
        if (sCaioService.IsEnabled())
            return false;

        handler->SendSysMessage("CAIO is off on this realm (CAIO.Enable = 0): no message is sent and no addon is served.");
        return true;
    }

    static bool HandleVersion(ChatHandler* handler)
    {
        handler->PSendSysMessage("CAIO version {:.2f}", CAIO_VERSION);
        return true;
    }

    static bool HandleSend(ChatHandler* handler, Optional<PlayerIdentifier> player, Tail message)
    {
        if (RefuseIfDisabled(handler))
            return true;

        if (!player)
            player = PlayerIdentifier::FromTargetOrSelf(handler);

        if (!player || !player->IsConnected())
            return false;

        std::string payload = std::string(message);
        if (payload.empty())
            return false;

        sCaioService.SendSimple(player->GetConnectedPlayer(), payload);
        handler->PSendSysMessage("CAIO message sent to {}.", player->GetName());
        return true;
    }

    static bool HandleSendAll(ChatHandler* handler, Tail message)
    {
        if (RefuseIfDisabled(handler))
            return true;

        std::string payload = std::string(message);
        if (payload.empty())
            return false;

        sWorldSessionMgr->DoForAllOnlinePlayers([&payload](Player* player) { sCaioService.SendSimple(player, payload); });

        handler->SendSysMessage("CAIO message sent to all online players.");
        return true;
    }

    static bool HandleForceReload(ChatHandler* handler, Optional<PlayerIdentifier> player)
    {
        if (RefuseIfDisabled(handler))
            return true;

        if (!player)
            player = PlayerIdentifier::FromTargetOrSelf(handler);

        if (!player || !player->IsConnected())
            return false;

        sCaioService.ForceReload(player->GetConnectedPlayer());
        handler->PSendSysMessage("CAIO force reload sent to {}.", player->GetName());
        return true;
    }

    static bool HandleForceReset(ChatHandler* handler, Optional<PlayerIdentifier> player)
    {
        if (RefuseIfDisabled(handler))
            return true;

        if (!player)
            player = PlayerIdentifier::FromTargetOrSelf(handler);

        if (!player || !player->IsConnected())
            return false;

        sCaioService.ForceReset(player->GetConnectedPlayer());
        handler->PSendSysMessage("CAIO force reset sent to {}.", player->GetName());
        return true;
    }

    static bool HandleForceReloadAll(ChatHandler* handler)
    {
        if (RefuseIfDisabled(handler))
            return true;

        sCaioService.ForceReloadAll(SEC_PLAYER);
        handler->SendSysMessage("CAIO force reload sent to all players.");
        return true;
    }

    static bool HandleForceResetAll(ChatHandler* handler)
    {
        if (RefuseIfDisabled(handler))
            return true;

        sCaioService.ForceResetAll(SEC_PLAYER);
        handler->SendSysMessage("CAIO force reset sent to all players.");
        return true;
    }

    static bool HandleReloadAddons(ChatHandler* handler)
    {
        if (RefuseIfDisabled(handler))
            return true;

        if (!sCaioService.ReloadAddons())
        {
            handler->SendSysMessage("CAIO addon reload failed.");
            return true;
        }

        sCaioService.ForceReloadAll(SEC_PLAYER);
        handler->SendSysMessage("CAIO addons reloaded.");
        return true;
    }

    static bool HandleAddAddon(ChatHandler* handler, std::string const& addonName, std::string const& addonFile)
    {
        if (RefuseIfDisabled(handler))
            return true;

        if (addonName.empty() || addonFile.empty())
            return false;

        if (!sCaioService.AddAddon(addonName, addonFile, SEC_PLAYER))
        {
            handler->PSendSysMessage("Unable to add CAIO addon '{}'.", addonName);
            return true;
        }

        sCaioService.ForceReloadAll(SEC_PLAYER);
        handler->PSendSysMessage("CAIO addon '{}' added.", addonName);
        return true;
    }

    static bool HandleRemoveAddon(ChatHandler* handler, std::string const& addonName)
    {
        if (RefuseIfDisabled(handler))
            return true;

        if (addonName.empty())
            return false;

        if (!sCaioService.RemoveAddon(addonName))
        {
            handler->PSendSysMessage("Unable to remove CAIO addon '{}'.", addonName);
            return true;
        }

        sCaioService.ForceReloadAll(SEC_PLAYER);
        handler->PSendSysMessage("CAIO addon '{}' removed.", addonName);
        return true;
    }
};

void mod_caio_scripts()
{
    new CaioPlayerScript();
    new CaioWorldScript();
    new CaioCommandScript();
}
