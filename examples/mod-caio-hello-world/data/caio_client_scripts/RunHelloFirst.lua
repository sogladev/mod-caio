local CAIO = CAIO or require('CAIO')

-- All addons are run on client side in the order they are added with
-- CAIO.AddAddon or CAIO.AddAddonCode. If you want to  control the order, you can
-- simply require the file(s) to load first on the server side
if CAIO.IsServer() then -- In CAIO, this is always false
    require('HelloWorld')
end

-- or like this
if CAIO.AddAddon() then -- In CAIO, this is always true
    require('HelloWorld')
    return
end

print('\'Hello Client\' should be above this message, not below')

-- You can also control the order by adding the addons "manually" by using
-- CAIO.AddAddon with the custom path or CAIO.AddAddonCode
