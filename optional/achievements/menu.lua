-- NOT RETAIL (2026-12-12): catalogo das conquistas que o jogo acompanha: as 5 de Multiplayer
-- (T6Index.Achievement 1..5) e as 50 de Zombies (6..55), na ordem do catalogo (arquivos
-- unc_icons\ach_<n>.bmp). A lista completa de 91 do console inclui as 36 da campanha, que este
-- cliente nao tem; ficam fora.
local achievementCatalog = {
	{ g="mp", i=1, t="Welcome to the Club", d="Reach Sergeant (Level 10) in multiplayer Public Match.", tok=5, icon="ach_37.bmp" },
	{ g="mp", i=2, t="Welcome to the Penthouse", d="Prestige once in multiplayer Public Match.", tok=25, icon="ach_38.bmp" },
	{ g="mp", i=3, t="Big Leagues", d="Win 5 multiplayer League Play games after being placed in a division.", tok=15, icon="ach_39.bmp" },
	{ g="mp", i=4, t="Trained Up", d="Win 10 multiplayer games while playing in Combat Training playlists.", tok=5, icon="ach_40.bmp" },
	{ g="mp", i=5, t="Party Animal", d="Win 10 multiplayer games while playing in Party Games playlists.", tok=5, icon="ach_41.bmp" },
	{ g="zm", i=6, t="Tower of Babble", d="In TranZit, obey the voices.", tok=15, icon="ach_42.bmp" },
	{ g="zm", i=7, t="Don't Fire Until You See", d="In TranZit, have all doors opened without being set on fire.", tok=5, icon="ach_43.bmp" },
	{ g="zm", i=8, t="The Lights Of Their Eyes", d="In Green Run, pacify at least 10 zombies with 1 EMP.", tok=5, icon="ach_44.bmp" },
	{ g="zm", i=9, t="Undead Man's Party Bus", d="In TranZit, complete all additions to the bus in 1 game.", tok=5, icon="ach_45.bmp" },
	{ g="zm", i=10, t="Dance On My Grave", d="In Green Run, acquire your Tombstone.", tok=5, icon="ach_46.bmp" },
	{ g="zm", i=11, t="Standard Equipment May Vary", d="In TranZit, acquire 4 different equippable items in 1 game.", tok=5, icon="ach_47.bmp" },
	{ g="zm", i=12, t="You Have No Power Over Me", d="In TranZit, defeat \"him\" without being attacked by \"him\".", tok=5, icon="ach_48.bmp" },
	{ g="zm", i=13, t="I Don't Think They Exist", d="In TranZit, kill one of the denizens of the forest while it is latched onto you.", tok=5, icon="ach_49.bmp" },
	{ g="zm", i=14, t="Fuel Efficient", d="In TranZit, use an alternative mode of transportation.", tok=5, icon="ach_50.bmp" },
	{ g="zm", i=15, t="Happy Hour", d="In TranZit, buy 2 different perks before turning on the power.", tok=5, icon="ach_51.bmp" },
	{ g="zm", i=16, t="High Maintenance", d="In Die Rise, be the architect of their instruction.", tok=15, icon="ach_52.bmp" },
	{ g="zm", i=17, t="Vertigoner", d="In Die Rise, fling 10 zombies in one game.", tok=5, icon="ach_53.bmp" },
	{ g="zm", i=18, t="Mad Without Power", d="In Die Rise, reach round 10 before turning on the power.", tok=5, icon="ach_54.bmp" },
	{ g="zm", i=19, t="Shafted", d="In Die Rise, use Pack-a-Punch and all perk machines in one game.", tok=5, icon="ach_55.bmp" },
	{ g="zm", i=20, t="Slippery When Undead", d="In Die Rise, kill 5 zombies with a single shot from the Sliquifier.", tok=5, icon="ach_56.bmp" },
	{ g="zm", i=21, t="I'm My Own Best Friend", d="In Die Rise, revive yourself.", tok=5, icon="ach_57.bmp" },
	{ g="zm", i=22, t="Polyarmory", d="In Diner Turned, get a kill with each primary weapon in a public match.", tok=5, icon="ach_58.bmp" },
	{ g="zm", i=23, t="Monkey See, Monkey Doom", d="In Diner Turned, retrieve a chained Cymbal Monkey in a Public Match.", tok=5, icon="ach_59.bmp" },
	{ g="zm", i=24, t="I See Live People", d="In Diner Turned, kill the human while its decoy is in play in a Public Match.", tok=5, icon="ach_60.bmp" },
	{ g="zm", i=25, t="Facing the Dragon", d="In Die Rise, face the dragon head-on before reaching round 2.", tok=5, icon="ach_61.bmp" },
	{ g="zm", i=26, t="No One Escapes Alive", d="In Mob of the Dead, execute the escape plan.", tok=15, icon="ach_62.bmp" },
	{ g="zm", i=27, t="Feed the Beast", d="In Mob of the Dead, obtain Hell's Retriever.", tok=5, icon="ach_63.bmp" },
	{ g="zm", i=28, t="Making the Rounds", d="In Mob of the Dead, complete the cycle 3 times.", tok=5, icon="ach_64.bmp" },
	{ g="zm", i=29, t="Acid Drip", d="In Mob of the Dead, convert a weapon using a kit.", tok=5, icon="ach_65.bmp" },
	{ g="zm", i=30, t="Full Lockdown", d="In Mob of the Dead, Brutus completes his patrol.", tok=5, icon="ach_66.bmp" },
	{ g="zm", i=31, t="A Burst of Flavor", d="In Mob of the Dead, kill 10 zombies at once with a new beverage.", tok=5, icon="ach_67.bmp" },
	{ g="zm", i=32, t="GG Bridge", d="In Mob of the Dead, survive an entire round on the bridge on round 15 or higher.", tok=5, icon="ach_68.bmp" },
	{ g="zm", i=33, t="Trapped in Time", d="In Mob of the Dead, use and upgrade all traps before round 10.", tok=5, icon="ach_69.bmp" },
	{ g="zm", i=34, t="Pop Goes the Weasel", d="In Mob of the Dead, break the cycle.", tok=5, icon="ach_70.bmp" },
	{ g="zm", i=35, t="Paranormal Progress", d="In Mob of the Dead, open a door without spending points.", tok=5, icon="ach_71.bmp" },
	{ g="zm", i=36, t="Mined Games", d="In Buried, be their pawn.", tok=15, icon="ach_72.bmp" },
	{ g="zm", i=37, t="Ectoplasmic Residue", d="In Buried, acquire a perk for free.", tok=5, icon="ach_73.bmp" },
	{ g="zm", i=38, t="I'm Your Huckleberry", d="In Buried, access all areas with the help of your new friend in one game.", tok=5, icon="ach_74.bmp" },
	{ g="zm", i=39, t="Death From Below", d="In Buried, drop the beat on zombies 10 times.", tok=5, icon="ach_75.bmp" },
	{ g="zm", i=40, t="Candygram", d="In Buried, make a candy delivery.", tok=5, icon="ach_76.bmp" },
	{ g="zm", i=41, t="Awaken the Gazebo", d="In Buried, Pack-a-Punch a weapon in round 1 with no one using the bank or weapon locker.", tok=5, icon="ach_77.bmp" },
	{ g="zm", i=42, t="Revisionist Historian", d="In Buried, rewrite history.", tok=5, icon="ach_78.bmp" },
	{ g="zm", i=43, t="Mazed and Confused", d="In Buried, survive an entire round within the maze on round 20 or higher.", tok=5, icon="ach_79.bmp" },
	{ g="zm", i=44, t="FSIRT Against the Wall", d="In Buried, Purchase the LSAT off the wall and Pack-a-Punch it", tok=5, icon="ach_80.bmp" },
	{ g="zm", i=45, t="When the Revolution Comes", d="In Buried, return to processing", tok=5, icon="ach_81.bmp" },
	{ g="zm", i=46, t="Little Lost Girl", d="In Origins, release Samantha.", tok=15, icon="ach_82.bmp" },
	{ g="zm", i=47, t="Not a Gold Digger", d="In Origins, share a weapon you dug up.", tok=5, icon="ach_83.bmp" },
	{ g="zm", i=48, t="All Your Base", d="In Origins, activate all generators without allowing one to stop.", tok=5, icon="ach_84.bmp" },
	{ g="zm", i=49, t="Kung Fu Grip", d="In Origins, free yourself and another from the Panzer Soldat's claw in one game.", tok=5, icon="ach_85.bmp" },
	{ g="zm", i=50, t="Playing with Power", d="In Origins, build all elemental staffs in one game.", tok=5, icon="ach_86.bmp" },
	{ g="zm", i=51, t="I'm on a Tank!", d="In Origins, ride the tank around the map without getting out.", tok=5, icon="ach_87.bmp" },
	{ g="zm", i=52, t="Saving the Day... All Day", d="In Origins, revive another player four different ways in one game.", tok=5, icon="ach_88.bmp" },
	{ g="zm", i=53, t="Master of Disguise", d="In Origins, use Zombie Blood to revive three players and activate a generator in one game.", tok=5, icon="ach_89.bmp" },
	{ g="zm", i=54, t="Overachiever", d="In Origins, complete all 4 Challenges in one game.", tok=5, icon="ach_90.bmp" },
	{ g="zm", i=55, t="Master Wizard", d="In Origins, wield all of the ultimate staffs in one game.", tok=5, icon="ach_91.bmp" },
}
local ACH_VISIBLE = 8
local ACH_ROW = 50
local ACH_GAP = 4
local ACH_WIDTH = 870

