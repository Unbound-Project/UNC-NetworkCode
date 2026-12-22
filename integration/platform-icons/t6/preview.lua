-- Only displayed when explicitly requested by the isolated launcher.
if UIExpression.DvarString(nil, "unc_badge_demo") == "1" then
    local original = LUI.createMenu.MainLobby
    if original then
        LUI.createMenu.MainLobby = function(controller, ...)
            local menu = original(controller, ...)
            local panel = LUI.UIElement.new()
            panel:setLeftRight(false, true, -423, -8)
            panel:setTopBottom(false, true, -222, -48)
            menu:addElement(panel)
            local bg = LUI.UIImage.new()
            bg:setLeftRight(true,true,0,0)
            bg:setTopBottom(true,true,0,0)
            bg:setRGB(0.02,0.02,0.02)
            bg:setAlpha(0.92)
            panel:addElement(bg)
            local function label(text,x,y,title)
                local t = LUI.UIText.new()
                t:setLeftRight(true,false,x,x+192)
                t:setTopBottom(true,false,y,y+21)
                t:setFont(CoD.fonts.Default)
                t:setAlignment(LUI.Alignment.Left)
                if title then t:setRGB(1,0.52,0.08) end
                t:setText(text)
                panel:addElement(t)
            end
            label("UNC  /  ICON TEST",12,5,true)
            for i,id in ipairs({"ps3","xbox","wiiu","apk","ios","pc","macos","linux","vita","linux_handheld","nx"}) do
                local x = i > 6 and 214 or 12
                local y = 30 + ((i-1)%6)*23
                label("^Bunc_" .. id .. "^  unc_" .. id,x,y,false)
            end
            return menu
        end
    end
end
