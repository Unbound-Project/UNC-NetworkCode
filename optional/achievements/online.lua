	if CoD.isZombie and T6Index.Achievement then
		action("ACHIEVEMENTS", "View earned and locked achievements.", "unc_achievements", function(m, event)
			openAchievements(m, event.controller or controller)
			return true
		end)
	end
