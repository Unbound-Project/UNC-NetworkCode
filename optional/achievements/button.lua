	-- ACHIEVEMENTS nos dois modos: o mesmo menu, aberto no grupo do modo (MULTIPLAYER/ZOMBIES).
	if T6Index.Achievement and not pane.uncAchievements then
		pane.uncAchievements = list:addButton("ACHIEVEMENTS")
		pane.uncAchievements.hintText = "View earned and locked achievements."
		pane.uncAchievements:setActionEventName("unc_achievements")
	end
