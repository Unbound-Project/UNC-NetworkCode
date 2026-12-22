-- UNC LUI integration example. Insert in browser.lua above S.GetButtonData.
-- Keep one instance per Lua VM. Bind only materials confirmed present by the loader.
local uncIcons = {}
do
    local host = {pc="pc",switch="nx",nx2="nx",android="apk",apk="apk",wiiu="wiiu",
        ps3="ps3",xbox="xbox",x360="xbox",ios="ios",vita="vita",mac="macos",
        macos="macos",lin="linux",linux="linux",lhh="linux_handheld"}
    local player = {PC="pc",NX="nx",NX2="nx",APK="apk",WIIU="wiiu",["WII-U"]="wiiu",
        XBOX="xbox",X360="xbox",PS3="ps3",IOS="ios",VITA="vita"}
    local aspect = {ps3=91/74,xbox=1,wiiu=78/60,apk=68/78,ios=65/78,pc=1,
        macos=78/72,linux=66/78,vita=2,linux_handheld=100/54,nx=1}
    local cache = {}
    function uncIcons.host(s) return s and host[string.lower(s.plat or "")] end
    function uncIcons.player(code) return player[string.upper(code or "")] end
    -- Call on row bind/update. x is the left edge within the row, h is the text height.
    -- Pass a native material availability predicate, or use a validated asset manifest.
    function uncIcons.draw(row,key,x,h,available)
        local icon = row.uncPlatformIcon
        if icon then icon:setAlpha(0) end
        if not aspect[key] then return 0 end
        local name = "menu_unc_" .. key
        if not available or not available(name) then return 0 end
        if not cache[key] then
            local ok, mat = pcall(RegisterMaterial,name)
            if not ok or not mat then return 0 end
            cache[key] = mat
        end
        if not icon then
            icon = LUI.UIImage.new()
            row.uncPlatformIcon = icon
            row:addElement(icon)
        end
        local height = h * math.min(0.72,0.98/aspect[key])
        local width = height * aspect[key]
        icon:setLeftRight(true,false,x,x+width)
        icon:setTopBottom(false,false,-height/2,height/2)
        icon:setImage(cache[key])
        icon:setAlpha(1)
        return width+4
    end
    function uncIcons.reset() cache = {} end
end
