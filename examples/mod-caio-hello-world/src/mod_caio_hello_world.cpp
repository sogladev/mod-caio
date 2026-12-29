#include "Chat.h"
#include "Log.h"
#include "Player.h"
#include "WorldScript.h"
#include "mod_caio.h"
#include <string>

constexpr char const* ADDON_NAME = "HelloWorld";
constexpr char const* ADDON_FILE = "RunHelloFirst.lua";
constexpr char const* SCRIPT_KEY = "HelloWorld";
constexpr char const* SERVER_HANDLER = "HelloServer";
constexpr char const* CLIENT_HANDLER = "HelloClient";

void HandleHelloServer(Player* player, LuaVal const& block)
{
    std::string message = "Hello Server";
    LuaVal const& messageVal = sCaioService.GetBlockArg(block, 1);
    if (messageVal.isstring())
        message = messageVal.str();

    LOG_INFO("module", "CAIO hello-world received from {}: {}", player->GetName(), message);
    ChatHandler(player->GetSession()).PSendSysMessage("CAIO hello-world received: {}", message);
    sCaioService.Send(player, SCRIPT_KEY, CLIENT_HANDLER, LuaVal::string("Hello Client from server C++ module."));
}

class CaioHelloWorldWorldScript : public WorldScript
{
public:
    CaioHelloWorldWorldScript() : WorldScript("caio_hello_world_worldscript", {WORLDHOOK_ON_AFTER_CONFIG_LOAD}) { }

    void OnAfterConfigLoad(bool /*reload*/) override
    {
        sCaioService.RegisterHandlersIfMissing({
            {SCRIPT_KEY, SERVER_HANDLER, HandleHelloServer},
        });

        sCaioService.AddAddonIfMissing(ADDON_NAME, ADDON_FILE, SEC_PLAYER);
    }
};

void Addmod_caio_hello_worldScripts()
{
    new CaioHelloWorldWorldScript();
}
