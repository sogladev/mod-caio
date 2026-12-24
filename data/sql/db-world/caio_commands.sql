-- .caio command help. `.caio version` is GM-only (SEC_GAMEMASTER = 2); all
-- other subcommands are administrator-only (SEC_ADMINISTRATOR = 3). All
-- commands are available on the console, matching src/mod_caio_scripts.cpp.

DELETE FROM `command` WHERE `name` IN (
    'caio',
    'caio version',
    'caio send',
    'caio sendall',
    'caio forcereload',
    'caio forcereset',
    'caio forcereloadall',
    'caio forceresetall',
    'caio reload',
    'caio reloadaddons',
    'caio addaddon',
    'caio removeaddon'
);

INSERT INTO `command` (`name`, `security`, `help`) VALUES
('caio', 2, 'Syntax: .caio\nLists the available CAIO commands.'),
('caio version', 2, 'Syntax: .caio version\nPrints the CAIO version.'),
('caio send', 3, 'Syntax: .caio send [$player] $message\nSends a raw CAIO message to the target player''s client.\nDefaults to the selected player, or yourself if none is given.'),
('caio sendall', 3, 'Syntax: .caio sendall $message\nSends a raw CAIO message to the client of every online player.'),
('caio forcereload', 3, 'Syntax: .caio forcereload [$player]\nSends a force reload to the target player''s CAIO client, reloading their UI.\nDefaults to the selected player, or yourself if none is given.'),
('caio forcereset', 3, 'Syntax: .caio forcereset [$player]\nSends a force reset to the target player''s CAIO client, clearing their saved\nvariables and reloading their UI. Defaults to the selected player, or yourself\nif none is given.'),
('caio forcereloadall', 3, 'Syntax: .caio forcereloadall\nSends a force reload to the CAIO client of every online player.'),
('caio forceresetall', 3, 'Syntax: .caio forceresetall\nSends a force reset to the CAIO client of every online player.'),
('caio reload', 3, 'Syntax: .caio reload\nAlias of .caio reloadaddons.'),
('caio reloadaddons', 3, 'Syntax: .caio reloadaddons\nReloads CAIO addon files from the configured client script path, then\nforce-reloads all players.'),
('caio addaddon', 3, 'Syntax: .caio addaddon $name $file\nRegisters the CAIO addon loaded from $file under the name $name, then\nforce-reloads all players. $file is relative to the worldserver working\ndirectory, as configured by CAIO.ClientScriptPath.'),
('caio removeaddon', 3, 'Syntax: .caio removeaddon $name\nRemoves the CAIO addon named $name, then force-reloads all players.');
