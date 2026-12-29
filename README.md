# mod-caio

CAIO is a server-client communication system, based on [Rochet2's AIO](https://github.com/Rochet2/AIO), that enables Lua client addons to communicate with C++ handlers in AzerothCore. CAIO enables sending Lua addons and data from server to client and vice versa, while providing C++ handler bindings for server-side logic.

## About
CAIO keeps the same client-side behavior as AIO: client-side addons and scripts send and receive messages, addons are cached on the client, and full addon code is executed on the client.

Server-side processing is C++ only: CAIO routes messages to C++ handlers implemented in AzerothCore modules. CAIO does not provide Eluna-style or other server-side Lua hooks - server handlers must be implemented in C++.

This may be able to run alongside AIO (with [mod-ale](https://github.com/azerothcore/mod-ale)). `mod-caio` does not aim to be compatible with existing AIO installs.


## Installation
- Make sure you are running an AzerothCore 3.3.5a server.
- Copy the `CAIO_Client` folder to your WoW installation's `Interface/AddOns/` directory.
- Place `mod-caio` under the core's `modules/` directory and rebuild the core.
- Configure the module in `conf/mod_caio.conf` (see [Configuration](#configuration)) and prepare any client scripts under `CAIO.ClientScriptPath` (see [Preparing client scripts](#preparing-client-scripts-optional)).
- Server-side handlers must be implemented in C++ (see [Server-side C++ API](#server-side-c-api) and `examples/mod-caio-hello-world/`).
- See configuration settings in `CAIO.lua` (client only). Adjust `CAIO_ENABLE_PCALL` and `CAIO_ENABLE_DEBUG_MSGS` while developing to aid debugging.

## Configuration

The module reads its settings from `conf/mod_caio.conf`:

| Key | Default | Meaning |
| --- | --- | --- |
| `CAIO.Enable` | `1` | Module switch for the whole realm. At `0`, no addon is served, no handler runs and no message is sent. |
| `CAIO.Prefix` | `"CAIO"` | Addon chat-message prefix used on the wire (1-15 characters). |
| `CAIO.ClientScriptPath` | `"caio_client_scripts"` | Directory the server loads addon files from, relative to the worldserver working directory. |
| `CAIO.MaxParts` | `4` | Maximum parts accepted for one split client message (2-64). |
| `CAIO.InitTimeoutMs` | `5000` | Cooldown between client init handshakes. |
| `CAIO.BufferTimeoutMs` | `30000` | Time before an incomplete split message is dropped. |
| `CAIO.ErrorTimeoutMs` | `5000` | Cooldown between client error reports. |
| `CAIO.MaxCacheSize` | `1000` | Maximum number of addons a client keeps in its local cache. |
| `CAIO.Obfuscate` | `0` | Minify addon Lua with the bundled minifier before sending it. |
| `CAIO.Compress` | `0` | Unsupported; setting `1` logs an error and addon content is sent uncompressed. |

## Commands
Client-side: use `/CAIO help`. Server-side: use `.caio help` (`.caio version` is GM-only; all other subcommands are administrator-only).

| Command | Security | Description |
|---|---|---|
| `.caio version` | GM | Print the CAIO version. |
| `.caio send [$player] $message` | Admin | Send a raw CAIO message to a player's client (selected player, or self). |
| `.caio sendall $message` | Admin | Send a raw CAIO message to every online player's client. |
| `.caio forcereload [$player]` | Admin | Force-reload a player's CAIO UI (selected player, or self). |
| `.caio forcereset [$player]` | Admin | Force-reset a player's CAIO saved variables and reload (selected player, or self). |
| `.caio forcereloadall` | Admin | Force-reload every online player's CAIO UI. |
| `.caio forceresetall` | Admin | Force-reset every online player's CAIO saved variables. |
| `.caio reloadaddons` / `.caio reload` | Admin | Reload addon files from `CAIO.ClientScriptPath`, then force-reload all players. |
| `.caio addaddon $name $file` | Admin | Register a CAIO addon from `$file` (path relative to the worldserver working dir). |
| `.caio removeaddon $name` | Admin | Remove a registered CAIO addon. |

## Safety
CAIO keeps CAIO's safety principles: messaging limits, pcall-protected handlers, and safe deserialization. When using C++ handlers, ensure server code properly validates incoming data.

- you can limit the cache sizes, delays and other in CAIO.lua
- data received from client is only deserialized - no compressions etc.
- serialization library is not using loadstring to make deserialization safe
- when receiving messages the code is run in pcall to prevent all user sent data creating errors.
- the code is only as safe as you make it. In your own codes make sure all data the client sends to server and you use is the type you expect it to be and is in the range you expect it to be in. (example: math.huge is a number type, but not a real number)
- make sure your code has asserts in place and is fast. There is a tweakable timeout in `mod_caio.conf` just to be sure that the server will not hang if you happen to write bad or abusable code or if a bad user finds a way to hang the system
- Do check the CAIO settings and tweak them to your needs for both client and server respectively. This is important to fend off bad users and make things work better with your setup.

## Handlers
CAIO routes incoming messages to C++ handlers registered by AzerothCore modules. Client-side Lua handler registration remains supported. CAIO does not support registering server-side handlers using Lua - implement server handlers in C++.

A client addon sends a message with `CAIO.Msg():Add('SCRIPT', 'Handler', ...):Send()` and registers handlers for messages coming from the server with `CAIO.AddHandlers('SCRIPT', { Handler = function(player, ...) ... end })`. On the server, a handler is a `std::function<void(Player*, LuaVal const&)>` callback that reads the block arguments with `sCaioService.GetBlockArg(block, index)` and replies or pushes with `sCaioService.Send(...)`.

```cpp
#include "mod_caio.h"

void HandlePing(Player* player, LuaVal const& block)
{
    LuaVal const& text = sCaioService.GetBlockArg(block, 1);
    if (!text.isstring())
        return;

    sCaioService.Send(player, "EXAMPLE", "Pong", LuaVal::string(text.str()));
}

// OnAfterConfigLoad:
sCaioService.RegisterHandlersIfMissing({
    { "EXAMPLE", "Ping", HandlePing },
});
```

### Behavior
- `CAIO.Enable` (default `1`) is the module's switch for a whole realm. Off means no addon is served or sent, no handler runs, and no message is sent or answered, so a client keeps no CAIO feature: an addon is what registers the slash command it serves. Modules may still register handlers and addons at startup; those registrations are kept for when the module is enabled. The `.caio` commands stay and report that the module is off.
- Modules keep their client Lua under `data/caio_client_scripts/`; CAIO expects the prepared files under the server `CAIO.ClientScriptPath` (default: `caio_client_scripts` in your server working directory, typically `env/dist/bin/caio_client_scripts`).
- At runtime the server reads addon files from that path and sends them to clients during the CAIO init handshake.

### Preparing client scripts (optional)
This step is entirely optional. The helper script applies [LuaSrcDiet](https://luarocks.org/modules/jirutka/luasrcdiet), which compresses Lua source code by removing unnecessary characters. Unlike the original [AIO](https://github.com/sogladev/AIO/tree/master) Lua server-side (which runs [Dep_LuaSrcDiet](https://github.com/sogladev/AIO/tree/master/AIO_Server/Dep_LuaSrcDiet/README) at runtime), CAIO does this ahead of time before deployment.

- Script: `modules/mod-caio/tools/run_luasrcdiet.sh` (not executable, so run it with `bash`)
- Example: copy/minify a module's client scripts into the server install layout:

```bash
bash modules/mod-caio/tools/run_luasrcdiet.sh \
    --bin /usr/bin/luasrcdiet \
    --outdir env/dist/bin/caio_client_scripts \
    modules/*/data/caio_client_scripts
```

`--outdir` is not optional: the script's own default is the cwd-relative
`env/dist/bin/caio_client_scripts`, so without it the files land next to wherever you
happened to run the command, and the worldserver keeps reading its own copy.

Place the prepared files under your server runtime `CAIO.ClientScriptPath` (default `env/dist/bin/caio_client_scripts`) so the server can load and send them to clients. If you run `worldserver` from a different working directory, update `CAIO.ClientScriptPath` in `conf/mod_caio.conf` to the correct path.

## Server-side C++ API

Include `mod_caio.h` and drive the service from a module's `OnAfterConfigLoad` hook:

- `sCaioService.RegisterHandlersIfMissing({ {"SCRIPT_KEY", "HandlerKey", Handler} })` registers an inbound handler. Registering an existing key is a no-op with `IfMissing`; plain `RegisterHandlers` refuses the duplicate and returns `false`.
- `sCaioService.AddAddonIfMissing("AddonName", "AddonFile.lua", SEC_PLAYER)` registers a client addon file loaded from `CAIO.ClientScriptPath`.
- `sCaioService.Send(player, "SCRIPT_KEY", "HandlerKey", LuaVal::string("..."), ...)` sends up to eight arguments to one player. There is no broadcast helper: iterate `sWorldSessionMgr->GetAllSessions()` and call `Send` for each online player.
- A handler has the signature `void Handler(Player* player, LuaVal const& block)`. Read arguments by 1-based index with `sCaioService.GetBlockArg(block, index)` and validate their types and ranges before using them.

`examples/mod-caio-hello-world/` is a complete module showing a client addon, a server handler, and a server-to-client `Send`.

## Using with mod-n8n-bridge

`mod-caio` pairs with [mod-n8n-bridge](https://github.com/sogladev/mod-n8n-bridge): an n8n workflow pushes an inbound `event` frame to the worldserver, a small glue module handles it with `sN8NBridge.RegisterHandler(...)`, and `sCaioService.Send(...)` forwards it to a CAIO client addon. The [live notice walkthrough](https://sogladev.github.io/articles/azerothcore-n8n-caio) includes the complete glue module, client script and importable workflow.

## API
The block below documents the client-side Lua API inherited from AIO. Server-side Lua functions from AIO are not available in CAIO; implement server logic in C++ instead.

For a complete module example see `examples/mod-caio-hello-world/`; server-side logic must be implemented as C++ handlers in AzerothCore modules.

Note: C++ handlers (registered via `RegisterHandlers` / `RegisterHandlersIfMissing`) — and optionally any addon registration calls such as `AddAddonIfMissing` — should be performed from the `OnAfterConfigLoad` hook (see the example module). Any client-side Lua file referenced by an addon must be present under the directory configured by the `CAIO.ClientScriptPath` option.

There are some client side commands. Use the slash command `/CAIO` ingame to see list of commands

```lua
-- CAIO is compatible with CAIO client code; require as before
local CAIO = CAIO or require("CAIO")

-- Returns true if we are on server side, false if we are on client side
isServer = CAIO.IsServer()

-- Returns CAIO version - note the type is not guaranteed to be a number
version = CAIO.GetVersion()

-- Adds the file at given path to files to send to players if called on server side.
-- The addon code is trimmed according to settings in CAIO.lua.
-- The addon is cached on client side and will be updated only when needed.
-- Returns false on client side and true on server side. By default the
-- path is the current file's path and name is the file's name
-- 'path' is relative to worldserver.exe but an absolute path can also be given.
-- You should call this function only on startup to ensure everyone gets the same
-- addons and no addon is duplicate.
added = CAIO.AddAddon([path, name])
-- The way this is designed to be used is at the top of an addon file so that the
-- file is added and not run if we are on server, and just run if we are on client:
if CAIO.AddAddon() then
    return
end

-- Similar to AddAddon - Adds 'code' to the addons sent to players. The code is trimmed
-- according to settings in CAIO.lua. The addon is cached on client side and will
-- be updated only when needed. 'name' is an unique name for the addon, usually
-- you can use the file name or addon name there. Do note that short names are
-- better since they are sent back and forth to indentify files.
-- The function only exists on server side.
-- You should call this function only on startup to ensure everyone gets the same
-- addons and no addon is duplicate.
CAIO.AddAddonCode(name, code)

-- Triggers the handler function that has the name 'handlername' from the handlertable
-- added with CAIO.AddHandlers(name, handlertable) for the 'name'.
-- Can also trigger a function registered with CAIO.RegisterEvent(name, func)
-- All triggered handlers have parameters handler(player, ...) where varargs are
-- the varargs in CAIO.Handle or msg.Add
-- This function is a shorthand for CAIO.Msg():Add(name, handlername, ...):Send()
-- For efficiency favour creating messages once and sending them rather than creating
-- them over and over with CAIO.Handle().
-- The server side version.
CAIO.Handle(player, name, handlername[, ...])
-- The client side version.
CAIO.Handle(name, handlername[, ...])

-- Adds a table of handler functions for the specified 'name'. When a message like:
-- CAIO.Handle(name, "HandlerName", ...) is received, the handlertable["HandlerName"]
-- will be called with player and varargs as parameters.
-- Returns the passed 'handlertable'.
-- CAIO.AddHandlers uses CAIO.RegisterEvent internally, so same name can not be used on both.
handlertable = CAIO.AddHandlers(name, handlertable)

-- Adds a new callback function that is called if a message with the given
-- name is recieved. All parameters the sender sends in the message will
-- be passed to func when called.
-- Example message: CAIO.Msg():Add(name, ...):Send()
-- CAIO.AddHandlers uses CAIO.RegisterEvent internally, so same name can not be used on both.
CAIO.RegisterEvent(name, func)

-- Adds a new function that is called when the initial message is sent to the player.
-- The function is called before sending and the initial message is passed to it
-- along with the player if available: func(msg[, player])
-- In the function you can modify the passed msg and/or return a new one to be
-- used as initial message. Only on server side.
-- This can be used to send for example initial values (like player stats) for the addons.
-- If dynamic loading is preferred, you can use the messaging API to request the values
-- on demand also.
CAIO.AddOnInit(func)

-- Key is a key for a variable in the global table _G.
-- The variable is stored when the player logs out and will be restored
-- when he logs back in before the addon codes are run.
-- These variables are account bound.
-- Only exists on client side and you should call it only once per key.
-- All saved data is saved to client side.
CAIO.AddSavedVar(key)

-- Key is a key for a variable in the global table _G.
-- The variable is stored when the player logs out and will be restored
-- when he logs back in before the addon codes are run.
-- These variables are character bound.
-- Only exists on client side and you should call it only once per key.
-- All saved data is saved to client side.
CAIO.AddSavedVarChar(key)

-- Makes the addon frame save it's position and restore it on login.
-- If char is true, the position saving is character bound, otherwise account bound.
-- Only exists on client side and you should call it only once per frame.
-- All saved data is saved to client side.
CAIO.SavePosition(frame[, char])

-- CAIO message class:
-- Creates and returns a new CAIO message that you can append stuff to and send to
-- client or server. Example: CAIO.Msg():Add("MyHandlerName", param1, param2):Send(player)
-- These messages handle all client-server communication.
msg = CAIO.Msg()

-- The name is used to identify the handler function on receiving end.
-- A handler function registered with CAIO.RegisterEvent(name, func)
-- will be called on receiving end with the varargs.
function msgmt:Add(name, ...)

-- Appends messages to eachother, returns self
msg = msg:Append(msg2)

-- Sends the message, returns self
-- Server side version - sends to all players passed
msg = msg:Send(player, ...)
-- Client side version - sends to server
msg = msg:Send()

-- Returns true if the message has something in it
hasmsg = msg:HasMsg()

-- Returns the message as a string
msgstr = msg:ToString()

-- Erases the so far built message and returns self
msg = msg:Clear()

-- Assembles the message string from added and appended data. Mainly for internal use.
-- Returns self
msg = msg:Assemble()
```

## Included dependencies
You do not need to get these, they are already included
- Lua serializer: https://github.com/gvx/Smallfolk
- Lua crc32: https://github.com/davidm/lua-digest-crc32lua
- Lua queue with modifications: http://www.lua.org/pil/11.4.html
- Compression for string data: https://github.com/Rochet2/lualzw/tree/zeros
- Obfuscation for addon code: http://luasrcdiet.luaforge.net/
- Sent addons' frame position saving: http://www.wowace.com/addons/libwindow-1-1/

Note: CAIO Client is pinned to AIO upstream commit [cd444d97736168ab91bb1621f4bdc0677f19367a](https://github.com/Rochet2/AIO/commit/cd444d97736168ab91bb1621f4bdc0677f19367a) (AIO v1.74).

## Compatibility notes
- CAIO targets AzerothCore (use with AzerothCore modules). It does not require the Eluna engine or mod-ale on the server.
- Compatibility between mod-ale + AIO/CAIO has not been tested; treat it as experimental if you combine them.

## Prefix and versioning
- Precaution/message prefix: `CAIO` is used to distinguish messages and handlers originating from this project.
- Upstream CAIO version: locked to 1.74 (see commit https://github.com/Rochet2/AIO/commit/cd444d97736168ab91bb1621f4bdc0677f19367a).

## Special thanks
- Kenuvis < [Gate](http://www.ac-web.org/forums/showthread.php?148415-LUA-Gate-Project), [ElunaGate](https://github.com/ElunaLuaEngine/ElunaGate) >
- Laurea/alexeng/Kyromyr < https://github.com/Alexeng, https://github.com/Kyromyr>
- Foereaper < https://github.com/Foereaper >
- SaiF < https://github.com/SaiFi0102 >
- Eluna team < https://github.com/ElunaLuaEngine/Eluna#team >
- Lua contributors < http://www.lua.org/ >
- Rocket2 < https://github.com/Rochet2 >
- MellianStudios < https://github.com/MellianStudios >

## License

GNU General Public License v2 or later, see [LICENSE](LICENSE).
