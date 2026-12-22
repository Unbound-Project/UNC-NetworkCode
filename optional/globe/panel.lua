-- Stock MP globe in both modes, using the shared cached population snapshot.
IX.attachHeatmap = function(menu)
	if menu.uncHeatmap or not T6Index.Heatmap then return end
	local p = LUI.UIElement.new()
	-- Stock Wii U placement, in virtual UI units; screen edges crop the globe.
	p:setLeftRight(false, false, -810, -90)
	p:setTopBottom(false, false, -260, 460)
	p:setPriority(-100)
	menu:addElement(p)
	menu.uncHeatmap = p
	local globe = LUI.UIElement.new()
	globe:setLeftRight(true, true, 0, 0)
	globe:setTopBottom(true, true, 0, 0)
	globe:setImage(RegisterMaterial("unc_population_globe"))
	globe:setShaderVector(0, 2, 2, 0, 0)
	globe:setupGlobe()
	p:addElement(globe)
	local function refresh()
		local fresh, located, seconds, ready = T6Index.Heatmap(globe)
        p:setAlpha(ready and 1 or 0)
		p.uncStatus = fresh
		p.uncLocated = located
	end
	p:registerEventHandler("unc_heatmap_tick", function()
		pcall(refresh)
		return true
	end)
	p:addElement(LUI.UITimer.new(1000, "unc_heatmap_tick", false, p))
	pcall(refresh)
end