local function tintLabel(element, color)
	element:setRGB(color[1], color[2], color[3])
end

-- Os sons sao os mesmos que as telas stock do jogo tocam ao andar na lista e ao escolher um item.
local function uiSound(name)
	if type(Engine.PlaySound) == "function" then pcall(Engine.PlaySound, name) end
end

local achievementIcons = {}
local function achievementIcon(name)
	local material = achievementIcons[name]
	if material == nil then
		material = false
		if type(Engine.GetUNCAchievementIconMaterial) == "function" then
			local ok, value = pcall(Engine.GetUNCAchievementIconMaterial, name)
			if ok and value ~= nil then material = value end
		end
		achievementIcons[name] = material
	end
	return material or nil
end

-- O icone dos unlock tokens: a imagem stock que o rodape do CREATE A CLASS do Multiplayer usa
-- (unlock_token_64, o material menu_mp_lobby_token_64 de cac.lua:496). No Zombies esse material
-- nao esta no fastfile, entao o BMP 32 bits de unc_icons (a mesma imagem, com alpha) vem primeiro
-- e o material fica so' como reserva no Multiplayer.
local tokenIconMaterial
local function tokenIcon()
	if tokenIconMaterial == nil then
		tokenIconMaterial = false
		if type(Engine.GetUNCAchievementIconMaterial) == "function" then
			local ok, value = pcall(Engine.GetUNCAchievementIconMaterial, "token.bmp")
			if ok and value ~= nil then tokenIconMaterial = value end
		end
		if tokenIconMaterial == false and type(RegisterMaterial) == "function" then
			local ok, value = pcall(RegisterMaterial, "menu_mp_lobby_token_64")
			if ok and value ~= nil and value ~= 0 then tokenIconMaterial = value end
		end
	end
	return tokenIconMaterial or nil
