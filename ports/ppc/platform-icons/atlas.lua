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
    local cell = {ps3=0,xbox=1,wiiu=2,apk=3,ios=4,pc=5,macos=6,linux=7,vita=8,linux_handheld=9,nx=10}
    local material
    function uncIcons.host(s) return s and host[string.lower(s.plat or "")] end
    function uncIcons.player(code) return player[string.upper(code or "")] end
    -- Bind once per VM after the loader confirms the material exists.
    -- RegisterMaterial can return a default shader even for a missing asset.
    function uncIcons.bind(available)
        material = nil
        if available then
            local ok, handle = pcall(RegisterMaterial, "menu_unc_platforms")
            if ok then material = handle end
        end
    end
    function uncIcons.uv(key)
        local i = cell[key]
        if not i then return end
        local x,y = i%4, math.floor(i/4)
        local inset = 0.5/256
        return x/4+inset, y/4+inset, (x+1)/4-inset, (y+1)/4-inset
    end
    -- Optional native draw adapter: setUV(image,u0,v0,u1,v1).
    -- Without it, crop a translated child with a stencil. Pick one path per VM.
    function uncIcons.draw(row,key,x,h,setUV)
        local view = row.uncPlatformView
        if view then view:setAlpha(0) end
        if not material or not aspect[key] then return 0 end
        if not view then
            view = LUI.UIElement.new()
            if not setUV then
                if not view.setUseStencil then return 0 end
                view:setUseStencil(true)
            end
            view.icon = LUI.UIImage.new()
            view:addElement(view.icon)
            row:addElement(view)
            row.uncPlatformView = view
        end
        local height = h * math.min(0.72,0.98/aspect[key])
        local width = height * aspect[key]
        view:setLeftRight(true,false,x,x+width)
        view:setTopBottom(false,false,-height/2,height/2)
        view.icon:setImage(material)
        if setUV then
            view.icon:setLeftRight(true,true,0,0)
            view.icon:setTopBottom(true,true,0,0)
            setUV(view.icon,uncIcons.uv(key))
        else
            local i = cell[key]
            local col,line = i%4, math.floor(i/4)
            view.icon:setLeftRight(true,false,-col*width,(4-col)*width)
            view.icon:setTopBottom(true,false,-line*height,(4-line)*height)
        end
        view:setAlpha(1)
        return width+4
    end
end
