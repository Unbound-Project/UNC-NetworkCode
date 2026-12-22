	local left = IX.cardBlock(card, 0, 0, leftW, leftH)
	if isLocal and emblemArea > 8 then
		-- A area do emblema e' quadrada: o emblema ocupa quase toda ela, com 5 px de folga
		-- para a borda do bloco nao encostar na arte.
		local side = math.min(leftW, emblemArea) - 10
		local emblem = LUI.UIElement.new()
		local ex = math.floor((leftW - side) / 2)
		local ey = math.floor((emblemArea - side) / 2)
		emblem:setLeftRight(true, false, ex, ex + side)
		emblem:setTopBottom(true, false, ey, ey + side)
		if type(emblem.setupEmblem) == "function" and pcall(function() emblem:setupEmblem() end) then
			left:addElement(emblem)
		else
			log("IDENTITY: card sem setupEmblem")
		end
	end
	log(string.format("IDENTITY: card isLocal=%s nivel=%s prestigio=%s area=%dx%d", tostring(isLocal),
		tostring(level), tostring(prestige), leftW, leftH))
	IX.cardCallingCard(left, 1, emblemArea, leftW - 2, geo.stripH, controller, isLocal)