end

-- O token grande da janela: o 128 stock (a mesma imagem, em 128 px), com o 64 como reserva.
local tokenIconLargeMaterial
local function tokenIconLarge()
	if tokenIconLargeMaterial == nil then
		tokenIconLargeMaterial = false
		if type(Engine.GetUNCAchievementIconMaterial) == "function" then
			local ok, value = pcall(Engine.GetUNCAchievementIconMaterial, "token_128.bmp")
			if ok and value ~= nil then tokenIconLargeMaterial = value end
		end
		if tokenIconLargeMaterial == false then tokenIconLargeMaterial = tokenIcon() end
	end
	return tokenIconLargeMaterial or nil
end

-- A descricao stock e' uma frase longa: quebra em linhas de ate' `width` caracteres.
local function wrapLines(value, width)
	local lines, line = {}, ""
	for word in string.gmatch(value or "", "%S+") do
		local candidate = line == "" and word or (line .. " " .. word)
		if #candidate > width and line ~= "" then
			lines[#lines + 1] = line
			line = word
		else
			line = candidate
		end
	end
	if line ~= "" then lines[#lines + 1] = line end
	return lines
end

-- NOT RETAIL (2026-12-12): a tela de ACHIEVEMENTS com a forma das telas stock do jogo: o fundo de
-- vidro quebrado do BARRACKS do Zombies (menu_zm_toomany_backing, o mesmo do popup stock), a troca
-- lateral de categoria no topo como a de SETTINGS, oito linhas visiveis e rolagem infinita. O foco
-- e' a barra laranja a' esquerda; o resto das linhas fica escuro. Cada linha traz o icone, o nome, a
-- descricao, o premio em unlock tokens (icone do token + numero) e o estado.
-- ENTER (ou um clique) abre a janela da conquista, com o botao COLLECT TOKENS. O COLLECT ALL da
-- barra de baixo coleta de uma vez todas as conquistas ganhas e ainda nao coletadas.
LUI.createMenu.UNCAchievements = function(controller, data)
	local group = (type(data) == "table" and data.group) or (CoD.isZombie and "zm" or "mp")
	local top = 1
	local focusPosition = 1
	local menu = CoD.Menu.New("UNCAchievements")
	menu:setOwner(controller)
	menu.controller = controller
	menu:addTitle("ACHIEVEMENTS")
	menu:addBackButton()
	menu:addSelectButton()

	local root = LUI.UIElement.new()
	root:setLeftRight(true, false, 0, ACH_WIDTH)
	root:setTopBottom(true, false, CoD.Menu.TitleHeight + 6, CoD.Menu.TitleHeight + 486)
	menu:addElement(root)

	local function mat(name)
		if name == nil or name == "" then return nil end
		local ok, material = pcall(RegisterMaterial, name)
		if ok and material ~= nil and material ~= 0 then return material end
		return nil
	end
	local glass = mat(CoD.MPZM("menu_mp_cac_backing", "menu_zm_cac_backing"))
	local plate = mat("menu_mp_lobby_bar_name")
	local sheen = mat(CoD.MPZM("menu_mp_cac_grad_stretch", "menu_zm_cac_grad_stretch"))

	local function text(parent, x1, y1, x2, y2, font, align, color, value, alpha)
		local t = LUI.UIText.new()
		t:setLeftRight(true, false, x1, x2)
		t:setTopBottom(true, false, y1, y2)
		t:setFont(font)
		t:setAlignment(align)
		t:setRGB(color[1], color[2], color[3])
		t:setAlpha(alpha or 1)
		t:setText(value or "")
		parent:addElement(t)
		return t
	end
	local function image(parent, x1, y1, x2, y2, material, alpha, rgb)
		local img = LUI.UIImage.new()
		img:setLeftRight(true, false, x1, x2)
		img:setTopBottom(true, false, y1, y2)
		if material ~= nil then img:setImage(material) end
		if rgb ~= nil then img:setRGB(rgb[1], rgb[2], rgb[3]) end
		img:setAlpha(alpha or 1)
		parent:addElement(img)
		return img
	end

	-- O vidro quebrado do BARRACKS do Zombies: o `menu_zm_cac_backing` que o
	-- addLargePopupBackground desenha em tela cheia (1280 x 720), sem a moldura do popup.
	if glass ~= nil then
		local backdrop = LUI.UIImage.new()
		backdrop:setLeftRight(false, false, -640, 640)
		backdrop:setTopBottom(false, false, -360, 360)
		backdrop:setImage(glass)
		backdrop:setAlpha(0.7)
		if backdrop.setPriority ~= nil then backdrop:setPriority(-10) end
		menu:addElement(backdrop)
	end

	local function earned(index)
		if T6Index.Achievement == nil then return false end
		local ok, _, unlocked = pcall(T6Index.Achievement, index)
		return ok and unlocked == true
	end
	local claimed = {}
	local function isClaimed(index)
		if claimed[index] ~= nil then return claimed[index] end
		local value = false
		if T6Index.TokensClaimed ~= nil then
			local ok, answer = pcall(T6Index.TokensClaimed, index)
			value = ok and answer == true
		end
		claimed[index] = value
		return value
	end
	local function canClaim(entry)
		return entry ~= nil and earned(entry.i) and not isClaimed(entry.i) and (entry.tok or 0) > 0
	end
	local function tokenTotal()
		if T6Index.UnlockTokens == nil then return nil end
		local ok, value = pcall(T6Index.UnlockTokens)
		if ok and type(value) == "number" and value >= 0 then return math.floor(value) end
		return nil
	end
	local function groupEntries(which)
		local list = {}
		for _, entry in ipairs(achievementCatalog) do
			if entry.g == which then list[#list + 1] = entry end
		end
		return list
	end
	local function groupProgress(which)
		local total, done = 0, 0
		for _, entry in ipairs(achievementCatalog) do
			if entry.g == which then
				total = total + 1
				if earned(entry.i) then done = done + 1 end
			end
		end
		return done, total
	end
	local function list()
		return groupEntries(group)
	end
	local function clamp()
		local count = #list()
		if count == 0 then top, focusPosition = 1, 1; return end
		if focusPosition < 1 then focusPosition = 1 end
		if focusPosition > count then focusPosition = count end
		if focusPosition < top then top = focusPosition end
		if focusPosition > top + ACH_VISIBLE - 1 then top = focusPosition - ACH_VISIBLE + 1 end
		if top < 1 then top = 1 end
	end

	-- A troca de categoria no topo: o nome no centro e as setas dos lados, como o SETTINGS stock.
	-- Sem placa e sem aba: so' o texto, e a barra laranja fina quando o topo tem o foco.
	local categoryLabel
	local arrowLeft, arrowRight
	menu.otherGroup = function() return group == "mp" and "zm" or "mp" end
	local function headerFocus()
		if menu.achFocus == nil or menu.achFocus.kind ~= "tab" then
			menu.achFocus = {kind = "tab"}
			menu.paint()
		end
		return true
	end
	local function makeArrow(x1, x2, label)
		local b = LUI.UIButton.new({leftAnchor = true, rightAnchor = false, left = x1, right = x2,
			topAnchor = true, bottomAnchor = false, top = 0, bottom = 30})
		root:addElement(b)
		b.label = text(b, 0, 2, x2 - x1, 28, CoD.fonts.Big, LUI.Alignment.Center, GREY, label)
		b:registerEventHandler("button_over", headerFocus)
		b:registerEventHandler("button_action", function()
			menu.selectTab(menu.otherGroup())
			return true
		end)
		return b
	end
	arrowLeft = makeArrow(285, 325, "<")
	arrowRight = makeArrow(545, 585, ">")
	local labelButton = LUI.UIButton.new({leftAnchor = true, rightAnchor = false, left = 325, right = 545,
		topAnchor = true, bottomAnchor = false, top = 0, bottom = 30})
	root:addElement(labelButton)
	categoryLabel = text(labelButton, 0, 2, 220, 28, CoD.fonts.Big, LUI.Alignment.Center, WHITE, "")
	labelButton:registerEventHandler("button_over", headerFocus)
	labelButton:registerEventHandler("button_action", function()
		menu.selectTab(menu.otherGroup())
		return true
	end)
	local headerBar = image(root, 375, 29, 495, 31, nil, 0.35, ORANGE)

	local progress = text(root, 430, 30, ACH_WIDTH, 50, CoD.fonts.Condensed, LUI.Alignment.Right, GREY, "")
	local tokenImage = image(root, 774, 3, 796, 25, tokenIcon(), 1)
	local tokenText = text(root, 802, 2, ACH_WIDTH, 26, CoD.fonts.Condensed, LUI.Alignment.Left, ORANGE, "")

	-- As linhas. A placa mantem a leitura sobre o vidro, a barra laranja a' esquerda e' o foco.
	local rows = {}
	for i = 1, ACH_VISIBLE do
		local y = 58 + (i - 1) * (ACH_ROW + ACH_GAP)
		local b = LUI.UIButton.new({leftAnchor = true, rightAnchor = false, left = 0, right = ACH_WIDTH,
			topAnchor = true, bottomAnchor = false, top = y, bottom = y + ACH_ROW})
		root:addElement(b)
		b.plate = image(b, 0, 0, ACH_WIDTH, ACH_ROW, plate, 0.42, {0, 0, 0})
		-- O contorno da linha: duas linhas finas, uma no topo e outra no pe', para a placa nao sumir
		-- no vidro.
		b.edgeTop = image(b, 0, 0, ACH_WIDTH, 1, nil, 0.28, GREY)
		b.edgeBottom = image(b, 0, ACH_ROW - 1, ACH_WIDTH, ACH_ROW, nil, 0.28, GREY)
		b.sheen = image(b, 0, 0, ACH_WIDTH, 18, sheen, 0.05)
		b.glow = image(b, 0, 0, ACH_WIDTH, ACH_ROW, nil, 0, ORANGE)
		b.bar = image(b, 0, 0, 2, ACH_ROW, nil, 0, ORANGE)
		b.icon = LUI.UIImage.new()
		b.icon:setLeftRight(true, false, 8, 52)
		b.icon:setTopBottom(false, false, -22, 22)
		b:addElement(b.icon)
		b.title = text(b, 62, 4, 620, 24, CoD.fonts.Condensed, LUI.Alignment.Left, WHITE, "")
		b.desc = text(b, 62, 25, 660, 45, CoD.fonts.Default, LUI.Alignment.Left, {0.82, 0.82, 0.82}, "", 1)
		b.value = text(b, 660, 13, 764, 37, CoD.fonts.Default, LUI.Alignment.Right, ORANGE, "")
		b.coin = image(b, 768, 16, 786, 34, tokenIcon(), 1)
		b.state = text(b, 800, 13, ACH_WIDTH, 37, CoD.fonts.Default, LUI.Alignment.Right, GREY, "")
		b:registerEventHandler("button_over", function(self)
			if self.position ~= nil and (menu.achFocus == nil or menu.achFocus.kind ~= "row" or
				menu.achFocus.position ~= self.position) then
				menu.achFocus = {kind = "row", position = self.position}
				menu.paint()
			end
			return true
		end)
		b:registerEventHandler("button_action", function(self)
			menu.focusRow(self.position)
			menu.openDetail(self.position)
			return true
		end)
		b.index = i
		rows[i] = b
	end

	local status = text(root, 0, 30, 424, 50, CoD.fonts.Condensed, LUI.Alignment.Left, ORANGE, "")
	local statusTimer
	local function say(message)
		status:setText(message or "")
		if statusTimer ~= nil then statusTimer:close(); statusTimer = nil end
		if message ~= nil and message ~= "" then
			statusTimer = LUI.UITimer.new(3000, "unc_ach_status_clear", true, menu)
			menu:addElement(statusTimer)
		end
	end
	menu:registerEventHandler("unc_ach_status_clear", function()
		status:setText("")
		if statusTimer ~= nil then statusTimer:close(); statusTimer = nil end
		return true
	end)

	menu.selectTab = function(which)
		if which == nil or which == group then return end
		group = which
		top, focusPosition = 1, 1
		menu.achFocus = {kind = "row", position = 1}
		uiSound("cac_grid_nav")
		menu.refresh()
	end

	menu.focusRow = function(position)
		position = tonumber(position)
		if position == nil or position ~= focusPosition then
			focusPosition = position or focusPosition
			clamp()
			uiSound("cac_grid_nav")
		end
		menu.achFocus = {kind = "row", position = focusPosition}
		menu.refresh()
	end

	-- Coleta uma conquista. Devolve o numero de tokens quando deu certo (nil quando nao).
	menu.redeem = function(position)
		local entries = list()
		local index = tonumber(position) or focusPosition
		local entry = entries[index]
		if entry == nil then return nil end
		if not earned(entry.i) then
			say("Locked: earn it first.")
			return nil
		end
		if isClaimed(entry.i) then
			say("Already collected.")
			return nil
		end
		if not canClaim(entry) then
			say("No tokens for this one.")
			return nil
		end
		local ok, granted = pcall(T6Index.ClaimTokens, entry.i, entry.tok)
		if ok and tonumber(granted) == 1 then
			claimed[entry.i] = true
			uiSound("cac_grid_equip_item")
			say("+" .. tostring(entry.tok) .. " tokens")
			log("ACHIEVEMENTS: redeemed " .. tostring(entry.tok) .. " tokens for " .. tostring(entry.t))
			menu.refresh()
			return tonumber(entry.tok)
		end
		say("Could not collect now.")
		log("ACHIEVEMENTS: redeem failed for " .. tostring(entry.i) .. " (" .. tostring(granted) .. ")")
		return nil
	end

	-- O COLLECT ALL da barra de baixo: percorre o catalogo inteiro (as duas categorias) e coleta
	-- toda conquista ganha e ainda nao coletada, de uma vez.
	menu.redeemAll = function()
		local total, count = 0, 0
		for _, entry in ipairs(achievementCatalog) do
			if canClaim(entry) then
				local ok, granted = pcall(T6Index.ClaimTokens, entry.i, entry.tok)
				if ok and tonumber(granted) == 1 then
					claimed[entry.i] = true
					total = total + (entry.tok or 0)
					count = count + 1
				end
			end
		end
		if count > 0 then
			uiSound("cac_grid_equip_item")
			say("Collected " .. total .. " tokens from " .. count .. (count == 1 and " achievement" or " achievements") .. ".")
			log("ACHIEVEMENTS: collected all, " .. tostring(total) .. " tokens from " .. tostring(count))
		else
			say("Nothing to collect.")
		end
		menu.refresh()
		return count
	end

	-- A janela da conquista: abre no ENTER/clique com o vidro quebrado do popup stock. O token de
	-- la' e' resgatado pelo botao COLLECT TOKENS, e a lista se atualiza ao voltar.
	menu.openDetail = function(position)
		-- Uma janela por vez: o ENTER seguido nao abre outra em cima da primeira.
		if menu.detailPopup ~= nil then
			local okParent, parent = pcall(function() return menu.detailPopup:getParent() end)
			if okParent and parent ~= nil then return nil end
			menu.detailPopup = nil
		end
		local entries = list()
		local index = tonumber(position) or focusPosition
		local entry = entries[index]
		if entry == nil then return nil end
		local payload = {
			entry = entry,
			group = group,
			earned = earned(entry.i),
			claimed = isClaimed(entry.i),
			canClaim = function() return canClaim(entry) end,
			claim = function() return menu.redeem(index) end,
		}
		local ok, err = pcall(function()
			return menu:openPopup("UNCAchievementInfo", menu.controller, payload)
		end)
		if ok and err ~= nil then
			menu.detailPopup = err
			log("ACHIEVEMENTS: detail opened for " .. tostring(entry.t))
			return err
		end
		say("Could not open this achievement.")
		log("ACHIEVEMENTS: detail failed (" .. tostring(err) .. ")")
		return nil
	end

	menu.paint = function()
		local focus = menu.achFocus
		local onHeader = focus ~= nil and focus.kind == "tab"
		tintLabel(arrowLeft.label, onHeader and ORANGE or GREY)
		tintLabel(arrowRight.label, onHeader and ORANGE or GREY)
		arrowLeft.label:setAlpha(onHeader and 1 or 0.55)
		arrowRight.label:setAlpha(onHeader and 1 or 0.55)
		tintLabel(categoryLabel, onHeader and ORANGE or WHITE)
		headerBar:setAlpha(onHeader and 1 or 0.35)
		for _, b in ipairs(rows) do
			local on = focus ~= nil and focus.kind == "row" and b.position ~= nil and focus.position == b.position
			b.glow:setAlpha(on and 0.06 or 0)
			b.bar:setAlpha(on and 1 or 0)
			b.title:setAlpha(1)
		end
	end

	menu.refresh = function()
		local entries = list()
		clamp()
		for i = 1, ACH_VISIBLE do
			local b = rows[i]
			local position = top + i - 1
			local entry = entries[position]
			b.position = entry ~= nil and position or nil
			b.entry = entry
			if entry == nil then
				b:setAlpha(0)
			else
				b:setAlpha(1)
				local unlocked = earned(entry.i)
				local icon = achievementIcon(entry.icon)
				if icon ~= nil then
					b.icon:setImage(icon)
					b.icon:setAlpha(unlocked and 1 or 0.55)
				else
					b.icon:setAlpha(0)
				end
				b.title:setText(entry.t)
				b.desc:setText(entry.d)
				b.value:setText((entry.tok or 0) > 0 and tostring(entry.tok) or "")
				if not unlocked then
					b.state:setText("LOCKED")
					b.state:setRGB(GREY[1], GREY[2], GREY[3])
					b.value:setRGB(GREY[1], GREY[2], GREY[3])
					b.coin:setAlpha(0.6)
				elseif isClaimed(entry.i) then
					b.state:setText("COLLECTED")
					b.state:setRGB(GREEN[1], GREEN[2], GREEN[3])
					b.value:setRGB(GREY[1], GREY[2], GREY[3])
					b.coin:setAlpha(0.6)
				else
					b.state:setText("EARNED")
					b.state:setRGB(GREEN[1], GREEN[2], GREEN[3])
					b.value:setRGB(ORANGE[1], ORANGE[2], ORANGE[3])
					b.coin:setAlpha(1)
				end
			end
		end
		local done, total = groupProgress(group)
		local percent = total > 0 and math.floor(done * 100 / total + 0.5) or 0
		categoryLabel:setText(group == "zm" and "ZOMBIES" or "MULTIPLAYER")
		progress:setText(done .. " / " .. total .. " EARNED   " .. percent .. "%")
		local tokens = tokenTotal()
		tokenText:setText(tokens ~= nil and tostring(tokens) or "")
		tokenImage:setAlpha(tokenIcon() ~= nil and 1 or 0)
		menu.paint()
	end

	menu.achFocus = {kind = "row", position = 1}
	local nativeGamepad = CoD.Menu.GamepadButton
	menu:registerEventHandler("gamepad_button", function(m, event)
		local button = event.button
		if event.down and not event.buttonRepeat then
			local count = #list()
			if button == "down" then
				if focusPosition < count then focusPosition = focusPosition + 1; clamp(); uiSound("cac_grid_nav") end
				menu.achFocus = {kind = "row", position = focusPosition}
				menu.refresh()
				return true
			end
			if button == "up" then
				if focusPosition > 1 then focusPosition = focusPosition - 1; clamp(); uiSound("cac_grid_nav") end
				menu.achFocus = {kind = "row", position = focusPosition}
				menu.refresh()
				return true
			end
			if button == "left" or button == "right" then
				menu.selectTab(menu.otherGroup())
				return true
			end
			if button == "primary" then
				menu.openDetail(focusPosition)
				return true
			end
		end
		return nativeGamepad(m, event)
	end)
	menu:registerEventHandler("unc_ach_redeem_all", function()
		menu.redeemAll()
		return true
	end)
	menu:registerEventHandler("button_prompt_select", function()
		menu.openDetail(focusPosition)
		return true
	end)
	if CoD.ButtonPrompt ~= nil and type(CoD.ButtonPrompt.new) == "function" then
		local ok, prompt = pcall(CoD.ButtonPrompt.new, "alt1", "COLLECT ALL", menu, "unc_ach_redeem_all",
			false, nil, false, nil, "R")
		if ok and prompt ~= nil and type(menu.addRightButtonPrompt) == "function" then
			pcall(function() menu:addRightButtonPrompt(prompt) end)
		end
	end

	-- A janela da conquista cobre a lista: quando ela fecha, o registro sai e o ENTER volta a abrir
	-- uma janela. O teste do `detailPopup` acima cobre o caso de dois ENTERs no mesmo quadro.
	local nativeOcclusion = CoD.Menu.OcclusionChange
	if nativeOcclusion ~= nil then
		menu:registerEventHandler("occlusion_change", function(m, event)
			local occluded = event.occluded == true or event.occluded == 1
			if not occluded then m.detailPopup = nil end
			return nativeOcclusion(m, event)
		end)
	end

	menu.refresh()
	return menu
end

-- NOT RETAIL (2026-12-12): a janela de uma conquista, com o vidro quebrado do BARRACKS do Zombies
-- (menu_zm_cac_backing). ENTER na lista abre esta janela; COLLECT TOKENS resgata o premio.
LUI.createMenu.UNCAchievementInfo = function(controller, data)
	local entry = type(data) == "table" and data.entry or nil
	local menu = CoD.Menu.New("UNCAchievementInfo")
	menu:setOwner(controller)
	menu.controller = controller
	menu:addBackButton()
	menu:addSelectButton()

	local glass = nil
	local okMat, material = pcall(RegisterMaterial, CoD.MPZM("menu_mp_cac_backing", "menu_zm_cac_backing"))
	if okMat and material ~= nil and material ~= 0 then glass = material end

	if glass ~= nil then
		local bg = LUI.UIImage.new()
		bg:setLeftRight(false, false, -640, 640)
		bg:setTopBottom(false, false, -360, 360)
		bg:setImage(glass)
		bg:setAlpha(0.7)
		if bg.setPriority ~= nil then bg:setPriority(-10) end
		menu:addElement(bg)
	end

	local root = LUI.UIElement.new()
	root:setLeftRight(false, false, -470, 470)
	root:setTopBottom(false, false, -155, 155)
	menu:addElement(root)

	local function text(parent, x1, y1, x2, y2, font, align, color, value, alpha)
		local t = LUI.UIText.new()
		t:setLeftRight(true, false, x1, x2)
		t:setTopBottom(true, false, y1, y2)
		t:setFont(font)
		t:setAlignment(align)
		t:setRGB(color[1], color[2], color[3])
		t:setAlpha(alpha or 1)
		t:setText(value or "")
		parent:addElement(t)
		return t
	end

	local icon = LUI.UIImage.new()
	icon:setLeftRight(true, false, 20, 116)
	icon:setTopBottom(true, false, 6, 102)
	root:addElement(icon)
	local iconMaterial = entry ~= nil and achievementIcon(entry.icon) or nil
	if iconMaterial ~= nil then icon:setImage(iconMaterial) end

	local title = text(root, 132, 4, 940, 36, CoD.fonts.Big, LUI.Alignment.Left, WHITE, entry ~= nil and entry.t or "")
	local lines = wrapLines(entry ~= nil and entry.d or "", 92)
	for i = 1, math.min(#lines, 3) do
		text(root, 132, 38 + (i - 1) * 18, 940, 56 + (i - 1) * 18, CoD.fonts.Default,
			LUI.Alignment.Left, {0.82, 0.82, 0.82}, lines[i], 1)
	end

	local coin = LUI.UIImage.new()
	coin:setLeftRight(true, false, 132, 152)
	coin:setTopBottom(true, false, 100, 120)
	if tokenIconLarge() ~= nil then coin:setImage(tokenIconLarge()) end
	root:addElement(coin)
	local reward = text(root, 158, 98, 220, 122, CoD.fonts.Default, LUI.Alignment.Left, ORANGE,
		entry ~= nil and tostring(entry.tok or 0) or "")
	text(root, 222, 98, 500, 122, CoD.fonts.Default, LUI.Alignment.Left, GREY, "UNLOCK TOKENS", 0.75)

	local stateText = text(root, 132, 126, 700, 148, CoD.fonts.Condensed, LUI.Alignment.Left, GREY, "")
	local message = text(root, 132, 214, 800, 236, CoD.fonts.Condensed, LUI.Alignment.Left, ORANGE, "")

	local claimedNow = type(data) == "table" and data.claimed == true
	local function drawState()
		if claimedNow then
			stateText:setText("COLLECTED")
			stateText:setRGB(GREEN[1], GREEN[2], GREEN[3])
			coin:setAlpha(0.45)
			reward:setRGB(GREY[1], GREY[2], GREY[3])
		elseif entry ~= nil and data.earned == true then
			stateText:setText("EARNED - READY TO COLLECT")
			stateText:setRGB(ORANGE[1], ORANGE[2], ORANGE[3])
			coin:setAlpha(1)
			reward:setRGB(ORANGE[1], ORANGE[2], ORANGE[3])
		else
			stateText:setText("LOCKED - EARN IT FIRST")
			stateText:setRGB(GREY[1], GREY[2], GREY[3])
			coin:setAlpha(0.45)
			reward:setRGB(GREY[1], GREY[2], GREY[3])
		end
		icon:setAlpha((entry ~= nil and data.earned == true) and 1 or 0.35)
	end
	drawState()

	local function collect()
		if entry == nil or type(data.claim) ~= "function" then return end
		local granted = data.claim()
		if tonumber(granted) ~= nil and tonumber(granted) > 0 then
			claimedNow = true
			message:setText("+" .. tostring(granted) .. " UNLOCK TOKENS")
			message:setRGB(ORANGE[1], ORANGE[2], ORANGE[3])
			uiSound("cac_grid_equip_item")
		elseif claimedNow then
			message:setText("ALREADY COLLECTED.")
			message:setRGB(GREY[1], GREY[2], GREY[3])
		elseif data.earned == true then
			message:setText("COULD NOT COLLECT NOW.")
			message:setRGB(GREY[1], GREY[2], GREY[3])
		else
			message:setText("LOCKED: EARN IT FIRST.")
			message:setRGB(GREY[1], GREY[2], GREY[3])
		end
		drawState()
	end
	menu:registerEventHandler("unc_ach_claim", function()
		collect()
		return true
	end)
	menu:registerEventHandler("button_prompt_select", function()
		collect()
		return true
	end)

	-- O botao stock (CoD.ButtonList): o foco, o som e o clique vem do jogo.
	if CoD.ButtonList ~= nil and type(CoD.ButtonList.new) == "function" then
		local ok, list = pcall(CoD.ButtonList.new, {leftAnchor = false, rightAnchor = false, left = -175, right = 175,
			topAnchor = true, bottomAnchor = false, top = 168, bottom = 202})
		if ok and list ~= nil then
			root:addElement(list)
			local button = list:addButton("COLLECT TOKENS")
			button:setActionEventName("unc_ach_claim")
			button:processEvent({name = "gain_focus"})
		end
	end

	return menu
end

-- Opens the ACHIEVEMENTS screen from a lobby: the lobby closes, and Back brings it back
-- (previousMenuName). A popup is the fallback when openMenu is not there.
local function openAchievements(menu, controller, group)
	local opened, err = pcall(function()
		return menu:openMenu("UNCAchievements", controller, {parent = "MainLobby", group = group})
	end)
	if opened ~= nil then
		pcall(function() menu:close() end)
		log("ACHIEVEMENTS: screen opened from " .. tostring(menu.menuName))
		return opened
	end
	log("ACHIEVEMENTS: openMenu failed (" .. tostring(err) .. "); popup")
	local popup, perr = pcall(function() return menu:openPopup("UNCAchievements", controller) end)
	if not popup then log("ACHIEVEMENTS: " .. tostring(perr)) end
	return popup
end

IX.openAchievements = openAchievements
