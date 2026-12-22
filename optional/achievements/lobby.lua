	local function ownerMenu(element)
		local owner = element
		while owner ~= nil and type(owner.openMenu) ~= "function" do owner = owner:getParent() end
		return owner
	end
	if body.uncAchievements == nil and T6Index.Achievement ~= nil then
		body.uncAchievements = list:addButton("ACHIEVEMENTS")
		body.uncAchievements.hintText = "View earned and locked achievements."
	end
	if body.uncAchievements ~= nil then
		body.uncAchievements:setActionEventName("unc_achievements")
		if not pane.uncAchievementsBound then
			pane.uncAchievementsBound = true
			pane:registerEventHandler("unc_achievements", function(m, event)
				local owner = ownerMenu(m)
				if owner == nil then return false end
				openAchievements(owner, (event and event.controller) or 0, "zombies")
				return true
			end)
		end
	end
