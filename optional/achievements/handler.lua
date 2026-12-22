				menu:registerEventHandler("unc_achievements", function(m, event)
					openAchievements(m, event.controller or controller)
					return true
				end)
