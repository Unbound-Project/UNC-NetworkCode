-- NOT RETAIL: the PC SERVER BROWSER and UNC LOBBY. The Wii U browser (STABLE_BROWSER_NAV_20261018:
-- browser.lua's widget, now pc_server_list.lua, driven the way its adapter.lua drives it)
-- with UNC, the server indexer, in place of Protarium:
--   rows     T6Index.Count / T6Index.Entry (net_direct_client.cpp, filled by `servers`); a lock marks a
--            private lobby, a mod icon a lobby running a mod; filters, sorting, auto refresh
--   refresh  Engine.Exec "servers" (every AUTO_REFRESH_MS while the list is on screen: "servers quiet")
--   join     Engine.Exec "joinserver <id> [<PIN>]" (lobby or match, relay fallback). A private lobby asks
--            for its PIN first (the PIN window: D-pad or typed digits), and again when UNC refuses it
--            (T6Index.PinAsk). A lobby running a mod this game lacks asks for a second select,
--            downloads it and restarts into it; the next main menu opens the browser and joins
--            (T6Index.Rejoin)
--   host     HOST UNC LOBBY: the UNC LOBBY window (the lobby's name, public or private with a PIN),
--            then the CREATE GAME lobby (retail CoD.MainMenu.OpenSystemLinkLobby) with
--            net_index_menuhost 1, so it is listed while it is hosted
--   lobby    a lobby UNC lists (hosted, or joined through the browser) is titled UNC LOBBY instead of
--            SYSTEM LINK, and its host gets UNC LOBBY SETTINGS (the same window). System Link lobbies
--            are left as they are (T6Index.Lobby says which is which).
--   connect  while a join is on its way (T6Index.JoinBusy) the CONNECTING window covers the browser:
--            no second select, Back cancels (T6Index.CancelJoin)
--   online   the main menu's ONLINE button opens retail's MainLobby without its Live check, in the
--            main menu's place: SERVER BROWSER, HOST MATCH, and in Multiplayer CREATE A CLASS and
--            SCORESTREAKS, with UNC's players-online count. It is the way into the browser.
--   check    the ONLINE button's first press of a run: a CONNECTING window first checks that UNC
--            answers and (Switch) that the game is the newest release; an outdated game updates
--            (A) before it can go online
-- Loaded by lui_inject_server_browser.cpp.
-- If the widget cannot load (no CoD.ListBox), a simple list screen is used instead.
-- Strict globals: LUI panics on any new global variable, so everything here is a local or
-- a field of an existing table (the C functions are CoD.T6Index, lui_inject_server_browser.cpp).
if CoD.T6Index == nil then return end
local T6Index = CoD.T6Index
CoD.IndexServerBrowser = CoD.IndexServerBrowser or {}
local IX = CoD.IndexServerBrowser
-- NOT RETAIL (2026-12-16): o MainLobby stock chama Engine.PartyIsPostGame quando a party esta'
-- ativa. O cliente so' tem a versao que falha alto (nao transcrita) para lobby online publico.
-- Neste lobby (sistema-link/UNC) a resposta e' sempre false; o stub evita o erro que derruba a UI.
if Engine ~= nil and Engine.PartyIsPostGame ~= nil then
	Engine.PartyIsPostGame = function() return false end
end
-- FIND MATCH (matchmaking): on for PC, off on the Switch for now, where the ONLINE lobby and the ONLINE
-- screen leave its button out. lui_inject_server_browser.cpp decides it at compile time (T6_NX).
IX.findMatchEnabled = T6Index.findMatchEnabled == true
local identity = "UnboundIndexBrowser"
local infoIdentity = "UnboundIndexServerInfo"
local simpleIdentity = "IndexServerBrowserSimple"
local setupIdentity = "UNCLobbySetup"
local nameIdentity = "UNCLobbyName"
local pinIdentity = "UNCLobbyPin"
local filterIdentity = "UNCBrowserFilters"
local connectIdentity = "UNCConnecting"
local onlineIdentity = "UNCOnline"
local checkIdentity = "UNCOnlineCheck"
local theaterIdentity = "UNCTheater"
local AUTO_REFRESH_MS = 20000
local owner = 0
local mainMenu = nil
-- What this run remembers: the list's filters, and the PIN this player entered per private lobby.
IX.filters = IX.filters or {full = false, private = false, mod = false, match = false}
IX.pins = IX.pins or {}

local ORANGE = {1, 0.6, 0.2}
local GREEN = {0.55, 0.85, 0.45}
local YELLOW = {1, 0.85, 0.35}
local RED = {1, 0.4, 0.35}
local WHITE = {1, 1, 1}
local GREY = {0.6, 0.6, 0.6}
local BLUE = {0.35, 0.6, 1}

local function log(text)
	if T6Index ~= nil and T6Index.Log ~= nil then T6Index.Log(text) end
end

-- ErrorPopup can survive a frontend menu replacement after a disconnect. Keep it above
-- later-added menu siblings and route input to it before any underlying menu sees it.
-- Retain retail's occlusion chain, OK/Back actions and menu-change/close behavior.
if CoD.Menu and CoD.Menu.openPopup and not IX.errorModalInstalled then
	IX.errorModalInstalled = true
	local openPopup = CoD.Menu.openPopup
	local modalInput = {gamepad_button=true, mousemove=true, mousedown=true, mouseup=true,
		touchpad_move=true, touchpad_down=true, touchpad_up=true}
	CoD.Menu.openPopup = function(menu, name, controller, ...)
		local popup = openPopup(menu, name, controller, ...)
		if name == "ErrorPopup" and popup then
			local parent = popup:getParent()
			log("ErrorPopup over " .. tostring(menu and menu.menuName) .. ", parent " .. tostring(parent and parent.menuName))
			if parent then
				-- setPriority alone does not reorder an already-attached LUI element.
				-- Detach with the base element method, bypassing CoD.Menu.close cleanup.
				LUI.UIElement.close(popup)
				popup:setPriority(10000)
				parent:addElement(popup)
				parent.uncErrorPopup = popup
				if not parent.uncErrorDispatchInstalled then
					parent.uncErrorDispatchInstalled = true
					local dispatch = parent.dispatchEventToChildren
					parent.dispatchEventToChildren = function(self, event)
						local active = self.uncErrorPopup
						if active and active:getParent() ~= self then
							self.uncErrorPopup = nil
							active = nil
						end
						if active and modalInput[event.name] then
							active:processEvent(event)
							return true -- even unhandled/released buttons cannot reach the menu
						end
						return dispatch(self, event)
					end
				end
				if popup.buttonList then
					popup.buttonList:processEvent({name="gain_focus", controller=controller})
				end
			end
		end
		return popup
	end
end

-- Menu trace (NOT RETAIL, diagnostics): the main menu and the ONLINE menus sometimes show at once, one over
-- the other (seen after a failed matchmaking join). Every menu open, popup, goBack and close is logged as
-- "[client] LUI: menus: ..." with the menus on the roots afterwards, so the log shows which flow put the
-- second one up. Menus open on player actions and errors only, so the lines are few; capped per Lua state.
IX.menuTraceLines = IX.menuTraceLines or 0
local function menuStack()
	if LUI.roots == nil then return "(no roots)" end
	local rootNames = {"UIRootFull", "UIRoot0", "UIRoot1"}
	local out = {}
	-- Menus are not always the roots' own children: look a few levels down, not inside a menu.
	local function collect(element, depth, parts)
		local child = element:getFirstChild()
		local visited = 0
		while child ~= nil and #parts < 24 and visited < 64 do
			visited = visited + 1
			if child.menuName ~= nil then
				parts[#parts + 1] = tostring(child.menuName) .. (depth > 1 and ("@" .. depth) or "")
			elseif depth < 4 and child.getFirstChild ~= nil then
				collect(child, depth + 1, parts)
			end
			child = child:getNextSibling()
		end
	end
	for i = 1, #rootNames do
		local root = LUI.roots[rootNames[i]]
		if root ~= nil and root.getFirstChild ~= nil then
			local parts = {}
			collect(root, 1, parts)
			out[#out + 1] = rootNames[i] .. "[" .. table.concat(parts, ",") .. "]"
		end
	end
	return table.concat(out, " ")
end
IX.menuStack = menuStack
-- The menus whose caller is worth a stack trace: the ones that end up on top of each other.
-- The trace dump is opt-in (`set ui_menutrace 1`): it used to be on for every one of these
-- menus and the log filled with "stack traceback" blocks that read like Lua errors.
local menuTraceCallers = {MainMenu=true, MainLobby=true, ErrorPopup=true, UNCOnline=true, UNCOnlineCheck=true}
local function callerTrace()
	local ok, value = pcall(UIExpression.DvarString, nil, "ui_menutrace")
	return ok and value ~= nil and value ~= "" and value ~= "0"
end
local function menuTrace(what, name)
	if IX.menuTraceLines >= 400 then return end
	IX.menuTraceLines = IX.menuTraceLines + 1
	local line = "menus: " .. what .. "; now " .. menuStack()
	if name ~= nil and menuTraceCallers[name] and callerTrace() and debug ~= nil and debug.traceback ~= nil then
		local ok, trace = pcall(debug.traceback, "", 3)
		if ok and trace ~= nil then line = line .. "\n" .. tostring(trace) end
	end
	log(line)
end
IX.menuTrace = menuTrace
-- NOT RETAIL (2026-12-14): telas que nunca podem aparecer duas vezes na mesma pilha. O log de
-- uma sessao normal mostrou [MainLobby@2,MainLobby@2,Barracks@2,Barracks@2] e depois
-- [MainMenu@2,MainMenu@2]: com duas telas iguais no root o goBack fecha a de baixo, o MainMenu
-- recriado por cima e o input se perde -- a interface inteira para de responder. Sempre que uma
-- dessas telas abre, as copias antigas saem; so' a nova fica.
IX.UNIQUE_SCREENS = {MainLobby = true, CRCareer = true, EmblemBackgroundSelector = true,
	CODTv = true, Barracks = true, UNCStatSummary = true}
IX.closeOldScreens = function(opened, name, controller)
	if opened == nil or name == nil then return end
	name = tostring(name)
	if type(IX.UNIQUE_SCREENS) ~= "table" or not IX.UNIQUE_SCREENS[name] then return end
	local parent = nil
	pcall(function() parent = opened:getParent() end)
	if parent == nil or type(parent.getFirstChild) ~= "function" then return end
	local closed = 0
	local child = parent:getFirstChild()
	while child ~= nil do
		local nextChild = child:getNextSibling()
		if child ~= opened and tostring(child.menuName) == name then
			pcall(function() child:close() end)
			closed = closed + 1
		end
		child = nextChild
	end
	if closed > 0 then
		menuTrace("an old " .. name .. " was still open; it is closed (only one stays)", nil)
	end
end
if CoD.Menu ~= nil and not IX.menuTraceInstalled then
	IX.menuTraceInstalled = true
	local function nameOf(menu) return tostring(menu and menu.menuName) end
	local function attached(menu)
		if menu == nil or menu.getParent == nil then return "nil" end
		return menu:getParent() ~= nil and "attached" or "DETACHED"
	end
	local openMenu = CoD.Menu.openMenu
	if openMenu ~= nil then
		CoD.Menu.openMenu = function(menu, name, controller, ...)
			local opened = openMenu(menu, name, controller, ...)
			menuTrace("openMenu " .. tostring(name) .. " from " .. nameOf(menu) .. " (" .. attached(menu) .. ")"
				.. (opened == nil and " -> nil" or ""), name)
			IX.closeOldScreens(opened, name, controller)
			-- O openMenu REESCREVE previousMenuName depois da montagem (a montagem roda dentro do
			-- createMenu): no Career o valor voltava e o goBack do stock recriava o menu anterior por
			-- cima do que ja' estava na pilha ([MainLobby@2,MainLobby@2] no log). O Career sai pelo
			-- nosso careerBack, sem recriar nada.
			if opened ~= nil and tostring(name) == "CRCareer" then
				pcall(function()
					opened.previousMenuName = nil
					opened.previousUserData = nil
				end)
			end
			-- O seletor do SHOWCASE abre FECHANDO o CRCareer: ao abrir qualquer tela do Career, as
			-- telas de tras ficam escondidas e sem input. So' dentro da sessao do Career: o mesmo
			-- seletor aberto pelo BARRACKS nao pode esconder a LOBBY LIST nem fechar o Barracks.
			if opened ~= nil and type(IX.CAREER_SCREENS) == "table" and IX.CAREER_SCREENS[tostring(name)] then
				if IX.careerSession == true or tostring(name) == "CRCareer" or tostring(name) == "UNCStatSummary" then
					IX.careerSession = true
					if type(IX.hideMenusBehindCareer) == "function" then
						IX.hideMenusBehindCareer(opened)
					end
				end
			end
			return opened
		end
	end
	local openPopup = CoD.Menu.openPopup
	if openPopup ~= nil then
		CoD.Menu.openPopup = function(menu, name, controller, ...)
			local popup = openPopup(menu, name, controller, ...)
			menuTrace("openPopup " .. tostring(name) .. " from " .. nameOf(menu) .. " (" .. attached(menu) .. ")"
				.. (popup == nil and " -> nil" or ""), name)
			IX.closeOldScreens(popup, name, controller)
			-- An error popup is up until it closes: the ONLINE lobby waits for it (see IX.afterErrorPopup).
			if name == "ErrorPopup" and popup ~= nil then IX.errorPopup = popup end
			return popup
		end
	end
	local goBack = CoD.Menu.goBack
	if goBack ~= nil then
		CoD.Menu.goBack = function(menu, controller, ...)
			local before = nameOf(menu) .. " (" .. attached(menu) .. ")"
			-- NOT RETAIL (2026-12-14): um menu que JA' saiu da arvore (o seletor de calling card que o
			-- SetBackgroundID fecha antes do goBack dele; o EmblemEditor que o seletor de icones fecha)
			-- chega em returnToPreviousMenu com previousMenuName setado. La' o stock faz
			-- `local parent = menu:getParent()` e `parent:addElement(...)`: com parent nil isso estoura
			-- ("attempt to index a nil value", o erro que o log mostrou) e o resto da funcao nao roda --
			-- inclusive `CoD.Mouse.SetCursorState(CURSOR_NORMAL)` e `CoD.Mouse.Reset = true`, entao o
			-- ponteiro ficava preso/errado. Sem pai nao ha' menu anterior para recriar: devolve o cursor
			-- como o stock faria no fim e sai.
			local parent = nil
			if menu ~= nil then pcall(function() parent = menu:getParent() end) end
			if menu ~= nil and parent == nil then
				menuTrace("goBack on " .. before .. " sem pai; o cursor volta ao normal", nil)
				pcall(function()
					if CoD.useMouse and CoD.Mouse ~= nil and CoD.Mouse.MaterialsRegistered then
						CoD.Mouse.SetCursorState(CoD.Mouse.CURSOR_NORMAL)
						CoD.Mouse.Reset = true
					end
				end)
				pcall(function() menu:close() end)
				return
			end
			local results = {goBack(menu, controller, ...)}
			menuTrace("goBack from " .. before, nil)
			return unpack(results)
		end
	end
	local close = CoD.Menu.close
	if close ~= nil then
		CoD.Menu.close = function(menu, ...)
			local name = menu and menu.menuName
			local results = {close(menu, ...)}
			if name ~= nil then menuTrace("close " .. tostring(name), nil) end
			-- O Career fechado por qualquer caminho (o nosso back, o stock, a recriacao do seletor)
			-- devolve as telas que ele escondeu e a LOBBY LIST. Sem isso, um fechamento por fora do
			-- nosso handler deixava a LOBBY LIST/menus com alpha 0 e a proxima abertura empilhava
			-- outra tela por cima dos paineis do Career.
			if name ~= nil and type(IX.CAREER_SCREENS) == "table" and IX.CAREER_SCREENS[tostring(name)] then
				if IX.careerMenu == menu then IX.careerMenu = nil end
				if (name == "CRCareer" or name == "UNCStatSummary") and type(IX.restoreCareerLobbyList) == "function" then
					IX.restoreCareerLobbyList()
				end
				-- So' devolve as telas de tras quando nenhuma outra tela do Career ficou aberta (o
				-- seletor fecha o CRCareer, mas o seletor continua na frente).
				if type(IX.refreshCareerBackdrop) == "function" then
					IX.refreshCareerBackdrop(IX.careerRoot)
				end
			end
			-- The error popup is gone: open the ONLINE lobby that waited for it (after a failed join).
			if name == "ErrorPopup" and IX.errorPopup == menu then
				IX.errorPopup = nil
				local after = IX.afterErrorPopup
				IX.afterErrorPopup = nil
				if after ~= nil then
					menuTrace("ONLINE: the error popup closed; opening the ONLINE lobby now", nil)
					local ok, err = pcall(after)
					if not ok then log("ONLINE after the error popup: " .. tostring(err)) end
				end
			end
			return unpack(results)
		end
	end
	-- NOT RETAIL (2026-12-08): FRIENDS from the lobby. The event opens LUI.createMenu.FriendsList
	-- (which has a local fallback further down, so it always opens) and, when the stock
	-- addFriendsButton left no prompt at all, the prompt is added here -- an alt2/F prompt that
	-- dispatches the same event the stock lobby already knows.
-- NOT RETAIL (2026-12-15): FRIENDS is turned off everywhere (the user's request): no lobby prompt, no stock
-- friendsButton (CoD.Menu.addFriendsButton only leaves a do-nothing stand-in, below), and the F key's
-- CoD.Lobby.ButtonPromptFriendsMenu does nothing. Set this to false to bring it back.
IX.friendsDisabled = true
IX.ensureFriendsPrompt = function(menu, controller)
	if IX.friendsDisabled then return end
	if menu == nil or type(menu.registerEventHandler) ~= "function" then return end
	if not menu.uncFriendsPromptAdded then
		menu.uncFriendsPromptAdded = true
		menu:registerEventHandler("button_prompt_friends", function(m, e)
			local target = (e and e.controller) or controller or m.controller
			local ok, err = pcall(function() m:openPopup("FriendsList", target) end)
			if not ok then log("FRIENDS: the list did not open (" .. tostring(err) .. ")") end
			return true
		end)
	end
	local function removeOurs()
		local prompt = menu.uncFriendsPrompt
		if prompt == nil then return end
		menu.uncFriendsPrompt = nil
		pcall(function() if prompt.close ~= nil then prompt:close() end end)
	end
	-- Um botao de amigos de verdade ja' traz o proprio prompt: nesse caso o nosso sai, para a barra
	-- nunca mostrar FRIENDS duas vezes. O stand-in (friendsStandIn) nao conta como botao de verdade.
	local function sync()
		local current = menu.friendsButton
		if current ~= nil and not current.uncFriendsStandIn then
			removeOurs()
			return true
		end
		if menu.uncFriendsPrompt ~= nil then return true end
		if type(menu.addRightButtonPrompt) ~= "function" or CoD.ButtonPrompt == nil or CoD.ButtonPrompt.new == nil then return false end
		local ok, prompt = pcall(CoD.ButtonPrompt.new, "alt2", Engine.Localize("MENU_TAB_FRIENDS_CAPS"),
			menu, "button_prompt_friends", false, nil, false, nil, "F")
		if not ok or prompt == nil or not pcall(function() menu:addRightButtonPrompt(prompt) end) then return false end
		menu.uncFriendsPrompt = prompt
		log("FRIENDS: prompt added to " .. tostring(menu.menuName))
		return true
	end
	if sync() then return end
	if menu.uncFriendsPromptTimer ~= nil or type(LUI.UITimer) ~= "function" or type(menu.addElement) ~= "function" then return end
	-- O prompt stock entra depois de o menu popular: o timer tenta de novo, poucas vezes, e sai assim
	-- que o prompt existe (o nosso ou o stock).
	local timer = nil
	local ok = pcall(function() timer = LUI.UITimer.new(500, "unc_friends_prompt_check", true, menu) end)
	if not ok or timer == nil then return end
	menu.uncFriendsPromptTimer = timer
	menu.uncFriendsPromptCheck = 0
	menu:registerEventHandler("unc_friends_prompt_check", function()
		menu.uncFriendsPromptCheck = menu.uncFriendsPromptCheck + 1
		local settled = sync() and (menu.uncFriendsPrompt ~= nil or menu.friendsButton ~= nil)
		if not settled and menu.uncFriendsPromptCheck < 4 then return true end
		pcall(function() menu.uncFriendsPromptTimer:close() end)
		menu.uncFriendsPromptTimer = nil
		return true
	end)
	menu:addElement(timer)
end

	-- After a failed join the stock MainLobby's button-prompt update (proto 5a20c464: removeBackButton, then
	-- joinButton / friendsButton / partyPrivacyButton :close(), then add*Button) found no friendsButton and
	-- stopped on "attempt to index a nil value"; the ONLINE lobby never opened and the UNC ONLINE screen
	-- showed over the main menu instead. In that state the stock addFriendsButton leaves friendsButton nil
	-- too, and the update later calls friendsButton:disable() (pc 48-51). So a MainLobby always has one:
	-- before the update (removeBackButton, its first call) and after each addFriendsButton, a bare element
	-- whose close / disable / enable do nothing stands in when the stock code made none.
	local function friendsStandIn(menu, where, anyMenu)
		if menu == nil or menu.friendsButton ~= nil or (menu.menuName ~= "MainLobby" and not anyMenu) then return end
		local standIn = LUI.UIElement.new()
		if standIn.disable == nil then standIn.disable = function() end end
		if standIn.enable == nil then standIn.enable = function() end end
		-- NOT RETAIL (2026-12-08): o stand-in nao e' um prompt de verdade; IX.ensureFriendsPrompt
		-- reconhece a marca e poe o prompt FRIENDS de fato na barra.
		standIn.uncFriendsStandIn = true
		menu.friendsButton = standIn
		menuTrace(tostring(menu.menuName) .. " had no friendsButton " .. where .. "; a stand-in takes its place", nil)
	end
	local removeBackButton = CoD.Menu.removeBackButton
	if removeBackButton ~= nil then
		CoD.Menu.removeBackButton = function(menu, ...)
			friendsStandIn(menu, "before its button prompts update")
			return removeBackButton(menu, ...)
		end
	end
	local addFriendsButton = CoD.Menu.addFriendsButton
	if addFriendsButton ~= nil then
		CoD.Menu.addFriendsButton = function(menu, ...)
			-- FRIENDS off (IX.friendsDisabled): no stock button, only the stand-in its later updates expect.
			if IX.friendsDisabled then
				friendsStandIn(menu, "instead of addFriendsButton (FRIENDS is off)", true)
				return
			end
			local results = {addFriendsButton(menu, ...)}
			friendsStandIn(menu, "after addFriendsButton")
			return unpack(results)
		end
	end
	-- The update itself (found by its proto hash; retail Lua carries no names). Something inside it clears
	-- the stand-in again before friendsButton:disable() (zm_20261112_162821_d1cd.log), so it runs under
	-- pcall: when it fails, the lobby keeps the prompts it already added (Back and the rest come before
	-- that call) instead of the whole ONLINE lobby failing to open.
	local function wrapPromptUpdate(tbl, tblName)
		if tbl == nil or T6Index.ProtoHash == nil then return false end
		for key, value in pairs(tbl) do
			if type(value) == "function" and T6Index.ProtoHash(value) == "5a20c464" then
				local update = value
				local name = tblName .. "." .. tostring(key)
				tbl[key] = function(menu, ...)
					friendsStandIn(menu, "before " .. name)
					local results = {pcall(update, menu, ...)}
					if results[1] then return unpack(results, 2) end
					menuTrace(name .. " failed (" .. tostring(results[2]) .. "); the lobby keeps the prompts it has", nil)
				end
				log("menus: wrapped " .. name .. " (proto 5a20c464, the MainLobby button prompts update)")
				return true
			end
		end
		return false
	end
	if not wrapPromptUpdate(CoD.MainLobby, "CoD.MainLobby") and not wrapPromptUpdate(CoD.Menu, "CoD.Menu") then
		log("menus: the MainLobby button prompts update (proto 5a20c464) is not in CoD.MainLobby or CoD.Menu")
	end
	-- The main menu is created by the engine (UI_SetActiveMenu), not by openMenu: log each one, with its caller.
	local createMainMenu = LUI.createMenu.MainMenu
	if createMainMenu ~= nil then
		LUI.createMenu.MainMenu = function(controller, ...)
			local menu = createMainMenu(controller, ...)
			menuTrace("MainMenu created (controller " .. tostring(controller) .. ", onlineChecked "
				.. tostring(IX.onlineChecked) .. ", checkProceed " .. tostring(IX.checkProceed ~= nil) .. ")", "MainMenu")
			return menu
		end
	end
end

local function label(parent,x,y,w,h,value)
	local t=LUI.UIText.new({leftAnchor=true,rightAnchor=false,left=x,right=x+w,topAnchor=true,bottomAnchor=false,top=y,bottom=y+h,font=CoD.fonts.Default})
	t:setAlignment(LUI.Alignment.Left);t:setText(value);parent:addElement(t);return t
end

local function tint(element, color, alpha)
	element:setRGB(color[1], color[2], color[3])
	element:setAlpha(alpha or 1)
end

local function cut(text, n)
	if string.len(text) <= n then return text end
	return string.sub(text, 1, n - 3) .. "..."
end

local modeNames={tdm="Team Deathmatch",dm="Free-for-All",dom="Domination",sd="Search & Destroy",dem="Demolition",ctf="Capture the Flag",conf="Kill Confirmed",koth="Hardpoint",gun="Gun Game",hq="Headquarters",oneflag="One Flag CTF",sas="Sticks and Stones",shrp="Sharpshooter",oic="One in the Chamber",zclassic="Tranzit",zstandard="Survival",zgrief="Grief",zcleansed="Turned"}
local platNames={pc="PC",switch="Switch",android="Android",nx="Switch/Android",wiiu="Wii U",ps3="PS3",xbox="Xbox 360"}
local function mapText(s)
	if s.map=="" then return "Unknown map" end
	local text=s.map
	if CoD.mapsTable and UIExpression and type(UIExpression.TableLookup)=="function" then
		local ok,key=pcall(UIExpression.TableLookup,nil,CoD.mapsTable,0,s.map,3)
		if ok and type(key)=="string" and key~="" then
			local found,localized=pcall(Engine.Localize,key)
			if found and type(localized)=="string" and localized~="" and localized~=key then text=localized end
		end
	end
	return text
end
local function modeText(s) if s.mode=="" then return "Unknown game mode" end return modeNames[s.mode] or string.upper(s.mode) end
local function playerText(s) return s.count.."/"..s.maxplayers end
local phaseText={wait="Waiting for players",ready="All players ready",start="Starting match",play="Match in progress",["return"]="Returning to lobby"}
local function stateText(s) return phaseText[s.phase] or (s.state=="match" and "Match in progress" or "Waiting for players") end
local function stateShort(s)
	return ({wait="LOBBY",ready="READY",start="START",play="MATCH",["return"]="RETURN"})[s.phase] or (s.state=="match" and "MATCH" or "LOBBY")
end
local function pingText(s) if s.ping>=0 then return tostring(s.ping).." ms" end return "--" end
local function pingReport(s)
	if s and s.ping and s.ping>=0 then return tostring(s.ping).." ms" end
	return "N/A"
end
local function pingColor(s)
	if not s or not s.ping or s.ping<0 then return GREY end
	return s.ping<80 and GREEN or (s.ping<150 and YELLOW or RED)
end
local function platText(s) return platNames[s.plat] or (s.plat~="" and string.upper(s.plat) or "") end
local function isFull(s) return s.maxplayers>0 and s.count>=s.maxplayers end
local function indexer() return UIExpression.DvarString(nil,"net_index") or "" end
local function onConsole() return (UIExpression.DvarString(nil,"net_index_platform") or "pc")~="pc" end

-- One line about a lobby: the browser's detail line and the simple list's hint.
local function detailText(s)
	local parts={s.host,mapText(s),modeText(s),playerText(s)..(isFull(s) and " (full)" or ""),stateText(s)}
	if platText(s)~="" then parts[#parts+1]=platText(s) end
	if s.lock then parts[#parts+1]="Private: needs a PIN" end
	if s.mod~="" then parts[#parts+1]="Mod "..s.mod elseif s.modded then parts[#parts+1]="Modded (server scripts)" end
	parts[#parts+1]="Ping "..pingReport(s)
	return table.concat(parts," | ")
end

-- Rows keep their token across refreshes, so the selection follows the server.
local tokens={};local nextToken=0
local function tokenFor(id) local t=tokens[id];if t==nil then t=nextToken;nextToken=nextToken+1;tokens[id]=t end;return t end
local function snapshot()
	local servers={}
	for i=1,T6Index.Count() do
		local id,name,map,gametype,players,maxPlayers,state,ping,nat,mod,lock,plat,phase,pingRoute,matchmaking,revision,location,group,modded=T6Index.Entry(i)
		if id~=nil then
			-- Older indexers drop additive keys. Script hosts also carry a visible
			-- wire suffix; render it once as the normal badge/detail/filter state.
			-- Required-asset hosts keep their real name, including a genuine suffix.
			local legacyModded=(mod or "")=="" and string.sub(name or "",-9)==" [MODDED]"
			if legacyModded then name=string.sub(name,1,-10) end
			servers[#servers+1]={token=tokenFor(id),epoch=1,id=id,host=name,map=map,mode=gametype,count=tonumber(players) or 0,
				maxplayers=tonumber(maxPlayers) or 0,state=state,ping=tonumber(ping) or -1,nat=nat or "",mod=mod or "",
				lock=lock=="1",plat=plat or "",phase=phase or "",pingViaUnc=pingRoute=="unc",matchmaking=matchmaking or "",
                revision=revision or "",location=location or "",group=group or "",modded=modded=="1" or legacyModded or (mod or "")~=""}
		end
	end
	return servers
end
local function hiddenByFilters(s)
	local f=IX.filters
	return (f.full and isFull(s)) or (f.private and s.lock) or (f.mod and s.modded) or (f.match and s.state=="match")
end
local function filtersOn() local f=IX.filters return f.full or f.private or f.mod or f.match end

-- ---------------------------------------------------------------------------------------------------------
-- Small windows (CoD.Menu.NewSmallPopup, as ErrorPopup sizes it): a title, lines of text, then buttons.
-- ---------------------------------------------------------------------------------------------------------
local function popupText(menu, top, big)
	local font, size = CoD.fonts.Default, CoD.textSize.Default
	if big then font, size = CoD.fonts.Big, CoD.textSize.Big end
	local text = LUI.UIText.new()
	text:setLeftRight(true, true, 0, 0)
	text:setTopBottom(true, false, top, top + size)
	text:setFont(font)
	text:setAlignment(LUI.Alignment.Left)
	text:setText("")
	menu:addElement(text)
	return text
end
local function contentHeight(lines, bigLines)
	return CoD.textSize.Big * (bigLines + 1) + CoD.textSize.Default * lines + 10 * (lines + bigLines + 1)
end
local function newPopup(name, controller, title, buttonCount, height)
	local listHeight = CoD.CoD9Button.Height * buttonCount + 10 + 10 * buttonCount
	local menu = CoD.Menu.NewSmallPopup(name, nil, nil, CoD.Menu.SmallPopupWidth, height + listHeight + CoD.ButtonPrompt.Height)
	menu:setOwner(controller)
	menu.controller = controller
	menu:addSelectButton()
	menu:addBackButton()
	menu.title = popupText(menu, 0, true)
	menu.title:setText(title)
	if buttonCount > 0 then
		menu.buttonList = CoD.ButtonList.new({leftAnchor = true, rightAnchor = true, left = 0, right = 0,
			topAnchor = false, bottomAnchor = true, top = -CoD.ButtonPrompt.Height - listHeight, bottom = -CoD.ButtonPrompt.Height})
		menu:addElement(menu.buttonList)
	end
	return menu
end
local function addAction(menu, text, eventName, handler)
	local button = menu.buttonList:addButton(text)
	button:setActionEventName(eventName)
	menu:registerEventHandler(eventName, handler)
	return button
end
local function closePopup(menu, controller)
	T6Index.TextEnd()
	CoD.Menu.goBack(menu, controller or menu.controller)
	return true
end
local function setLabel(button, text)
	if button ~= nil and button.setLabel ~= nil then button:setLabel(text) end
end

-- NOT RETAIL: ranks, prestige and leaderboards wait for the server's rank system. Every option that
-- would read them opens this notice instead (the Barracks cards and the prestige popup).
LUI.createMenu.UncComingSoon = function(controller, data)
	local menu = newPopup("UncComingSoon", controller, (data and data.title) or "EM BREVE", 1, contentHeight(3, 1))
	local text = popupText(menu, CoD.textSize.Big + 20, false)
	text:setText((data and data.message) or "")
	addAction(menu, "OK", "unc_coming_soon_ok", function(m, e) return closePopup(m, e.controller) end)
	menu:registerEventHandler("button_prompt_back", function(m, e) return closePopup(m, e.controller) end)
	return menu
end

IX.showComingSoon = function(menu, controller)
	local ok, err = pcall(function()
		menu:openPopup("UncComingSoon", controller, {
			title = "EM BREVE",
			message = "O sistema de ranks e prestigio ainda nao esta pronto no servidor.\nSera adicionado em futuros updates."
		})
	end)
	if not ok then log("COMING SOON: " .. tostring(err)) end
end

-- NOT RETAIL: the Barracks prestige reset reads nothing from the Live services, so it works from the
-- local profile instead of the EM BREVE notice: T6Index.Prestige over the local DDL. The stock
-- ConfirmPrestige popup asks CoD.CanRankUp/CoD.PrestigeAvail and then runs "exec mp/prestige_reset.cfg";
-- both answer from T6Index.Progress while a Barracks we opened is up.
IX.uncBarracksLocalInstalled = nil
IX.uncBarracksMenu = nil
IX.uncBarracksOpening = nil

-- Unlock All is the UNC LOBBY's UNLOCK ALL (LOBBYUNLOCK-20261215): the host turns it on for the whole lobby,
-- which then counts as modded. There is no console command for it.

IX.installBarracksLocal = function()
	if IX.uncBarracksLocalInstalled then return end
	local barracks = CoD.Barracks
	if type(barracks) ~= "table" or type(T6Index.Progress) ~= "function" then return end
	IX.uncBarracksLocalInstalled = true
	local function open()
		if IX.uncBarracksOpening then return true end
		local menu = IX.uncBarracksMenu
		return menu ~= nil and menu.getParent ~= nil and menu:getParent() ~= nil
	end
	local canRankUp, prestigeAvail = CoD.CanRankUp, CoD.PrestigeAvail
	local execNow = Engine.ExecNow
	Engine.ExecNow = function(controller, command, ...)
		if open() and command == "exec mp/prestige_reset.cfg" and type(T6Index.Prestige) == "function" then
			log("BARRACKS: prestige reset -> local profile")
			T6Index.Prestige()
			return
		end
		return execNow(controller, command, ...)
	end
	CoD.CanRankUp = function(controller)
		if open() then return T6Index.Progress() ~= nil end
		if canRankUp ~= nil then return canRankUp(controller) end
	end
	CoD.PrestigeAvail = function(controller)
		if open() then
			local _, _, _, eligible = T6Index.Progress()
			return eligible == true
		end
		if prestigeAvail ~= nil then return prestigeAvail(controller) end
		return false
	end
	log("BARRACKS: local prestige installed")
end


-- ---------------------------------------------------------------------------------------------------------
-- As estatisticas do perfil: a tabela que Engine.GetPlayerStats devolve (o retail le assim em
-- CoD.CommonChallengeType.AddItems).
IX.emblemProfileStats = function(controller)
	if type(Engine.GetPlayerStats) ~= "function" then return nil end
	local ok, stats = pcall(Engine.GetPlayerStats, controller or 0)
	if not ok or stats == nil then return nil end
	return stats.PlayerStatsList
end

-- O valor da estatistica de um desafio. O nome no perfil pode vir sem o grupo ("kills") ou com ele
-- ("killstreak_kills"), entao as duas formas sao tentadas.
IX.emblemStatValue = function(controller, info, list)
	list = list or IX.emblemProfileStats(controller)
	if list == nil or info == nil then return nil end
	local stat = tostring(info.stat or "")
	local group = tostring(info.group or "")
	local names = {stat, group .. "_" .. stat, group .. stat}
	if group == "" then names = {stat} end
	for i = 1, #names do
		local name = names[i]
		-- O perfil mistura maiusculas e minusculas ("RANKXP" e "kills"), entao as tres formas
		-- sao tentadas.
		local slot = list[name] or list[string.upper(name)] or list[string.lower(name)]
		if slot ~= nil and slot.StatValue ~= nil then
			local ok, value = pcall(slot.StatValue.get, slot.StatValue)
			if ok and tonumber(value) ~= nil then return tonumber(value), name end
		end
	end
	return nil
end

-- UNC example: player-cards/editor.lua

-- NOT RETAIL (2026-12-04): the profile-shot CODTv opens offline. createMenu.CODTv ends on
-- Engine.Exec(controller, "fileshareGetSlots") and builds nothing until it receives the Lua event
-- "fileshare_slots_available" (codtv.lua:2454, :2516); this client has no fileshare command, so the
-- screen stayed on its loader and the profile-shot button of CAREER went nowhere. The engine side now
-- answers GetCodtvRoot/GetCodtvContent with an empty root folder (lui_cod_functions_mp.cpp), so answer
-- the request here, once, right after the menu registers its handler.
local createCodTv = LUI.createMenu.CODTv
if createCodTv ~= nil then
	LUI.createMenu.CODTv = function(controller)
		local menu = createCodTv(controller)
		if menu ~= nil and type(menu.processEvent) == "function" then
			menu:processEvent({ name = "fileshare_slots_available", controller = controller, valid = true })
			log("CODTV: fileshare_slots_available -> tela stock")
			if type(IX.attachLocalFilmsToCodtv) == "function" then
				local okFilms, errFilms = pcall(IX.attachLocalFilmsToCodtv, menu, controller)
				if not okFilms then log("CODTV: local films: " .. tostring(errFilms)) end
			end
		else
			log("CODTV: menu sem processEvent")
		end
		return menu
	end
else
	log("CODTV: createMenu.CODTv ainda nao existe no inject")
end

IX.installBarracksGuards = function(menu, controller)
	if menu.uncRanksGuarded then return end
	menu.uncRanksGuarded = true
	log("BARRACKS: rank/prestige guard on " .. tostring(menu.menuName))
	local function notice(m, event)
		log("BARRACKS: rank/prestige option -> EM BREVE")
		IX.showComingSoon(m, (event and event.controller) or controller)
		return true
	end
	menu:registerEventHandler("open_prestige_awards", notice)
	menu:registerEventHandler("open_leaderboard", notice)
	menu:registerEventHandler("open_challenges_menu", function(m, event)
		local name = event and event.button and event.button.menuName
		if name == "ChallengesPrestige" then return notice(m, event) end
		if type(CoD.Barracks) == "table" and type(CoD.Barracks.OpenChallengesMenu) == "function" then
			return CoD.Barracks.OpenChallengesMenu(m, event)
		end
		log("BARRACKS: no OpenChallengesMenu for " .. tostring(name))
		return true
	end)
end

-- NOT RETAIL: every stock BARRACKS button (MainLobby, PublicGameLobby, PrivateGameLobby) opens through
-- CoD.MainLobby.OpenBarracks, which is gated by CoD.MainLobby.OnlinePlayAvailable: it needs the Live
-- sign-in UNC does not have, so the click did nothing. Open the stock Barracks popup directly; its data
-- comes from the local seams. The lobby needs no other state, so one handler fits all of them.
--
-- UNC example: leaderboards/boards.lua

IX.guardBarracksButton = function(menu, controller)
	if menu.uncBarracksGuarded then return end
	menu.uncBarracksGuarded = true
	log("BARRACKS: open_barracks guard on " .. tostring(menu.menuName))
	menu:registerEventHandler("open_barracks", function(m, event)
		local c = (event and event.controller) or controller
		log("BARRACKS: open_barracks pressed on " .. tostring(m.menuName))
		if CoD.isZombie and not IX.openLeaderboards then return true end
		pcall(Engine.Exec, c, "party_setHostUIString MENU_VIEWING_PLAYERCARD")
		if CoD.isZombie then
			local screen, err
			local ok = pcall(function() screen = IX.openLeaderboards(m, c) end)
			if not ok then log("LEADERBOARDS: ZM ERROR " .. tostring(err)) end
			if screen ~= nil then IX.uncBarracksMenu = screen end
			return true
		end
		IX.installBarracksLocal()
		IX.uncBarracksOpening = true
		local popup
		-- NOT RETAIL (2026-12-12): the stock menu failed with "attempt to index a nil value" without
		-- saying where. The error goes out with its traceback so the next break points at the line.
		local ok, err = xpcall(function() popup = m:openPopup("Barracks", c) end, function(message)
			local trace = ""
			if type(debug) == "table" and type(debug.traceback) == "function" then
				local tok, value = pcall(debug.traceback, "", 2)
				if tok then trace = tostring(value) end
			end
			return tostring(message) .. " | " .. string.gsub(trace, "[\r\n]+", " | ")
		end)
		IX.uncBarracksOpening = nil
		if not ok then log("BARRACKS: ERROR " .. tostring(err)) else log("BARRACKS: open -> " .. (popup ~= nil and "opened" or "nil")) end
		if popup ~= nil then
			IX.uncBarracksMenu = popup
		end
		return true
	end)
end

-- The lobby's settings as the list shows them (T6Index.Lobby): kind, name, net_index_name, PIN.
local function lobbyState()
	local kind, name, custom, pin = T6Index.Lobby()
	return tonumber(kind) or 0, name or "", custom or "", pin or ""
end

-- ---------------------------------------------------------------------------------------------------------
-- The PIN window. IX.pinJob = {mode = "host"} picks this lobby's PIN; {mode = "join", id = ..., text = ...}
-- joins that private lobby with it. Up / down change the chosen digit, left / right choose it (the D-pad,
-- the stick or the arrow keys); the digit keys type it.
-- ---------------------------------------------------------------------------------------------------------
LUI.createMenu[pinIdentity] = function(controller)
	local job = IX.pinJob or {mode = "host"}
	local joining = job.mode == "join"
	local menu = newPopup(pinIdentity, controller, joining and "UNC / PRIVATE LOBBY" or "UNC / LOBBY PIN", 0, contentHeight(3, 1) + 10)
	local y = CoD.textSize.Big + 10
	menu.status = popupText(menu, y, false)
	menu.status:setText(job.text or (joining and "Enter this lobby's PIN." or "Players need this PIN to join."))
	if job.text ~= nil and job.text ~= "" and string.find(job.text, "rong", 1, true) ~= nil then tint(menu.status, ORANGE) end
	y = y + CoD.textSize.Default + 10
	local start = job.pin or (joining and "0000" or T6Index.RandomPin())
	menu.digits, menu.cells, menu.slot = {}, {}, 1
	for i = 1, 4 do
		menu.digits[i] = tonumber(string.sub(start, i, i)) or 0
		local cell = LUI.UIText.new()
		cell:setLeftRight(true, false, (i - 1) * 56, (i - 1) * 56 + 44)
		cell:setTopBottom(true, false, y, y + CoD.textSize.Big)
		cell:setFont(CoD.fonts.Big)
		cell:setAlignment(LUI.Alignment.Center)
		menu:addElement(cell)
		menu.cells[i] = cell
	end
	y = y + CoD.textSize.Big + 10
	popupText(menu, y, false):setText("Up / Down: change a digit. Left / Right: next digit.")
	y = y + CoD.textSize.Default + 10
	popupText(menu, y, false):setText(joining and "Or type the 4 digits. Select joins." or "Or type the 4 digits. Select saves.")
	local function show()
		for i = 1, 4 do
			menu.cells[i]:setText(tostring(menu.digits[i]))
			if i == menu.slot then tint(menu.cells[i], ORANGE) else tint(menu.cells[i], WHITE, 0.75) end
		end
	end
	show()
	T6Index.TextBegin(2, "", false)
	menu.typed = ""
	local function confirm(m, c)
		local pin = string.format("%d%d%d%d", m.digits[1], m.digits[2], m.digits[3], m.digits[4])
		closePopup(m, c)
		if joining then
			IX.pins[job.id] = pin
			Engine.Exec(c, "joinserver " .. job.id .. " " .. pin)
		else
			T6Index.SetLobby(nil, pin)
		end
	end
	local native = CoD.Menu.GamepadButton
	menu:registerEventHandler("gamepad_button", function(m, event)
		local b = event.button
		if b == "up" or b == "down" or b == "left" or b == "right" or b == "primary" then
			if event.down then
				if b == "up" then m.digits[m.slot] = (m.digits[m.slot] + 1) % 10
				elseif b == "down" then m.digits[m.slot] = (m.digits[m.slot] + 9) % 10
				elseif b == "left" then m.slot = m.slot > 1 and m.slot - 1 or 4
				elseif b == "right" then m.slot = m.slot < 4 and m.slot + 1 or 1
				elseif not event.buttonRepeat then confirm(m, event.controller or controller); return true end
				Engine.PlaySound("cac_grid_nav")
				show()
			end
			return true
		end
		return native(m, event)
	end)
	menu:registerEventHandler("unc_pin_tick", function(m, event)
		local typed = T6Index.Text() or ""
		if typed ~= m.typed then
			m.typed = typed
			for i = 1, string.len(typed) do m.digits[i] = tonumber(string.sub(typed, i, i)) or 0 end
			m.slot = math.min(string.len(typed) + 1, 4)
			show()
		end
		return true
	end)
	menu:addElement(LUI.UITimer.new(100, "unc_pin_tick", false, menu))
	if not joining then
		menu:addRightButtonPrompt(CoD.ButtonPrompt.new("alt1", "RANDOM", menu, "unc_pin_random", false, nil, false, nil, "R"))
		menu:registerEventHandler("unc_pin_random", function(m, event)
			local pin = T6Index.RandomPin()
			for i = 1, 4 do m.digits[i] = tonumber(string.sub(pin, i, i)) or 0 end
			show()
			return true
		end)
	end
	if onConsole() then
		menu:addRightButtonPrompt(CoD.ButtonPrompt.new("alt2", "KEYBOARD", menu, "unc_pin_keyboard", false, nil, false, nil, "K"))
		menu:registerEventHandler("unc_pin_keyboard", function(m, event)
			T6Index.TextBegin(2, "", true)
			m.typed = ""
			return true
		end)
	end
	menu:registerEventHandler("button_prompt_back", function(m, event) return closePopup(m, event.controller) end)
	return menu
end

local function openPin(parent, controller, job)
	IX.pinJob = job
	parent:openPopup(pinIdentity, controller)
end

-- ---------------------------------------------------------------------------------------------------------
-- The lobby's name (net_index_name and sv_hostname; empty: "<name>'s lobby"). The keyboard types into the
-- field while the window is open; KEYBOARD opens the on-screen one (Android, Switch).
-- ---------------------------------------------------------------------------------------------------------
LUI.createMenu[nameIdentity] = function(controller)
	local _, name, custom = lobbyState()
	local console = onConsole()
	local menu = newPopup(nameIdentity, controller, "LOBBY NAME", console and 4 or 3, contentHeight(2, 1))
	local y = CoD.textSize.Big + 10
	menu.field = popupText(menu, y, true)
	y = y + CoD.textSize.Big + 10
	popupText(menu, y, false):setText(console and "Type a name (KEYBOARD), up to 31 characters." or "Type a name, up to 31 characters.")
	y = y + CoD.textSize.Default + 10
	popupText(menu, y, false):setText("Empty: " .. (custom ~= "" and "your name's lobby." or name .. "."))
	T6Index.TextBegin(1, custom, console)
	if console then
		addAction(menu, "KEYBOARD", "unc_name_keyboard", function(m, event)
			T6Index.TextBegin(1, T6Index.Text(), true)
			return true
		end)
	end
	addAction(menu, "SAVE", "unc_name_save", function(m, event)
		T6Index.SetLobby(T6Index.Text(), nil)
		return closePopup(m, event.controller)
	end)
	addAction(menu, "USE MY NAME", "unc_name_default", function(m, event)
		T6Index.SetLobby("", nil)
		return closePopup(m, event.controller)
	end)
	addAction(menu, "CANCEL", "unc_name_cancel", function(m, event) return closePopup(m, event.controller) end)
	menu:registerEventHandler("button_prompt_back", function(m, event) return closePopup(m, event.controller) end)
	menu:registerEventHandler("unc_name_tick", function(m, event)
		m.field:setText((T6Index.Text() or "") .. "_")
		return true
	end)
	menu:addElement(LUI.UITimer.new(100, "unc_name_tick", false, menu))
	menu.buttonList:processEvent({name = "gain_focus"})
	return menu
end

-- ---------------------------------------------------------------------------------------------------------
-- UNC LOBBY: the lobby's name and who may join. IX.setup = {host = true, browser = <menu>, report = fn}
-- from HOST UNC LOBBY (HOST LOBBY then hosts it), or {host = false} from the lobby's UNC LOBBY SETTINGS
-- (the changes reach the list with the next heartbeat).
-- ---------------------------------------------------------------------------------------------------------
local hostServerLobby
LUI.createMenu[setupIdentity] = function(controller)
	local setup = IX.setup or {host = false}
	-- LOBBYUNLOCK: UNLOCK ALL is a Multiplayer line only (Zombies has nothing to unlock).
	local unlockRows = CoD.isZombie and 0 or 1
	local menu = newPopup(setupIdentity, controller, "UNC LOBBY", (setup.host and 5 or 4) + unlockRows, contentHeight(2, 0))
	local y = CoD.textSize.Big + 10
	menu.line1 = popupText(menu, y, false)
	y = y + CoD.textSize.Default + 10
	menu.line2 = popupText(menu, y, false)
	local function refresh(m)
		local _, name, _, pin = lobbyState()
		setLabel(m.nameButton, "NAME: " .. cut(name, 22))
		setLabel(m.accessButton, pin ~= "" and "ACCESS: PRIVATE" or "ACCESS: PUBLIC")
		setLabel(m.pinButton, pin ~= "" and ("PIN: " .. pin) or "PIN: NONE")
		-- LOBBYUNLOCK-20261215: everyone in this lobby gets every weapon and Create a Class; the lobby is modded.
		if m.unlockButton ~= nil then
			local okUnlock, unlockOn = pcall(T6Index.LobbyUnlockAll)
			setLabel(m.unlockButton, (okUnlock and unlockOn) and "UNLOCK ALL: ON (MODDED)" or "UNLOCK ALL: OFF")
		end
		if pin ~= "" then
			m.line1:setText("Private: listed with a lock; joining needs PIN " .. pin .. ".")
			m.line2:setText("Tell your friends the PIN.")
		else
			m.line1:setText("Public: anyone in the SERVER BROWSER can join.")
			m.line2:setText("Private lobbies stay listed, with a lock.")
		end
	end
	if setup.host then
		addAction(menu, "HOST LOBBY", "unc_setup_host", function(m, event)
			local c = event.controller or controller
			closePopup(m, c)
			if setup.browser ~= nil then hostServerLobby(setup.browser, c, setup.report or function() end) end
			return true
		end)
	end
	menu.nameButton = addAction(menu, "NAME", "unc_setup_name", function(m, event)
		m:openPopup(nameIdentity, event.controller or controller)
		return true
	end)
	menu.accessButton = addAction(menu, "ACCESS", "unc_setup_access", function(m, event)
		local _, _, _, pin = lobbyState()
		if pin ~= "" then
			T6Index.SetLobby(nil, "")
			refresh(m)
		else
			openPin(m, event.controller or controller, {mode = "host"})
		end
		return true
	end)
	menu.pinButton = addAction(menu, "PIN", "unc_setup_pin", function(m, event)
		local _, _, _, pin = lobbyState()
		openPin(m, event.controller or controller, {mode = "host", pin = pin ~= "" and pin or nil})
		return true
	end)
	-- LOBBYUNLOCK-20261215: UNLOCK ALL for the whole lobby (no progression while on). Changes before the match only.
	if not CoD.isZombie then
		menu.unlockButton = addAction(menu, "UNLOCK ALL", "unc_setup_unlock", function(m, event)
			local okUnlock, unlockOn, canChange = pcall(T6Index.LobbyUnlockAll)
			if okUnlock and canChange then
				pcall(T6Index.SetLobbyUnlockAll, not unlockOn)
			end
			refresh(m)
			return true
		end)
	end
	addAction(menu, setup.host and "CANCEL" or "DONE", "unc_setup_close", function(m, event) return closePopup(m, event.controller) end)
	menu:registerEventHandler("button_prompt_back", function(m, event) return closePopup(m, event.controller) end)
	menu:registerEventHandler("unc_setup_tick", function(m, event) refresh(m); return true end)
	menu:addElement(LUI.UITimer.new(250, "unc_setup_tick", false, menu))
	refresh(menu)
	menu.buttonList:processEvent({name = "gain_focus"})
	return menu
end

-- ---------------------------------------------------------------------------------------------------------
-- FILTERS: which lobbies the list leaves out (this run).
-- ---------------------------------------------------------------------------------------------------------
LUI.createMenu[filterIdentity] = function(controller)
	local menu = newPopup(filterIdentity, controller, "UNC / FILTERS", 6, contentHeight(1, 0))
	popupText(menu, CoD.textSize.Big + 10, false):setText("Lobbies the list leaves out.")
	local rows = {{"full", "FULL LOBBIES"}, {"private", "PRIVATE LOBBIES"}, {"mod", "MODDED LOBBIES"}, {"match", "MATCHES IN PROGRESS"}}
	local buttons = {}
	local function refresh()
		for i, row in ipairs(rows) do setLabel(buttons[i], row[2] .. ": " .. (IX.filters[row[1]] and "HIDDEN" or "SHOWN")) end
	end
	for i, row in ipairs(rows) do
		buttons[i] = addAction(menu, row[2], "unc_filter_" .. row[1], function(m, event)
			IX.filters[row[1]] = not IX.filters[row[1]]
			refresh()
			return true
		end)
	end
	addAction(menu, "SHOW ALL", "unc_filter_all", function(m, event)
		for _, row in ipairs(rows) do IX.filters[row[1]] = false end
		refresh()
		return true
	end)
	addAction(menu, "DONE", "unc_filter_done", function(m, event) return closePopup(m, event.controller) end)
	menu:registerEventHandler("button_prompt_back", function(m, event) return closePopup(m, event.controller) end)
	refresh()
	menu.buttonList:processEvent({name = "gain_focus"})
	return menu
end

-- ---------------------------------------------------------------------------------------------------------
-- CONNECTING: covers the browser while a join is on its way (T6Index.JoinBusy), so no other lobby can be
-- selected and a second select cannot start the join over (the restarts ran out its direct tries into the
-- relay). A ring of dots turns in the middle, the join's progress line is under it, Back cancels it. It
-- closes itself once the join is done (the game shows its own loading screen) or failed (the browser's
-- status line says why).
-- ---------------------------------------------------------------------------------------------------------
local SPIN_DOTS = 12
local SPIN_SIN = {0, 0.5, 0.866, 1, 0.866, 0.5, 0, -0.5, -0.866, -1, -0.866, -0.5}   -- sin(i * 30 deg); cos is 3 ahead
LUI.createMenu[connectIdentity] = function(controller)
	local menu = CoD.Menu.New(connectIdentity)
	menu:setOwner(controller)
	menu.controller = controller
	if menu.addLargePopupBackground then menu:addLargePopupBackground() end
	menu:addTitle("UNC / CONNECTING")
	menu:addBackButton()
	menu.dots = {}
	for i = 1, SPIN_DOTS do
		local x = math.floor(34 * SPIN_SIN[i] + 0.5)
		local y = math.floor(-34 * SPIN_SIN[(i + 2) % SPIN_DOTS + 1] + 0.5) - 30
		local dot = LUI.UIImage.new()
		dot:setLeftRight(false, false, x - 5, x + 5)
		dot:setTopBottom(false, false, y - 5, y + 5)
		tint(dot, WHITE, 0.15)
		menu:addElement(dot)
		menu.dots[i] = dot
	end
	menu.line = LUI.UIText.new()
	menu.line:setLeftRight(false, false, -420, 420)
	menu.line:setTopBottom(false, false, 40, 40 + CoD.textSize.Default)
	menu.line:setFont(CoD.fonts.Default)
	menu.line:setAlignment(LUI.Alignment.Center)
	menu:addElement(menu.line)
	local hint = LUI.UIText.new()
	hint:setLeftRight(false, false, -420, 420)
	hint:setTopBottom(false, false, 72, 72 + CoD.textSize.Default)
	hint:setFont(CoD.fonts.Default)
	hint:setAlignment(LUI.Alignment.Center)
	hint:setText("Back cancels the join.")
	tint(hint, GREY)
	menu:addElement(hint)
	menu.head, menu.shown, menu.idle = 1, 0, 0
	local function close(m)
		if m.ubDone then return end
		m.ubDone = true
		IX.connecting = nil
		CoD.Menu.goBack(m, m.controller)
	end
	local native = CoD.Menu.GamepadButton
	menu:registerEventHandler("gamepad_button", function(m, event)
		if event.button == "secondary" then return native(m, event) end
		return true   -- nothing else while connecting
	end)
	menu:registerEventHandler("button_prompt_back", function(m, event)
		T6Index.CancelJoin()
		close(m)
		return true
	end)
	menu:registerEventHandler("unc_connect_tick", function(m, event)
		m.head = m.head % SPIN_DOTS + 1
		for i = 1, SPIN_DOTS do
			local behind = (m.head - i) % SPIN_DOTS
			m.dots[i]:setAlpha(behind < 6 and (0.15 + 0.85 * (6 - behind) / 6) or 0.15)
		end
		local text = T6Index.JoinText() or ""
		m.line:setText(text ~= "" and cut(text, 90) or "Connecting ...")
		m.shown = m.shown + 80
		if T6Index.JoinBusy() then m.idle = 0 else m.idle = m.idle + 80 end
		-- Done or failed: a moment later (the next step of a join can take a frame to start), close.
		if m.idle >= 600 and m.shown >= 800 then close(m) end
		return true
	end)
	menu:addElement(LUI.UITimer.new(80, "unc_connect_tick", false, menu))
	return menu
end

-- The browsers' polls: a join on its way gets the CONNECTING window over the browser.
local function showConnecting(menu, controller)
	if IX.connecting or not T6Index.JoinBusy() then return end
	IX.connecting = true
	local ok, err = pcall(function() menu:openPopup(connectIdentity, controller) end)
	if not ok then IX.connecting = nil; log("CONNECTING: " .. tostring(err)) end
end

-- Host a UNC lobby: the CREATE GAME route from the main menu, listed while hosted.
-- NOT RETAIL: every route that opens the stock system-link lobby (HOST A MATCH included) clears a
-- leftover playlist, so a custom game never advertises uncMM. A Find Match host sets the flag.
IX.installPlaylistGate = function()
	local main = CoD.MainMenu
	if main == nil or type(main.OpenSystemLinkLobby) ~= "function" or main.uncPlaylistGate then return end
	main.uncPlaylistGate = true
	local stockOpen = main.OpenSystemLinkLobby
	main.OpenSystemLinkLobby = function(menu, event)
		if not IX.openingMatchmakingHost then
			Engine.SetDvar("net_matchmaking_playlist", "")
			IX.matchmakingSelection = nil
		end
		return stockOpen(menu, event)
	end
end

hostServerLobby = function(browser,controller,report,matchmaking)
	IX.installPlaylistGate()
	-- NOT RETAIL: a custom/browser host must not inherit the playlist of an earlier Find Match. With
	-- it set, the game state advertises uncMM and the in-game menus treat the match as matchmaking
	-- (CHANGE TEAM removed, teams assigned). Only a Find Match host keeps it.
	if not matchmaking then
		Engine.SetDvar("net_matchmaking_playlist","")
		IX.matchmakingSelection=nil
	end
	if indexer()=="" then report("No server indexer set (net_index): a lobby could not be listed.");return end
	-- From the ONLINE lobby (retail's MainLobby) the CREATE GAME lobby opens in its place; else from the main menu.
	local lobby=IX.onlineLobby
	local target=lobby or mainMenu
	if not target or not CoD.MainMenu or type(CoD.MainMenu.OpenSystemLinkLobby)~="function" then
		report("Open the browser from the main menu to host.");return
	end
	Engine.ExecNow(controller,"set net_index_menuhost 1\n")
	if browser~=lobby then browser:processEvent({name="button_prompt_back",controller=controller}) end
	-- From the UNC ONLINE screen (directly, or through its browser): that screen closes too.
	local online=IX.onlineMenu
	if online~=nil and online~=browser and not online.ubClosed then online:processEvent({name="button_prompt_back",controller=controller}) end
	-- OpenSystemLinkLobby saves its caller's button-list state: MainLobby keeps its list in its pane.
	if lobby~=nil and lobby.buttonList==nil then lobby.buttonList={saveState=function() end} end
	-- t6rCreate: the CREATE GAME wrapper (hks_lib_package.cpp, T.WrapCreateHandler) opens the lobby
	-- itself instead of its CREATE / JOIN window.
	local ok,err=pcall(CoD.MainMenu.OpenSystemLinkLobby,target,{name="open_system_link_lobby",controller=controller,t6rCreate=true,t6rUnc=true})
	log("HOST UNC LOBBY: lobby open "..tostring(ok))
	if not ok then
        Engine.ExecNow(controller,"set net_index_menuhost 0\nxstopallparties\n")
        Engine.SetDvar("net_matchmaking_playlist","")
        log("HOST UNC LOBBY: "..tostring(err))
    end
end

-- HOST UNC LOBBY: the UNC LOBBY window first.
local function openHostSetup(browser,controller,report)
	IX.zombieMatchmakingSelecting=false
	IX.zombieMatchmakingSelection=nil
	Engine.SetDvar("net_matchmaking_playlist", "")
	if indexer()=="" then report("No server indexer set (net_index): a lobby could not be listed.");return end
	IX.setup={host=true,browser=browser,report=report}
	browser:openPopup(setupIdentity,controller)
end

-- A private lobby: its PIN first (the one entered before, when there is one).
local function joinLobby(menu,controller,s)
	-- NOT RETAIL: joining a browser lobby is not matchmaking; a leftover playlist would keep the
	-- party lobby's team controls shut.
	if IX.matchmakingSelection==nil then Engine.SetDvar("net_matchmaking_playlist","") end
	if not s.lock then Engine.Exec(controller,"joinserver "..s.id);return end
	if IX.pins[s.id]~=nil then Engine.Exec(controller,"joinserver "..s.id.." "..IX.pins[s.id]);return end
	openPin(menu,controller,{mode="join",id=s.id,text="\""..cut(s.host,24).."\" is private: enter its PIN."})
end

-- UNC matchmaking: stock playlist screen + stock public lobby, existing indexer joins.
local matchmakingPlaylists = {
    {id="tdm", name="Team Deathmatch", initial="tdm", modes={tdm=true}, icon="playlist_tdm",
        description="Team Deathmatch. Join an available lobby or match, or host when none is available."},
    {id="ffa", name="Free For All", initial="dm", modes={dm=true}, icon="playlist_generic_01",
        description="Free For All. Every player for themselves."},
    {id="objective", name="Objective Based", initial="dom", modes={dom=true,hq=true,koth=true,sd=true,dem=true,ctf=true,conf=true}, icon="playlist_domination",
        description="Domination, Headquarters, Hardpoint, Search & Destroy, Demolition, CTF and Kill Confirmed."},
    {id="party", name="Party Modes", initial="gun", modes={gun=true,sas=true,shrp=true,oic=true,k9=true}, icon="playlist_party",
        description="Gun Game, Sticks and Stones, Sharpshooter, One in the Chamber and Project Kennel."},
}
local function matchmakingPlaylist(id)
    for _,p in ipairs(matchmakingPlaylists) do if p.id==id then return p end end
end
local function refreshMatchmakingPlaylists()
    if not T6Index.Playlist then return false end
    local incoming, seen, expectedCount, expectedRevision = {}, {}, nil, nil
    local i=1
    while not expectedCount or i<=expectedCount do
        local id,name,modes,maps,revision,count,icon=T6Index.Playlist(i)
        count=count or 4 -- compatibility with the original four-row Lua binding
        if not id or count<1 or count>32 or count~=math.floor(count) then return false end
        if expectedCount and (count~=expectedCount or revision~=expectedRevision) then return false end
        if #id>15 or id=="zm" or not string.match(id,"^[a-z][a-z0-9_]*$") or seen[id] then return false end
        expectedCount,expectedRevision=count,revision
        seen[id]=true
        local old=matchmakingPlaylist(id)
        local p={id=id,name=name,icon=icon and icon~="" and icon or old and old.icon or "playlist_generic_01",modes={},mapCSV=maps,revision=revision}
        for mode in string.gmatch(modes,"[^,]+") do p.modes[mode]=true;p.initial=p.initial or mode end
        -- Keep the ordered server roster intact through playlist selection.
        if not p.initial or type(maps)~="string" or not string.find(maps,"[^,]") then return false end
        p.description="Game modes: "..modes..". Join a lobby or match, or host when none is available."
        incoming[i]=p
        i=i+1
    end
    -- Publish only a complete, single-revision response. Remove disabled rows
    -- while preserving the table identity used by the open menu and selftests.
    for n=#matchmakingPlaylists,1,-1 do matchmakingPlaylists[n]=nil end
    for n,p in ipairs(incoming) do matchmakingPlaylists[n]=p end
    return true
end
local function matchmakingSession()
    if CoD.isZombie then
        return UIExpression.DvarString(nil,"net_matchmaking_playlist")=="zm" and {id="zm",name="ZOMBIES"} or nil
    end
    local id=UIExpression.DvarString(nil,"net_matchmaking_playlist") or ""
    if id~="" and T6Index.Playlist then
        local first,_,_,_,revision=T6Index.Playlist(1)
        if first and (not matchmakingPlaylists[1] or matchmakingPlaylists[1].revision~=revision) then refreshMatchmakingPlaylists() end
    end
    return matchmakingPlaylist(id)
end
-- The stock Zombies public lobby queries playlist metadata during creation
-- and every update. UNC's globe chooses concrete map/location/mode values,
-- so no Demonware playlist ID exists. Supply only this metadata seam while
-- retaining the stock Ready Up event, vote threshold and countdown UI.
local stockPartyIsWaiting=Engine.PartyIsWaiting
if stockPartyIsWaiting then Engine.PartyIsWaiting=function(...)
    if CoD.isZombie and matchmakingSession() then
        local phase=T6Index.LobbyStatus()
        return phase=="wait" or phase=="ready"
    end
    return stockPartyIsWaiting(...)
end end
for _,api in ipairs({Engine,UIExpression}) do
    for _,key in ipairs({"GetPlaylistID","GetPlaylistCategoryFilter"}) do
        local original=api[key]
        if original then api[key]=function(...)
            if CoD.isZombie and matchmakingSession() then
                return key=="GetPlaylistID" and 0 or "player"
            end
            return original(...)
        end end
    end
end
for _,api in ipairs({Engine,UIExpression}) do
    for _,key in ipairs({"GetPlaylistName","GetPlaylistCategoryName"}) do
        local original=api[key]
        if original then
            api[key]=function(...)
                local p=matchmakingSession()
                if p then return key=="GetPlaylistCategoryName" and "UNC MATCHMAKING LOBBY" or p.name end
                return original(...)
            end
        end
    end
end
-- A failing prompt step must not cost the lobby: Find Match on the Switch died in the stock
-- constructor ("attempt to index a nil value"). Each step says so in the log; New still fails.
if CoD.PublicGameLobby then
    for _,key in ipairs({"AddButtonPrompts","UpdateButtonPromptVisibility"}) do
        local step=CoD.PublicGameLobby[key]
        if type(step)=="function" then CoD.PublicGameLobby[key]=function(...)
            local ok,err=pcall(step,...)
            if not ok then log("PublicGameLobby."..key.." failed: "..tostring(err)) end
        end end
    end
    local stockNew=CoD.PublicGameLobby.New
    if type(stockNew)=="function" then CoD.PublicGameLobby.New=function(...)
        local ok,lobby=pcall(stockNew,...)
        if not ok then
            log("PublicGameLobby.New failed: "..tostring(lobby))
            error(lobby)
        end
        return lobby
    end end
end
if CoD.PublicGameLobby then
    local original=CoD.PublicGameLobby.MatchmakingProgress
    if original then
        CoD.PublicGameLobby.MatchmakingProgress=function(...)
            if matchmakingSession() then return end
            return original(...)
        end
    end
    local details=CoD.PublicGameLobby.AddDetailedStatusText
    if details then
        CoD.PublicGameLobby.AddDetailedStatusText=function(...)
            if matchmakingSession() then return end
            return details(...)
        end
    end
end
-- Matchmaking owns its map selection. Retail's Friends prompt (alt2/F) and
-- Zombies MAP button lead to online-party/map menus that do not apply here.
-- Guard the actual stock handlers as well as removing their visible controls,
-- so host/client input and later stock button repopulation follow the same rule.
-- NOT RETAIL (2026-12-08): the Friends prompt STAYS. Its stock screen needs a live
-- service, but LUI.createMenu.FriendsList now falls back to a local list, so the
-- prompt always has something to open (the request: the Friends screen must open).
local function restrictMatchmakingLobby(menu)
    if not matchmakingSession() or not menu then return end
    local function remove(button)
        if button and button.close then button:close() end
    end
    local body=menu.body or (menu.buttonPane and menu.buttonPane.body)
    if body then
        remove(body.changePlaylistButton)
        remove(body.changeMapButton)
        if body.setupGameFlyoutContainer then remove(body.setupGameFlyoutContainer.changeMapButton) end
        if body.buttonList and LUI.UIVerticalList and LUI.UIVerticalList.UpdateNavigation then
            LUI.UIVerticalList.UpdateNavigation(body.buttonList)
        end
    end
end
for _,entry in ipairs({
    {CoD.Menu,"addFriendsButton"},
    {CoD.Lobby,"ButtonPromptFriendsMenu"},
    {CoD.PublicGameLobby,"ChangePlaylist_Zombie"},
    {CoD.PublicGameLobby,"ChangePlaylist_LeaveLobby_Zombie"},
    {CoD.PrivateGameLobby,"OpenChangeMap"},
}) do
    local owner,key=entry[1],entry[2]
    local original=owner and owner[key]
    if type(original)=="function" then owner[key]=function(menu,...)
        if matchmakingSession() then restrictMatchmakingLobby(menu);return true end
        return original(menu,...)
    end end
end
-- NOT RETAIL (2026-12-15): FRIENDS off (IX.friendsDisabled): the F key's handler opens nothing anywhere.
if CoD.Lobby and type(CoD.Lobby.ButtonPromptFriendsMenu)=="function" then
    local friendsMenu=CoD.Lobby.ButtonPromptFriendsMenu
    CoD.Lobby.ButtonPromptFriendsMenu=function(menu,...)
        if IX.friendsDisabled then return true end
        return friendsMenu(menu,...)
    end
end
for _,name in ipairs({"PublicGameLobby","PrivateGameLobby","PrivateLocalGameLobby"}) do
    local lobby=CoD[name]
    if lobby then
        for _,key in ipairs({"PopulateButtons","PopulateButtons_Zombies","PopulateFlyoutButtons_Project_Multiplayer","UpdateButtonPaneButtonVisibility"}) do
            local original=lobby[key]
            if type(original)=="function" then lobby[key]=function(pane,...)
                local result=original(pane,...)
                restrictMatchmakingLobby(pane)
                return result
            end end
        end
    end
    local create=LUI.createMenu[name]
    if create then LUI.createMenu[name]=function(controller,...)
        local menu=create(controller,...)
        restrictMatchmakingLobby(menu)
        if matchmakingSession() and menu and menu.registerEventHandler then
            for _,event in ipairs({"change_playlist","open_change_map"}) do
                menu:registerEventHandler(event,function() return true end)
            end
        end
        if menu ~= nil and IX.ensureFriendsPrompt ~= nil then IX.ensureFriendsPrompt(menu, controller) end
        if menu ~= nil and IX.ensureLobbyListPrompt ~= nil then IX.ensureLobbyListPrompt(menu, controller) end
        return menu
    end end
end
-- End matchmaking lobby controls.

-- Integrate after matchmakingSession() and after requiring PublicGameLobby.
-- Call IX.bindMatchmakingBack(menu) on the PublicGameLobby returned from the
-- PrivateLocalGameLobby wrapper. Keep its existing title; do not addTitle again.
--
-- Native PublicGameLobby assumes a PlayerMatchPartyLobby/Demonware parent and
-- LeaveLobby1/2/3 can restart an online private party. Reuse the already-working
-- PrivateGameLobby cleanup: system-link stops all parties, resets game modes,
-- clears private session state, emits lose_host, and navigates to MainMenu.
if CoD.PublicGameLobby and CoD.PrivateGameLobby then
    local publicLeave = CoD.PublicGameLobby.LeaveLobby
    CoD.PublicGameLobby.LeaveLobby = function(menu, event)
        if not menu.uncMatchmaking and not matchmakingSession() then
            return publicLeave(menu, event)
        end
        if menu.uncMatchmakingLeaving then return true end
        menu.uncMatchmakingLeaving = true
        menu:setPreviousMenu("MainMenu")
        -- Clear the local playlist only after the stock Yes/No confirmation
        -- accepts leaving. The menu marker keeps subsequent calls scoped.
        Engine.SetDvar("net_matchmaking_playlist", "")
        Engine.SetDvar("net_index_menuhost", 0)
        IX.matchmakingSelection = nil
        return CoD.PrivateGameLobby.LeaveLobby(menu, event)
    end

    IX.bindMatchmakingBack = function(menu)
        menu.uncMatchmaking = true
        menu:setPreviousMenu("MainMenu")
        -- Stock Button_Back opens CoD.Lobby.ConfirmLeaveGameLobby. Its
        -- system-link arm directly uses the supplied handler and avoids online
        -- private-party decisions. The handler resolves our scoped LeaveLobby.
        menu:registerEventHandler("button_prompt_back", CoD.PublicGameLobby.Button_Back)
        if IX.useMatchmakingTitle ~= nil then IX.useMatchmakingTitle(menu) end
        return menu
    end
end

-- Title integration: the existing scoped title-getter wrapper should return
-- "UNC MATCHMAKING LOBBY" for GetPlaylistCategoryName, and playlist.name for
-- GetPlaylistName. Native PublicGameLobby.New/Update build and update the one
-- existing titleElement. CoD.Menu.addTitle creates a new UIText every call;
-- calling it again leaves the original element behind and overlaps the title.

-- Export the pure predicate for the offline selection tests as well as the menu.
if CoD.MapVoter and CoD.MapVoter.SetButtonMapImage then
    local nativeImage=CoD.MapVoter.SetButtonMapImage
    CoD.MapVoter.SetButtonMapImage=function(button,map,mode,...)
        -- Keep raw identifiers in the vote model so the stock winner animation
        -- can compare them with ui_gametype. Translate only the display label.
        if matchmakingSession() and mode then mode=modeNames[mode] or mode end
        return nativeImage(button,map,mode,...)
    end
end
-- A rejected candidate suffix must hide stale choices as well as stop input.
if CoD.MapVoter and CoD.MapVoter.SetVotesAndMaps then
    local nativeVotes=CoD.MapVoter.SetVotesAndMaps
    CoD.MapVoter.SetVotesAndMaps=function(voter,event)
        if matchmakingSession() and event.uncVoteInvalid==1 then
            voter.m_inputDisabled=true
            voter:setAlpha(0)
            return
        end
        return nativeVotes(voter,event)
    end
end
-- NOT RETAIL (2026-12-14): o Find Match do multiplayer nao aceita sala de zombies. O host de ZM
-- anuncia a playlist "zm", corre um mapa zm_* e um gametype z* (zclassic, zstandard, zgrief,
-- zcleansed); com um dvar de playlist de MP sobrando na sessao, esse lobby passava no filtro de
-- modos e o join levava o cliente MP a uma sala de zombies. O Find Match do ZM tem o filtro
-- proprio (IX.zombieMatchmakingEligible), entao nada muda la.
local function isZombiesLobby(s)
    local map=string.lower(s.map or "")
    local mode=string.lower(s.mode or "")
    return s.matchmaking=="zm" or string.sub(map,1,3)=="zm_" or string.sub(mode,1,1)=="z"
end
IX.matchmakingEligible=function(s,p)
    return not isZombiesLobby(s) and matchmakingPlaylist(s.matchmaking)~=nil and p.modes[s.mode]==true
        and (s.state=="lobby" or not T6Index.MapAvailable or T6Index.MapAvailable(s.map))
        and s.maxplayers>0 and s.count<s.maxplayers and not s.lock
        and (s.mod or "")=="" and not s.modded
        and (s.state=="lobby" or s.state=="match")
end
IX.matchmakingPlaylists=matchmakingPlaylists

-- A join attempt's outcome, read from the CONNECTING line (T6Index.JoinText): "fail" ends this
-- lobby's attempt, "ok" means the host answered, nil means it is still on its way. Matchmaking keeps
-- the playlist's other lobbies after a lobby that closed or did not answer, and hosts only when
-- none of them answers.
local joinTextFailures={
    "Could not join","No answer from the host","The host did not reopen its lobby",
    "Matchmaking uses the unmodified game","This lobby's current rules could not be verified",
    "Could not load this lobby's playlist configuration","This lobby's playlist is missing",
    "Removed by the server admins","Join cancelled",
}
local function joinOutcome(text)
    if text==nil or text=="" then return nil end
    for _,prefix in ipairs(joinTextFailures) do
        if string.sub(text,1,#prefix)==prefix then return "fail" end
    end
    if string.sub(text,1,13)=="Connected to " or string.sub(text,1,19)=="In the host's lobby" then return "ok" end
end

LUI.createMenu.UNCMatchmakingSearch=function(controller)
    local playlist=IX.matchmakingSelection
    local fixtureHost=IX.matchmakingFixtureHost
    IX.matchmakingFixtureHost=nil
    local menu=newPopup("UNCMatchmakingSearch",controller,"UNC / FIND MATCH",0,contentHeight(3,0))
    local note=popupText(menu,CoD.textSize.Big+10,false)
    if not playlist then note:setText("Select a playlist first.");return menu end
    note:setText("Searching "..playlist.name.."...")
    local generation=T6Index.Status()
    local elapsed,finished=0,false
    local candidates,attempt,attempting,attemptStart={},0,false,0
    T6Index.ClearJoinText()
    Engine.Exec(controller,"servers quiet")
    menu:registerEventHandler("button_prompt_back",function(m,e)
        finished=true
        if attempting then pcall(T6Index.CancelJoin) end
        return closePopup(m,e.controller or controller)
    end)
    local function hostNow()
        if T6Index.MapAvailable and playlist.mapCSV then
            local anyInstalled=false
            local checked=0
            for map in string.gmatch(playlist.mapCSV,"[^,]+") do
                checked=checked+1
                if T6Index.MapAvailable(map) then anyInstalled=true;break end
            end
            if not anyInstalled then
                log("Find Match "..playlist.id..": checked "..checked.." maps from the playlist roster")
                note:setText(checked==0 and "Could not read this playlist's map list. Reopen Find Match to retry." or "Cannot host this playlist: none of its maps are installed.")
                return
            end
        end
        log("Find Match "..playlist.id..(fixtureHost and ": hosting a fresh public test session" or ": no lobby answered; hosting"))
        closePopup(menu,controller)
        Engine.SetDvar("net_matchmaking_playlist",playlist.id)
        if T6Index.MatchmakingConfig then T6Index.MatchmakingConfig(playlist.revision or "") end
        Engine.SetDvar("net_index_pin","")
        Engine.SetDvar("ui_gametype",playlist.initial)
        IX.openingMatchmakingHost=true
        local hosted,hostError=pcall(hostServerLobby,IX.onlineLobby or mainMenu,controller,function(text) log(text) end,true)
        IX.openingMatchmakingHost=nil
        if not hosted then log("Find Match host: "..tostring(hostError)) end
    end
    -- The next lobby of the search order: a join that did not reach the host moves on, and the
    -- search hosts its own lobby when the list has no one left.
    local function tryNext()
        while attempt < #candidates do
            attempt=attempt+1
            local s=candidates[attempt]
            T6Index.ClearJoinText()
            log("Find Match "..playlist.id..": joining "..s.id.." (ping "..tostring(s.ping)..")")
            note:setText("Joining "..string.sub(s.host,1,24).." ("..s.count.."/"..s.maxplayers..") ...")
            attempting=true
            attemptStart=elapsed
            joinLobby(IX.onlineLobby or mainMenu,controller,s)
            return true
        end
        attempting=false
        return false
    end
    menu:registerEventHandler("unc_matchmaking_search",function(m,e)
        if finished then return true end
        elapsed=elapsed+250
        if attempting then
            local text=T6Index.JoinText() or ""
            local outcome=joinOutcome(text)
            if outcome=="ok" then finished=true;closePopup(m,controller);return true end
            -- A join still on its way is not a failure until this attempt's time is up; then it is
            -- cancelled, so a host that never answers cannot hold the search open.
            local stalled=elapsed-attemptStart>=30000
            if outcome=="fail" or stalled then
                if stalled then pcall(T6Index.CancelJoin) end
                log("Find Match "..playlist.id..": "..(text~="" and text or "no answer").."; trying the next lobby")
                if tryNext() then return true end
                finished=true
                note:setText("No lobby answered. Hosting "..playlist.name.."...")
                hostNow()
            end
            return true
        end
        local gen,busy,message=T6Index.Status()
        if busy or gen==generation then
            if elapsed>=20000 then
                finished=true
                log("Find Match "..playlist.id..": search timed out (busy="..tostring(busy)..")")
                note:setText("Search did not complete. Go back and retry.")
            end
            return true
        end
        if message and message~="" then
            finished=true
            log("Find Match "..playlist.id..": search failed: "..message)
            note:setText(message)
            return true
        end
        -- Every lobby of the playlist with room, lowest ping first (an unmeasured ping last, then
        -- the fuller lobby): the search joins the closest one and moves on when it does not answer.
        candidates={}
        if not fixtureHost then
            for _,s in ipairs(snapshot()) do
                if IX.matchmakingEligible(s,playlist) then candidates[#candidates+1]=s end
            end
        end
        table.sort(candidates,function(a,b)
            local pa,pb=a.ping>=0 and a.ping or 100000,b.ping>=0 and b.ping or 100000
            if pa~=pb then return pa<pb end
            if a.count~=b.count then return a.count>b.count end
            return a.token<b.token
        end)
        if tryNext() then return true end
        finished=true
        note:setText("No available lobby. Hosting "..playlist.name.."...")
        hostNow()
        return true
    end)
    menu:addElement(LUI.UITimer.new(250,"unc_matchmaking_search",false,menu))
    return menu
end

-- UNC's playlists, grouped like retail's playlist screen: CORE, PARTY GAMES and
-- NUKEJACKED in the left column, the selected category's playlists beside them.
-- The group comes from the catalog itself (the name it was published with), so a
-- custom playlist stays in CORE and no stock (Demonware) playlist data is read.
local matchmakingCategories = {
    {id="core", name="CORE", icon="playlist_core",
        description="Team Deathmatch, Free-For-All and objective modes on every map."},
    {id="party", name="PARTY GAMES", icon="playlist_party",
        description="Party modes: fast, chaotic game types for the whole lobby."},
    {id="nukejacked", name="NUKEJACKED", icon="playlist_nt2025", fallback="menu_mp_nuked_map_select_big",
        description="Nuketown playlists: small maps, fast matches, party rules."},
}
local function matchmakingCategoryOf(p)
    local name=string.lower(p.name or "")
    if p.id=="nukejacked" or string.find(name,"nukejack",1,true) then return "nukejacked" end
    if p.id=="party" or string.find(name,"party",1,true) then return "party" end
    return "core"
end
local function matchmakingCategoryPlaylists(category)
    local out={}
    local kennelReady = nil
    for _,p in ipairs(matchmakingPlaylists) do
        if matchmakingCategoryOf(p)==category then
            -- Keep the catalog intact. A mixed rotation needs every mode.
            if p.modes.k9 and kennelReady == nil then
                kennelReady = T6Index.KennelReady ~= nil and T6Index.KennelReady()
            end
            if not p.modes.k9 or kennelReady then out[#out+1]=p end
        end
    end
    return out
end

-- Title: the matchmaking lobby shows PLAYLIST / MODE (CORE / TEAM DEATHMATCH) instead of the stock
-- MATCHMAKING LOBBY / PLAYLIST. "Playlist" is the left column the player picks (CORE, PARTY GAMES,
-- NUKEJACKED), so it comes from the joined playlist's category -- the catalog row itself is named after
-- its mode ("Team Deathmatch"), which is the second half -- and the mode comes from ui_gametype, the dvar
-- the lobby's map vote writes. Stock PublicGameLobby sets the title in createMenu and again on every
-- gamelobby_update (PublicGameLobby.Update), so the menu's own setTitle is what is wrapped.
local function matchmakingCategoryName(p)
    local id = p ~= nil and matchmakingCategoryOf(p) or nil
    for _, category in ipairs(matchmakingCategories) do
        if category.id == id then return category.name end
    end
end
IX.useMatchmakingTitle = function(menu)
    if menu == nil or menu.uncMatchmakingTitle then return end
    local stock = menu.setTitle
    if type(stock) ~= "function" then return end
    menu.uncMatchmakingTitle = true
    local function upper(text)
        local ok, value = pcall(UIExpression.ToUpper, nil, text)
        if ok and type(value) == "string" and value ~= "" then return value end
        return string.upper(text)
    end
    local function playlistName()
        local session = matchmakingSession() or IX.matchmakingSelection
        local name = session ~= nil and matchmakingCategoryName(session) or nil
        if name == nil or name == "" then name = session ~= nil and session.name or nil end
        if name == nil or name == "" then name = UIExpression.GetPlaylistName(nil) end
        return name or ""
    end
    local function title()
        local name = playlistName()
        local id = UIExpression.DvarString(nil, "ui_gametype") or ""
        local mode = modeNames[id] or modeNames[string.lower(id)]
        -- NOT RETAIL (2026-12-12): no Zombies o titulo e' so' o modo (Tranzit, Survival, Turned,
        -- Grief). O "CORE" da esquerda e' a categoria do browser de MP e nao diz nada no ZM.
        if CoD.isZombie then
            if mode ~= nil and mode ~= "" then return upper(mode) end
            return upper(name)
        end
        if mode == nil or mode == "" then return upper(name) end
        return upper(name) .. " / " .. upper(mode)
    end
    menu.setTitle = function(self, text) return stock(self, "UNC / " .. title()) end
    pcall(function() stock(menu, "UNC / " .. title()) end)
end

-- NOT RETAIL: the stock screen keeps an information plate at the bottom left
-- (infoContainerLeft.seasonDateContainer, retail's league season date) and leaves it
-- empty here, while the stock info update hides it as soon as a button takes focus.
-- It is the player's level bar now: only the current rank's icon and the XP progress to
-- the next level, read from the local profile stats (the stock XPBar's own source) and
-- the stock rank table.
local function rankTableNumber(rank, column)
    if CoD.rankTable == nil or UIExpression == nil or type(UIExpression.TableLookup) ~= "function" then return nil end
    local ok, value = pcall(UIExpression.TableLookup, nil, CoD.rankTable, 0, rank, column)
    if not ok then return nil end
    return tonumber(value)
end
-- The first material that exists, or nil: the info panel animates icon=material with alpha 1,
-- so an unresolved name would draw an empty white square instead of no icon. Names are tried in
-- order, which lets a category keep the art of an older zone as its fallback.
local function materialOrNil(...)
    for i = 1, select("#", ...) do
        local name = select(i, ...)
        if name ~= nil and name ~= "" then
            local ok, material = pcall(RegisterMaterial, name)
            if ok and material ~= nil and material ~= 0 then return material end
        end
    end
    return nil
end
local function addMatchmakingLevelBar(menu)
    local plate = menu.infoContainerLeft and menu.infoContainerLeft.seasonDateContainer
    if plate == nil or plate.addElement == nil then return end
    -- The stock XP bar's own source (ui_mp/T6/XPBar.lua): the local profile's stats table, where
    -- RANK is the 0-based row of mp/ranktable.csv, PLEVEL the prestige and RANKXP the XP in the row.
    local rank, prestige, xp = nil, 0, 0
    if type(Engine.GetPlayerStats) == "function" then
        local ok, stats = pcall(Engine.GetPlayerStats, 0)
        local list = ok and stats and stats.PlayerStatsList
        local function value(key)
            local slot = list and list[key]
            if slot == nil or slot.StatValue == nil then return nil end
            local okValue, result = pcall(slot.StatValue.get, slot.StatValue)
            if not okValue then return nil end
            return tonumber(result)
        end
        rank, prestige, xp = value("RANK"), value("PLEVEL"), value("RANKXP")
        prestige = prestige or 0
        xp = xp or 0
    end
    -- NOT RETAIL fallback: the UNC seam answers from the same profile when the stock table is out.
    if rank == nil and T6Index.Progress ~= nil then
        local ok, level, prestigeValue, experience = pcall(T6Index.Progress)
        if ok and level ~= nil then rank, prestige, xp = level - 1, prestigeValue or 0, experience or 0 end
    end
    -- Only the current rank's icon and the bar; the level text stays out of the plate.
    local iconSize = 26
    local icon = LUI.UIImage.new()
    icon:setLeftRight(true, false, 8, 8 + iconSize)
    icon:setTopBottom(false, false, -iconSize / 2, iconSize / 2)
    local iconName = nil
    if rank ~= nil and CoD.rankIconTable ~= nil and UIExpression ~= nil and type(UIExpression.TableLookup) == "function" then
        local ok, value = pcall(UIExpression.TableLookup, nil, CoD.rankIconTable, 0, rank, prestige + 1)
        if ok and type(value) == "string" and value ~= "" then iconName = value end
    end
    local iconMaterial = materialOrNil(iconName)
    if iconMaterial ~= nil then icon:setImage(iconMaterial) else icon:hide() end
    plate:addElement(icon)
    local trackLeft = rank ~= nil and (8 + iconSize + 10) or 8
    local trackRight = 350
    local track = LUI.UIElement.new()
    track:setLeftRight(true, false, trackLeft, trackRight)
    track:setTopBottom(false, false, -6, 6)
    track:setRGB(0.08, 0.08, 0.09)
    plate:addElement(track)
    local minXP, xpToNext = nil, nil
    if rank ~= nil then
        minXP = rankTableNumber(rank, 2)
        xpToNext = rankTableNumber(rank, 3)
    end
    local fraction = 0
    if minXP ~= nil and xpToNext ~= nil and xpToNext > 0 and xp ~= nil then
        fraction = math.max(0, math.min(1, (xp - minXP) / xpToNext))
    end
    local fill = LUI.UIImage.new()
    fill:setLeftRight(true, false, 1, 1 + math.floor((trackRight - trackLeft - 2) * fraction))
    fill:setTopBottom(true, true, 1, -1)
    fill:setRGB(0.89, 0.43, 0.12)
    track:addElement(fill)
    menu.uncLevelBar = plate
end
LUI.createMenu.UNCMatchmakingPlaylists=function(controller)
    refreshMatchmakingPlaylists()
    -- Retain the original screen, stock buttons, descriptions and navigation.
    -- Ten playlist rows plus stock-style page buttons fit the 720p safe area.
    local menu=LUI.createMenu.PlaylistSelection(controller)
    if menu.setTitle then menu:setTitle("UNC / FIND MATCH") end
    local perPage=10
    local buttonHeight=(CoD.CoD9Button and CoD.CoD9Button.Height) or 54
    local selectionWidth=menu.selectionContainerWidth or 540
    menu.filter="player"
    menu.totalCategoryPlayerCount=0
    -- Retail's two columns: categories on the left, playlists on the right.
    -- The category column only holds labels, so it is narrower than the stock
    -- half-screen container; the playlist column keeps retail's right edge.
    local categoryRight=240
    if menu.categoryContainer and menu.categoryContainer.setLeftRight then
        menu.categoryContainer:setLeftRight(true,false,0,categoryRight)
    end
    if menu.playlistContainer and menu.playlistContainer.setLeftRight then
        menu.playlistContainer:setLeftRight(true,false,categoryRight+10,
            math.max(categoryRight+10,2*selectionWidth-buttonHeight))
    end
    if menu.searchPreferencesButton then menu.searchPreferencesButton:close() end
    local function closeMenu(m,event)
        return closePopup(m,(event and event.controller) or controller)
    end
    local showCategories,openCategory
    local function renderCategory(category,page,focusId)
        local playlists=matchmakingCategoryPlaylists(category)
        local pages=math.max(1,math.ceil(#playlists/perPage))
        page=page or 1
        for i,p in ipairs(playlists) do
            if p.id==focusId then page=math.floor((i-1)/perPage)+1 end
        end
        page=math.max(1,math.min(pages,page))
        for _,button in ipairs(menu.playlistButtons or {}) do if button.close then button:close() end end
        local items,focus={},1
        local servers=snapshot()
        menu.uncPlaylistPage=page
        menu.uncPlaylistPageCount=pages
        IX.matchmakingPage=page
        local function pageButton(target,label)
            items[#items+1]={index=0,name=label,description="Playlist page "..target.." of "..pages,
                icon=RegisterMaterial("playlist_generic_01"),playerCount=0,locked=false,uncPage=target}
        end
        if page>1 then pageButton(page-1,"Previous playlists") end
        for i=(page-1)*perPage+1,math.min(#playlists,page*perPage) do
            local p=playlists[i]
            local count=0
            for _,s in ipairs(servers) do if IX.matchmakingEligible(s,p) then count=count+s.count end end
            items[#items+1]={index=i,name=p.name,description=p.description,icon=RegisterMaterial(p.icon),
                playerCount=count,locked=false,uncPlaylist=p.id}
            if p.id==focusId then focus=#items end
        end
        if #playlists==0 then
            items[#items+1]={index=0,name="No playlists here yet",
                description="This category has no playlist in the UNC catalog. Go back and choose another one.",
                icon=RegisterMaterial("playlist_generic_01"),playerCount=0,locked=false,uncEmpty=true}
        elseif page<pages then
            pageButton(page+1,"Next playlists")
        end
        -- When paging forward, focus the first playlist rather than Previous.
        if not focusId and page>1 and #playlists>0 then focus=2 end
        menu:addPlaylistButtons(controller,{index=0,playerCount=0,playlists=items})
        for i,button in ipairs(menu.playlistButtons or {}) do
            if items[i] and items[i].uncPlaylist and button.addElement and LUI.UIImage then
                local image=LUI.UIImage.new()
                -- The same 24px left-side glyph position used by stock button
                -- star/restriction icons; the label and focus brackets stay intact.
                image:setLeftRight(true,false,-29,-5)
                image:setTopBottom(false,false,-12,12)
                image:setImage(items[i].icon)
                button:addElement(image)
                button.uncPlaylistImage=image
            end
        end
        CoD.ButtonList.EnableInput(menu.playlistButtonList)
        menu:registerEventHandler("button_prompt_back",showCategories)
        if menu.playlistButtons and menu.playlistButtons[focus] then
            menu.playlistButtons[focus]:processEvent({name="gain_focus",controller=controller})
        end
    end
    function showCategories()
        for _,button in ipairs(menu.playlistButtons or {}) do if button.close then button:close() end end
        menu.playlistButtons={}
        CoD.ButtonList.EnableInput(menu.categoryButtonList)
        if menu.categoryContainer and menu.categoryContainer.animateToState then
            pcall(function() menu.categoryContainer:animateToState("default") end)
        end
        menu:registerEventHandler("button_prompt_back",closeMenu)
        for _,button in ipairs(menu.uncCategoryButtons or {}) do
            if button.uncCategory==menu.uncCategory then
                button:processEvent({name="gain_focus",controller=controller})
            end
        end
    end
    function openCategory(category)
        menu.uncCategory=category
        IX.matchmakingCategory=category
        CoD.ButtonList.DisableInput(menu.categoryButtonList)
        if menu.categoryContainer and menu.categoryContainer.animateToState then
            pcall(function() menu.categoryContainer:animateToState("disabled") end)
        end
        log("playlist category: "..category)
        renderCategory(category,nil,IX.matchmakingFocus)
    end
    menu.uncOpenCategory=openCategory
    menu.uncShowCategories=showCategories
    menu.uncCategoryButtons={}
    local servers=snapshot()
    local categoryCounts,totalPlayers={},0
    for _,category in ipairs(matchmakingCategories) do
        local count=0
        for _,p in ipairs(matchmakingCategoryPlaylists(category.id)) do
            for _,s in ipairs(servers) do if IX.matchmakingEligible(s,p) then count=count+s.count end end
        end
        categoryCounts[category.id]=count
        totalPlayers=totalPlayers+count
    end
    menu.totalCategoryPlayerCount=totalPlayers
    for _,category in ipairs(matchmakingCategories) do
        local item={name=category.name,description=category.description,
            icon=materialOrNil(category.icon,category.fallback),playerCount=categoryCounts[category.id] or 0,
            playlists=matchmakingCategoryPlaylists(category.id),uncCategory=category.id}
        local button=nil
        if CoD.CategoryButton and CoD.CategoryButton.new then
            -- The stock category button: its gain focus fills the info panel (icon, name,
            -- description and "x/y in Category") through the screen's own handler.
            button=CoD.CategoryButton.new({leftAnchor=true,rightAnchor=true,left=0,right=0,
                topAnchor=true,bottomAnchor=false,top=0,bottom=CoD.CoD9Button.Height},
                "category_button_action","category_button_gain_focus","unc_category_lose_focus",item)
            if button.setLabel then button:setLabel(category.name) end
            menu.categoryButtonList:addElement(button)
            button.buttonList=menu.categoryButtonList
        else
            button=menu.categoryButtonList:addButton(category.name)
            button:registerEventHandler("button_action",function(b,event)
                openCategory(b.uncCategory)
                return true
            end)
        end
        button.uncCategory=category.id
        menu.uncCategoryButtons[#menu.uncCategoryButtons+1]=button
    end
    menu:registerEventHandler("category_button_action",function(m,event)
        local id=(event.itemInfo and event.itemInfo.uncCategory) or (event.owner and event.owner.uncCategory)
        if id then openCategory(id) end
        return true
    end)
    local function infoGainFocus(m,e)
        if e.itemInfo and e.itemInfo.uncPlaylist then IX.matchmakingFocus=e.itemInfo.uncPlaylist end
        if CoD.PlaylistSelection and CoD.PlaylistSelection.ButtonGainFocus then CoD.PlaylistSelection.ButtonGainFocus(m,e) end
        -- The stock update hides its league season plate; ours is the level bar.
        if m.infoContainerLeft and m.infoContainerLeft.seasonDateContainer then m.infoContainerLeft.seasonDateContainer:show() end
        return true
    end
    menu:registerEventHandler("category_button_gain_focus",infoGainFocus)
    menu:registerEventHandler("playlist_button_gain_focus",infoGainFocus)
    menu:registerEventHandler("playlist_button_action",function(m,e)
        if e.itemInfo.uncEmpty then return true end
        if e.itemInfo.uncPage then
            local nextPage=e.itemInfo.uncPage
            local playlists=matchmakingCategoryPlaylists(m.uncCategory)
            local index=nextPage<m.uncPlaylistPage and math.min(#playlists,nextPage*perPage) or (nextPage-1)*perPage+1
            local p=playlists[index]
            renderCategory(m.uncCategory,nextPage,p and p.id)
            return true
        end
        local p=matchmakingPlaylist(e.itemInfo.uncPlaylist)
        if not p then return true end
        IX.matchmakingFocus=p.id
        IX.matchmakingSelection=p
        IX.matchmakingFixtureHost=e.itemInfo.uncFixtureHost==true and
            UIExpression.DvarString(nil,"ui_unc_selftest")=="6" and UIExpression.DvarString(nil,"unc_test_playlist")=="nukejacked"
        closePopup(m,e.controller or controller)
        local parent=IX.onlineLobby or IX.onlineMenu or mainMenu
        parent:openPopup("UNCMatchmakingSearch",e.controller or controller)
        return true
    end)
    local initial=IX.matchmakingCategory
    local known=false
    for _,category in ipairs(matchmakingCategories) do if category.id==initial then known=true end end
    if not known then
        initial="core"
        for _,p in ipairs(matchmakingPlaylists) do
            if p.id==IX.matchmakingFocus then initial=matchmakingCategoryOf(p) end
        end
    end
    menu.uncCategory=initial
    addMatchmakingLevelBar(menu)
    -- Focus a playlist only after its category is chosen, as retail does.
    showCategories()
    return menu
end
LUI.createMenu.UNCMatchmakingConfig=function(controller)
    local menu=newPopup("UNCMatchmakingConfig",controller,"UNC / FIND MATCH",0,contentHeight(3,0))
    local note=popupText(menu,CoD.textSize.Big+10,false)
    note:setText("Loading playlists from UNC...")
    local elapsed,finished=0,false
    if T6Index.PlaylistLatest then T6Index.PlaylistLatest() end
    menu:registerEventHandler("button_prompt_back",function(m,e) finished=true;return closePopup(m,e.controller or controller) end)
    menu:registerEventHandler("unc_playlist_config",function(m,e)
        if finished then return true end
        elapsed=elapsed+250
        if refreshMatchmakingPlaylists() then
            finished=true;closePopup(m,controller)
            local parent=IX.onlineLobby or IX.onlineMenu or mainMenu
            parent:openPopup("UNCMatchmakingPlaylists",controller)
        elseif elapsed>=10000 then
            finished=true;note:setText("UNC playlists are unavailable. Go back and retry.")
        end
        return true
    end)
    menu:addElement(LUI.UITimer.new(250,"unc_playlist_config",false,menu))
    return menu
end
-- Find Match always starts in stock content. Unloading fs_game needs a full
-- restart; the native one-shot marker resumes this MP/ZM entry afterward.
LUI.createMenu.UNCMatchmakingModLoaded=function(controller)
    local menu=newPopup("UNCMatchmakingModLoaded",controller,"UNC / MOD LOADED",2,contentHeight(3,0))
    local y=CoD.textSize.Big+10
    local name=string.gsub(UIExpression.DvarString(nil,"fs_game") or "","^[Mm][Oo][Dd][Ss][/\\]","")
    local lines={"Matchmaking uses the unmodded game.","Loaded mod: "..cut(name,30),"Unload it to restart the game and reopen Find Match."}
    local status
    for i=1,3 do
        local line=popupText(menu,y,false)
        line:setText(lines[i]);if i==3 then status=line end
        y=y+CoD.textSize.Default+10
    end
    addAction(menu,"UNLOAD MOD","unc_matchmaking_unload",function(m,e)
        local ok,taken=pcall(T6Index.MatchmakingRestart,CoD.isZombie and "zm" or "mp")
        if ok and taken then
            status:setText("Restarting without the active mod...")
        else
            status:setText("Could not restart. Go back and try Find Match again.")
            log("FIND MATCH restart failed: "..tostring(taken))
        end
        return true
    end)
    addAction(menu,"CANCEL","unc_matchmaking_cancel",function(m,e) return closePopup(m,e.controller or controller) end)
    menu:registerEventHandler("button_prompt_back",function(m,e) return closePopup(m,e.controller or controller) end)
    menu.buttonList:processEvent({name="gain_focus"})
    return menu
end
local function openMatchmaking(menu,controller)
    if (UIExpression.DvarString(nil,"fs_game") or "")~="" then
        menu:openPopup("UNCMatchmakingModLoaded",controller)
        return
    end
    if CoD.isZombie then
        local result=IX.openZombieMatchmaking(menu,controller)
        log("FIND MATCH screen: mode=zm online="..tostring(menu==IX.onlineLobby).." globe="..tostring(IX.zombieMatchmakingSelecting==true))
        return result
    end
    local popup=menu:openPopup("UNCMatchmakingConfig",controller)
    log("FIND MATCH screen: mode=mp online="..tostring(menu==IX.onlineLobby).." config="..tostring(popup~=nil))
    return popup
end

IX.openMatchmakingOnline=function(menu,controller)
    -- Use the normal ONLINE initialization and Back stack before opening the
    -- selection screen, including the first-run connectivity/update check.
    IX.findMatchAfterOnline=function(lobby)
        IX.findMatchAfterOnline=nil
        log("FIND MATCH online ready: mode="..(CoD.isZombie and "zm" or "mp")..
            " native="..tostring(lobby==IX.onlineLobby).." fs_game="..(UIExpression.DvarString(nil,"fs_game") or ""))
        return openMatchmaking(lobby,controller)
    end
    return CoD.MainMenu.OpenMainLobbyRequested(menu,{controller=controller})
end


-- UNC refused a private lobby's PIN (or wants one): the PIN window again, saying why.
local function askPinIfNeeded(menu,controller,why)
	local id,code=T6Index.PinAsk()
	if id==nil or id=="" then return end
	IX.pins[id]=nil
	openPin(menu,controller,{mode="join",id=id,text=why~="" and why or "Enter this lobby's PIN."})
end

-- The list's top lines: how many lobbies and players, what the filters leave out, where it comes from.
local function summaryText(all,shown)
	local players,private=0,0
	for _,s in ipairs(all) do players=players+s.count;if s.lock then private=private+1 end end
	local text=string.format("%d lobb%s, %d player%s",#all,#all==1 and "y" or "ies",players,players==1 and "" or "s")
	if private>0 then text=text..string.format(", %d private",private) end
	if shown<#all then text=text..string.format(" | %d hidden by filters",#all-shown) end
	return text
end

local function setupWidget()
	local S=CoD.UnboundPCServerList
	local B=CoD.UnboundPCServerBrowser
	local C=S.Columns
	-- Full Default-height text replaces the old half-height rendering. Taller
	-- rows keep the enlarged labels/icons inside their touch/focus rectangles.
	S.RowHeight=math.max(CoD.CoD9Button.Height, CoD.UnboundPCServerListButton.TextHeight+8)
	S.NumElements=10
	-- Columns: a lock (private) and a mod icon, then LOBBY, MAP, STATUS (lobby or match), GAME MODE, PLAYERS, PING.
	C[1].Width=30;C[1].IconTextRows=nil
	C[2].Width=30;C[2].IconTextRows=nil
	C[3].Width=255;C[3].Text="LOBBY"
	C[4].Width=140
	C[5].Width=75;C[5].Icon=nil;C[5].IconTextRows=nil;C[5].Text="STATUS"
	C[6].Width=140
	C[7].Width=80
	C[8].Width=112;C[8].Text="PING"
	S.TotalWidth=0
	for c=1,#C do S.TotalWidth=S.TotalWidth+C[c].Width+(c<#C and S.ColumnSpacing or 0) end
	local lockMaterial=RegisterMaterial(C[1].Icon)
	local modMaterial=RegisterMaterial(C[2].Icon)
	local refreshList=S.ServerListRefresh
	S.ServerListRefresh=function(self,event)
		if not self or self.ubClosed or self.ubRefreshing or B.PopupOpen then return end
		self.ubRefreshing=true
		self.m_pageStartIndex=math.max(1,self.m_pageStartIndex or 1)
		local ok,err=pcall(refreshList,self,event)
		self.ubRefreshing=false
		if not ok then error(err) end
	end
	B.OcclusionChange=function(self,event)
		self.ubOccluded=event.occluded==true or event.occluded==1
		B.PopupOpen=self.ubOccluded
		CoD.Menu.OcclusionChange(self,event)
	end
	S.ButtonPromptRefresh=function(self,event) Engine.Exec(owner,"servers") end
	S.JoinServer=function(self,event)
		local s=S.Servers[S.SelectedIndex]
		if not s then return end
		local browser=IX.browser
		if browser~=nil then joinLobby(browser,owner,s) else Engine.Exec(owner,"joinserver "..s.id) end
	end
	S.InitJoinServer=S.JoinServer
	S.EnterPasswordKeyboardInput=function() end
	S.FilterFunc=function(s) return not hiddenByFilters(s) end
	S.SetDisplayables=function(s) s.displayable_map=mapText(s);s.displayable_gametype=modeText(s) end
	-- Sorted by the header clicked (ub_pc_sortheader); PLAYERS (the default) puts lobbies with room first.
	-- Ties: more players, then lower ping, then the name.
	S.SortFunc=function(a,b)
		local column=tonumber(UIExpression.DvarString(owner,"ub_pc_sortheader")) or 7
		local x,y
		if column==1 then x,y=(a.lock and 1 or 0),(b.lock and 1 or 0)
		elseif column==2 then x,y=(a.modded and 1 or 0),(b.modded and 1 or 0)
		elseif column==3 then x,y=string.lower(a.host),string.lower(b.host)
		elseif column==4 then x,y=string.lower(mapText(a)),string.lower(mapText(b))
		elseif column==5 then x,y=(a.state=="match" and 1 or 0),(b.state=="match" and 1 or 0)
		elseif column==6 then x,y=string.lower(modeText(a)),string.lower(modeText(b))
		elseif column==8 then x,y=(a.ping<0 and 9999 or a.ping),(b.ping<0 and 9999 or b.ping)
		else x,y=(isFull(a) and 1000 or 0)-a.count,(isFull(b) and 1000 or 0)-b.count end
		if x==y then
			if a.count~=b.count then return a.count>b.count end
			local pa,pb=(a.ping<0 and 9999 or a.ping),(b.ping<0 and 9999 or b.ping)
			if pa~=pb then return pa<pb end
			if a.host~=b.host then return string.lower(a.host)<string.lower(b.host) end
			return a.token<b.token
		end
		if UIExpression.DvarString(owner,"ub_pc_sortheader_reverse")=="1" then return x>y end
		return x<y
	end
	-- Preserve the larger font: shorten overflowing labels instead of scaling
	-- text back down or letting long names cover the next column. This runs only
	-- when rows are populated/refreshed; the full name remains in LOBBY INFO.
	local MODDED_TAG = " [MODDED]"
	-- reserve: room kept free at the right of the cell (the [MODDED] badge drawn there).
	local function rowText(value, column, reserve)
		local text = tostring(value)
		local width = C[column].Width - 2 * CoD.UnboundPCServerListButton.TextOffset - (reserve or 0)
		local function prefix(n)
			while n > 0 do
				local b = text:byte(n + 1)
				if b == nil or b < 128 or b >= 192 then break end
				n = n - 1
			end
			return text:sub(1, n)
		end
		local function fits(candidate)
			local _, _, right = GetTextDimensions(candidate,
				CoD.UnboundPCServerListButton.Font, CoD.UnboundPCServerListButton.TextHeight)
			return math.abs(right) <= width
		end
		if fits(text) then return text end
		local low, high = 0, #text
		while low < high do
			local mid = math.floor((low + high + 1) / 2)
			if fits(prefix(mid) .. "...") then low = mid else high = mid - 1 end
		end
		return prefix(low) .. "..."
	end
	S.GetButtonData=function(controller,index,element,parent)
		local s=S.Servers[index];local button=element.serverListButton
		button.server=s;button.parent=parent;button.index=index
		if not s then return end
		local full=isFull(s)
		local name=s.host
		if s.plat~="" and s.plat~="pc" then name=name.."  ["..platText(s).."]" end
		-- A script or mod host is named [MODDED] in red: the tag only, so the name stays readable.
		local moddedReserve = 0
		if s.modded then
			local _, _, right = GetTextDimensions(MODDED_TAG, CoD.UnboundPCServerListButton.Font,
				CoD.UnboundPCServerListButton.TextHeight)
			moddedReserve = math.abs(right)
		end
		local values={"","",cut(name,30),mapText(s),stateShort(s),modeText(s),playerText(s),pingText(s)}
		local colors={WHITE,WHITE,WHITE,WHITE,s.state=="match" and ORANGE or GREEN,WHITE,full and RED or WHITE,
			pingColor(s)}
		local alpha=full and 0.45 or 1
		for c=1,#S.Columns do
			local part=button.Columns[c]
			if part.Icon then
				if c==1 then part.Icon:setImage(lockMaterial);part.Icon:setAlpha(s.lock and alpha or 0)
				elseif c==2 then part.Icon:setImage(modMaterial);part.Icon:setAlpha(s.modded and alpha or 0)
				else part.Icon:setAlpha(0) end
			end
			if part.Text then
				local text = rowText(values[c], c, c == 3 and moddedReserve or nil)
				if c == 3 and s.modded then text = text .. "^1" .. MODDED_TAG .. "^7" end
				part.Text:setText(text)
				tint(part.Text,colors[c],alpha)
				part.Text:setTopBottom(false,false,-CoD.UnboundPCServerListButton.TextHeight/2,CoD.UnboundPCServerListButton.TextHeight/2)
			end
		end
	end
	B.ButtonPromptServerInfo=function(self,event)
		local s=S.Servers[S.SelectedIndex]
		if not s then self.ubDetail:setText("Select a lobby first.");return end
		IX.infoServer=s
		self:openPopup(infoIdentity,self.m_ownerController or owner)
	end
	B.ButtonPromptFilters=function(self,event)
		openHostSetup(self,(event and event.controller) or owner,function(text) self.ubDetail:setText(text) end)
	end
	B.Close=function(self,event)
		self.ubClosed=true;if self.serverList then self.serverList.ubClosed=true end
		if self.ubTimer then self.ubTimer:close();self.ubTimer=nil end
		if IX.browser==self then IX.browser=nil end
		CoD.Menu.close(self,event)
	end
	local pcFactory=LUI.createMenu.UnboundPCServerBrowser
	LUI.createMenu[identity]=function(controller)
		owner=controller
		S.StoredServers={};S.Servers={};S.SelectedIndex=nil;S.HoveredIndex=nil;S.HasSelected=false;S.OpenedOnce=true;B.PopupOpen=false
		Engine.ExecNow(controller,"set ub_pc_sortheader 7\n");Engine.ExecNow(controller,"set ub_pc_sortheader_reverse 0\n")
		local m=pcFactory(controller);m:setOwner(controller)
		IX.browser=m
		m.header:setTopBottom(true,false,CoD.Menu.TitleHeight+76,CoD.Menu.TitleHeight+76+CoD.textSize.Condensed)
		m.serverList:setTopBottom(true,true,CoD.Menu.TitleHeight+76+CoD.CoD9Button.Height,-80)
		m.backgroundGroup:setTopBottom(true,true,CoD.Menu.TitleHeight+76+CoD.CoD9Button.Height,-80)
		m.ubStatus=label(m,0,CoD.Menu.TitleHeight,865,16,"Asking UNC for lobbies ...")
		m.ubProgress=label(m,0,CoD.Menu.TitleHeight+23,865,16,"UNC "..indexer())
		tint(m.ubProgress,GREY)
		m.ubHostActions=CoD.ButtonList.new()
		m.ubHostActions:setLeftRight(true,false,0,420)
		m.ubHostActions:setTopBottom(true,false,CoD.Menu.TitleHeight+46,CoD.Menu.TitleHeight+73)
		m:addElement(m.ubHostActions)
		m.ubHostButton=m.ubHostActions:addButton("HOST UNC LOBBY")
		if m.ubHostActions.hintText then m.ubHostActions.hintText:hide() end
		m.ubHostButton:registerEventHandler("button_action",function(self,event) B.ButtonPromptFilters(m,{controller=event and event.controller or controller}) end)
		m.ubDetail=label(m,0,0,865,15,"Select a lobby, then select it again to join.");m.ubDetail:setTopBottom(false,true,-68,-53)
		local hostDescription="Host a lobby other players find in this list: public, or private with a PIN. Enter to host, or E at any time."
		local function focusHost()
			if m.ubHostFocused then return end
			m.ubHostFocused=true
			S.HoldingUpButton=false;S.HoldingDownButton=false
			for _,name in ipairs({"buttonRepeaterUp","buttonRepeaterDown","buttonRepeaterClick"}) do
				local repeater=m.serverList[name];if repeater and repeater.cancelRepetition then repeater:cancelRepetition() end
			end
			local row=m.serverList.m_focussedButton
			if row then row:processEvent({name="lose_focus",controller=controller}) end
			m.ubHostButton:processEvent({name="gain_focus",controller=controller})
			m.ubDetail:setText(hostDescription)
		end
		local function focusServers()
			if #S.Servers==0 and not m.ubPendingServers then return end
			m.ubHostFocused=false
			m.ubHostButton:processEvent({name="lose_focus",controller=controller})
			if m.ubPendingServers then
				local pending=m.ubPendingServers;m.ubPendingServers=nil;S.StoredServers={}
				S.StoredServerListRefresh(m.serverList,{servers=pending,controller=controller})
			end
			if #S.Servers==0 then focusHost();return end
			S.SelectedIndex=math.min(#S.Servers,math.max(1,S.SelectedIndex or 1));S.HasSelected=true;S.FocusSelected=true
			m.serverList:generate(S.SelectedIndex)
		end
		local nativeGamepad=CoD.Menu.GamepadButton
		m:registerEventHandler("gamepad_button",function(self,event)
			if self.ubClosed or self.ubOccluded or self.m_inputDisabled or (event.controller~=nil and event.controller~=controller) then
				return nativeGamepad(self,event)
			end
			if event.qualifier~="mwheel" then
				if self.ubHostFocused then
					if event.button=="down" then if event.down and not event.buttonRepeat then focusServers() end;return true end
					if event.button=="up" then return true end
					if event.button=="primary" then
						if event.down and not event.buttonRepeat then self.ubHostButton:processEvent({name="button_action",controller=controller}) end
						return true
					end
				elseif event.button=="up" and event.down and not event.buttonRepeat then
					local row=self.serverList.m_focussedButton
					local index=row and row.m_index or S.SelectedIndex or 1
					if index<=1 then focusHost();return true end
				elseif #S.Servers==0 and (event.button=="up" or event.button=="down") and event.down then focusHost();return true end
			end
			return nativeGamepad(self,event)
		end)
		m.ubHostButton:registerEventHandler("gain_focus",function(self,event)
			CoD.CoD9Button.GainFocus(self,event);m.ubDetail:setText(hostDescription)
		end)
		-- FILTERS (F / right trigger): the filters window; the list refilters when it closes.
		m:addRightButtonPrompt(CoD.ButtonPrompt.new("right_trigger","FILTERS",m,"unc_browser_filters",false,nil,false,nil,"F"))
		m:registerEventHandler("unc_browser_filters",function(self,event)
			self:openPopup(filterIdentity,(event and event.controller) or controller)
			return true
		end)
		m.ubLegend=label(m,0,0,865,15,"")
		m.ubLegend:setTopBottom(false,true,-48,-33)
		tint(m.ubLegend,GREY)
		local lastGen=-1
		local lastAsk=0
		local elapsed=0
		local lastFilters=""
		local lastJoinText=""
		local joinChanged=-60000
		local pollFailed=false
		local poll
		m:registerEventHandler("ub_ix_poll",function()
			if pollFailed then return end
			local ok,err=pcall(poll)
			if not ok then pollFailed=true;m.ubStatus:setText("Browser error (see the console)");log("SERVER BROWSER poll: "..tostring(err)) end
		end)
		poll=function()
			elapsed=elapsed+250
			if m.ubClosed or m.ubOccluded then return end
			local gen,busy,message=T6Index.Status()
			local joinText=T6Index.JoinText()
			askPinIfNeeded(m,controller,joinText)
			showConnecting(m,controller)
			if m.ubOccluded then return end
			-- A join's progress line shows while it moves (and 30 s after); the automatic refresh waits for it.
			if joinText~=lastJoinText then lastJoinText=joinText;joinChanged=elapsed end
			local joining=joinText~="" and elapsed-joinChanged<15000
			local chosen=S.Servers[S.SelectedIndex]
			if m.ubHostFocused then m.ubDetail:setText(hostDescription)
			elseif chosen then m.ubDetail:setText(cut(detailText(chosen),120).." | Select again to join") end
			local all=S.StoredServers or {}
			if joinText~="" and elapsed-joinChanged<30000 then m.ubStatus:setText(joinText);tint(m.ubStatus,ORANGE)
			elseif busy and #all==0 then m.ubStatus:setText("Asking UNC for lobbies ...");tint(m.ubStatus,WHITE)
			elseif message~="" then m.ubStatus:setText(message);tint(m.ubStatus,RED)
			elseif #all==0 then m.ubStatus:setText("No lobbies listed right now. Host one, or refresh.");tint(m.ubStatus,WHITE)
			else m.ubStatus:setText(summaryText(all,#S.Servers));tint(m.ubStatus,WHITE) end
			local total=tonumber(T6Index.Total()) or 0
			local shownTotal=total>#all and string.format(" | showing the busiest %d of %d",#all,total) or ""
			m.ubProgress:setText("UNC "..indexer()..shownTotal..(busy and " | refreshing ..." or string.format(" | refresh in %d s",math.max(0,math.floor((AUTO_REFRESH_MS-elapsed+lastAsk)/1000)))))
			m.ubLegend:setText("Lock: private, needs a PIN | Mod icon: runs a mod"..(filtersOn() and " | FILTERS ON" or "").." | E host | F filters | R refresh | S info")
			-- The filters changed (their window closed): filter the list again.
			local f=IX.filters
			local key=tostring(f.full)..tostring(f.private)..tostring(f.mod)..tostring(f.match)
			if key~=lastFilters then
				lastFilters=key
				if lastGen>=0 and not m.ubHostFocused then S.StoredServerListRefresh(m.serverList,{servers=all,controller=controller}) end
			end
			if not busy and gen~=lastGen then
				lastGen=gen
				local incoming=snapshot()
				if m.ubHostFocused then m.ubPendingServers=incoming
				else S.StoredServers={};S.StoredServerListRefresh(m.serverList,{servers=incoming,controller=controller}) end
			end
			-- Every AUTO_REFRESH_MS while nothing else is going on (no join on its way).
			if not busy and not joining and elapsed-lastAsk>=AUTO_REFRESH_MS then
				lastAsk=elapsed
				Engine.Exec(controller,"servers quiet")
			elseif busy or joining then
				lastAsk=math.max(lastAsk,elapsed-AUTO_REFRESH_MS+5000)
			end
		end
		T6Index.ClearJoinText()
		Engine.Exec(controller,"servers")
		m.ubTimer=LUI.UITimer.new(250,"ub_ix_poll",false,m);m:addElement(m.ubTimer)
		return m
	end
	LUI.createMenu[infoIdentity]=function(controller)
		local s=IX.infoServer
		local m=CoD.Menu.New(infoIdentity);m:setOwner(controller);m:addLargePopupBackground();m:addTitle("UNC / LOBBY INFO");m:addBackButton()
		if s==nil then return m end
		local lines={
			s.host,
			mapText(s).." | "..modeText(s),
			"Players "..playerText(s)..(isFull(s) and " (full)" or "").." | "..stateText(s).." | Ping "..pingReport(s),
			"Host device: "..(platText(s)~="" and platText(s) or "unknown").." | Router: "..(s.nat~="" and s.nat or "unknown").." | Lobby id "..s.id,
			s.lock and "Private: listed with a lock; joining needs the host's PIN." or "Public: anyone can join.",
			s.mod~="" and ("Runs the mod "..s.mod..": players without it download it from the host and restart into it.") or (s.modded and "Modded: server scripts. Join normally; no client mod download is required." or "No mod."),
			"Listed by UNC; the host proves it is alive every 10 seconds.",
			"Joining asks the host to open the way; strict routers go through UNC's relay.",
		}
		for i,text in ipairs(lines) do
			local t=label(m,0,CoD.Menu.TitleHeight+10+(i-1)*30,850,i==1 and 22 or 18,text)
			if i>=7 then tint(t,GREY) end
		end
		return m
	end
end

-- The simple list (used only when the widget cannot load).
local function newText(menu, top, height, red, green, blue)
	local text = LUI.UIText.new({leftAnchor = true, rightAnchor = false, left = 0, right = 900,
		topAnchor = true, bottomAnchor = false, top = top, bottom = top + height,
		font = CoD.fonts.Default, red = red, green = green, blue = blue, alpha = 1})
	text:setAlignment(LUI.Alignment.Left)
	text:setText("")
	menu:addElement(text)
	return text
end
LUI.createMenu[simpleIdentity] = function(controller)
	local menu = CoD.Menu.New(simpleIdentity)
	menu:setOwner(controller)
	if menu.addLargePopupBackground then menu:addLargePopupBackground() end
	menu:addTitle("UNC SERVER BROWSER")
	menu:addBackButton()
	menu:addSelectButton()
	local top = CoD.Menu.TitleHeight
	if IX.attachHeatmap then IX.attachHeatmap(menu) end
	local status = newText(menu, top + 4, 22, 1, 1, 1)
	local joinLine = newText(menu, top + 32, 20, 1, 0.56, 0.15)
	local list = nil
	local shownGen = -1
	local function build()
		if list then list:close() end
		list = CoD.ButtonList.new({leftAnchor = true, rightAnchor = false, left = 0, right = 700,
			topAnchor = true, bottomAnchor = true, top = top + 64, bottom = 0})
		menu.buttonList = list
		menu:addElement(list)
		local host = list:addButton("HOST UNC LOBBY")
		host.hintText = "Host a lobby other players find in this list: public, or private with a PIN."
		host:registerEventHandler("button_action", function(self, event)
			openHostSetup(menu, event.controller or controller, function(text) joinLine:setText(text) end)
			return true
		end)
		local again = list:addButton("REFRESH")
		again.hintText = "Ask UNC for the list again."
		again:registerEventHandler("button_action", function(self, event)
			Engine.Exec(event.controller or controller, "servers")
			return true
		end)
		for _, s in ipairs(snapshot()) do
			local button = list:addButton((s.lock and "[PIN] " or "") .. s.host .. (s.mod ~= "" and ("  [MOD " .. s.mod .. "]") or (s.modded and "  ^1[MODDED]^7" or "")) .. "   " .. playerText(s) .. "   Ping " .. pingReport(s))
			button.hintText = detailText(s)
			button:registerEventHandler("button_action", function(self, event)
				joinLobby(menu, event.controller or controller, s)
				return true
			end)
		end
		list:processEvent({name = "gain_focus", controller = controller})
	end
	local pollFailed = false
	local poll
	menu:registerEventHandler("index_browser_poll", function(self, event)
		if pollFailed then return true end
		local ok, err = pcall(poll)
		if not ok then pollFailed = true; status:setText("Browser error (see the console)"); log("SERVER BROWSER poll: " .. tostring(err)) end
		return true
	end)
	poll = function()
		local gen, busy, message = T6Index.Status()
		local n = T6Index.Count()
		if busy then status:setText("Asking UNC for lobbies ...")
		elseif message ~= "" then status:setText(message)
		elseif n == 0 then status:setText("No lobbies listed right now. Host one, or refresh.")
		elseif n == 1 then status:setText("1 lobby")
		else status:setText(string.format("%d lobbies", n)) end
		if not busy and gen ~= shownGen then shownGen = gen; build() end
		local joinText = T6Index.JoinText()
		joinLine:setText(joinText)
		askPinIfNeeded(menu, controller, joinText)
		showConnecting(menu, controller)
	end
	menu:addElement(LUI.UITimer.new(250, "index_browser_poll", false, menu))
	T6Index.ClearJoinText()
	build()
	Engine.Exec(controller, "servers")
	return menu
end

-- The Wii U widget, when this client's LUI has what it needs (CoD.ListBox).
local function loadWidget()
	if CoD.ListBox == nil then pcall(require, "T6.ListBox") end
	if CoD.ListBox == nil or type(CoD.ListBox.new) ~= "function" then
		log("SERVER BROWSER: no CoD.ListBox in this client; using the simple list")
		return false
	end
	local ok, err = pcall(require, "T6.UnboundPCServerList")
	if not ok or CoD.UnboundPCServerList == nil or LUI.createMenu.UnboundPCServerBrowser == nil then
		log("SERVER BROWSER: the Wii U browser widget did not load (" .. tostring(err) .. "); using the simple list")
		return false
	end
	ok, err = pcall(setupWidget)
	if not ok then
		log("SERVER BROWSER: the PC adapter failed (" .. tostring(err) .. "); using the simple list")
		return false
	end
	return true
end
IX.widgetReady = loadWidget()

-- The game restarted for a lobby's mod (joinserver, loadmod / unloadmod): the first main menu opens the
-- browser and runs that join again (T6Index.Rejoin answers once per run).
local function rejoinAfterRestart(menu, controller)
    if menu and T6Index.MatchmakingResume then
        local mode=T6Index.MatchmakingResume()
        if mode=="mp" or mode=="zm" then
            menu:registerEventHandler("unc_findmatch_resume",function(self)
                if self.uncFindMatchResumed then return true end
                self.uncFindMatchResumed=true
                -- Consume once even if unloading failed or the wrong frontend
                -- opened. Never send this path back through another restart.
                if (UIExpression.DvarString(nil,"fs_game") or "")~="" or
                    (CoD.isZombie and "zm" or "mp")~=mode then
                    log("FIND MATCH resume cancelled: stock "..mode.." frontend was not loaded.")
                    return true
                end
                mainMenu=self
                IX.openMatchmakingOnline(self,controller)
                return true
            end)
            menu:addElement(LUI.UITimer.new(750,"unc_findmatch_resume",true,menu))
            return
        end
    end
	if menu == nil or T6Index.Rejoin == nil then return end
	local command = T6Index.Rejoin()
	if command == nil or command == "" then return end
	menu:registerEventHandler("ub_rejoin", function(self, event)
		if self.ubRejoinTimer then self.ubRejoinTimer:close(); self.ubRejoinTimer = nil end
		if self.ubRejoined then return true end
		self.ubRejoined = true
		mainMenu = self
		local ok, err = pcall(function() self:openPopup(IX.widgetReady and identity or simpleIdentity, controller) end)
		if not ok then log("SERVER BROWSER rejoin: " .. tostring(err)) end
		Engine.Exec(controller, command)
		return true
	end)
	menu.ubRejoinTimer = LUI.UITimer.new(750, "ub_rejoin", false, menu)
	menu:addElement(menu.ubRejoinTimer)
end

-- ---------------------------------------------------------------------------------------------------------
-- The UNC ONLINE screen: what the main menu's ONLINE button opens when retail's MainLobby (the ONLINE lobby
-- below) does not open. It keeps that menu's shape: the button column on the left, the players-online
-- line under it, and puts UNC behind it:
--   SERVER BROWSER   the UNC SERVER BROWSER (retail's PUBLIC MATCH)
--   HOST MATCH       the UNC LOBBY window, then the hosted lobby UNC lists (retail's CUSTOM GAMES)
--   CREATE A CLASS   retail's class editor, CACChooseClass, and SCORESTREAKS, Rewards (Multiplayer)
-- The players-online line is UNC's head count (T6Index.Online, asked every 15 s); the same text is what
-- Engine.GetOnlinePlayerCountText gives retail's MainLobby label.
-- ---------------------------------------------------------------------------------------------------------
local function onlineCountText()
	local count = IX.onlineCount
	if count == nil then return "Asking UNC how many players are online ..." end
	return string.format("%d PLAYER%s ONLINE | %d LOBB%s", count[1], count[1] == 1 and "" or "S", count[2], count[2] == 1 and "Y" or "IES")
end
local function pollOnlineCount()
	local online, lobbies = T6Index.Online()
	if online ~= nil then IX.onlineCount = {online, lobbies} end
	return IX.onlineCount
end
Engine.GetOnlinePlayerCountText = function(...)
	pcall(pollOnlineCount)
	return onlineCountText()
end

-- UNC example: achievements/menu.lua

LUI.createMenu[onlineIdentity] = function(controller)
	local menu = CoD.Menu.New(onlineIdentity)
	menu:setOwner(controller)
	menu.controller = controller
	IX.onlineMenu = menu
    if IX.attachHeatmap then IX.attachHeatmap(menu) end
	menu:addTitle("UNC ONLINE")
	menu:addBackButton()
	menu:addSelectButton()
	local top = CoD.Menu.TitleHeight
	local list = CoD.ButtonList.new({leftAnchor = true, rightAnchor = false, left = 0, right = CoD.ButtonList.DefaultWidth,
		topAnchor = true, bottomAnchor = true, top = top, bottom = -CoD.ButtonPrompt.Height - 40})
	menu.buttonList = list
	menu:addElement(list)
	local function action(text, hint, eventName, handler)
		local button = list:addButton(text, hint)
		button.hintText = hint
		button:setActionEventName(eventName)
		menu:registerEventHandler(eventName, handler)
		return button
	end
	if IX.findMatchEnabled then
		action("FIND MATCH", "Join an available lobby or match, or host one.", "unc_find_match", function(m,e) openMatchmaking(m,e.controller or controller);return true end)
	end
	action("SERVER BROWSER", "Find and join a match on UNC: PC, Switch, Android and Wii U players.", "unc_online_browser", function(m, event)
		local c = event.controller or controller
		local ok, err = pcall(function() m:openPopup(IX.widgetReady and identity or simpleIdentity, c) end)
		if not ok then log("ONLINE SERVER BROWSER: " .. tostring(err)); IX.widgetReady = false; m:openPopup(simpleIdentity, c) end
		return true
	end)
	action("HOST MATCH", "Host a match other players find on UNC: public, or private with a PIN.", "unc_online_host", function(m, event)
		openHostSetup(m, event.controller or controller, function(text) m.ubNote:setText(text) end)
		return true
	end)
	if not CoD.isZombie then
		list:addSpacer(12)
		local cacButton = action("CREATE A CLASS", "Edit your custom classes.", "unc_online_cac", function(m, event)
			IX.openClassEditor(m, event.controller or controller)
			return true
		end)
		IX.applyCacLock(cacButton, IX.classEditorLock())
		local rewardsButton = action("SCORESTREAKS", "Choose your scorestreaks.", "unc_online_rewards", function(m, event)
			IX.openScorestreaks(m, event.controller or controller)
			return true
		end)
		IX.applyCacLock(rewardsButton, IX.scorestreaksLock(), "Choose your scorestreaks.")
		list:addSpacer(12)
		action(Engine.Localize("MENU_OPTIONS_CAPS"), Engine.Localize("MPUI_OPTIONS_DESC"), "unc_online_options", function(m, event)
			m:openPopup("OptionsMenu", event.controller or controller)
			return true
		end)
	end
-- UNC example: achievements/online.lua
	-- The players-online line, where retail's MainLobby has it: under the button column.
	menu.ubCount = label(menu, 0, 0, 760, 18, onlineCountText())
	menu.ubCount:setTopBottom(false, true, -CoD.ButtonPrompt.Height - 34, -CoD.ButtonPrompt.Height - 16)
	menu.ubNote = label(menu, 0, 0, 760, 15, "")
	menu.ubNote:setTopBottom(false, true, -CoD.ButtonPrompt.Height - 12, -CoD.ButtonPrompt.Height + 3)
	tint(menu.ubNote, ORANGE)
	-- UNC on the right.
	local x = CoD.ButtonList.DefaultWidth + 60
	local function side(y, h, text, color)
		local t = label(menu, x, top + y, 480, h, text)
		if color then tint(t, color) end
		return t
	end
	side(0, 22, "UNC | UNBOUND NETWORK CROSSPLAY")
	menu.ubPlayers = side(34, 22, "")
	menu.ubLobbies = side(62, 18, "", GREY)
	side(100, 18, "One list for PC, Switch, Android and Wii U.", GREY)
	side(124, 18, "No port forwarding: UNC opens the way, or relays it.", GREY)
	side(148, 18, "Server: " .. indexer(), GREY)
	local function refresh(m)
		local count = pollOnlineCount()
		m.ubCount:setText(onlineCountText())
		if count ~= nil then
			m.ubPlayers:setText(string.format("%d player%s online now", count[1], count[1] == 1 and "" or "s"))
			m.ubLobbies:setText(string.format("%d lobb%s listed", count[2], count[2] == 1 and "y" or "ies"))
		elseif indexer() == "" then
			m.ubPlayers:setText("No UNC server set (net_index).")
		else
			m.ubPlayers:setText("Asking UNC ...")
		end
	end
	menu:registerEventHandler("unc_online_tick", function(m, event)
		if not m.ubClosed then refresh(m) end
		return true
	end)
	menu:registerEventHandler("button_prompt_back", function(m, event)
		m.ubClosed = true
		if IX.onlineMenu == m then IX.onlineMenu = nil end
		CoD.Menu.goBack(m, event.controller or controller)
		return true
	end)
	menu:addElement(LUI.UITimer.new(500, "unc_online_tick", false, menu))
	refresh(menu)
	list:processEvent({name = "gain_focus", controller = controller})
	return menu
end

-- ---------------------------------------------------------------------------------------------------------
-- The ONLINE lobby: retail's own MainLobby (ui/t6/mainlobby.lua), opened as retail's
-- CoD.MainMenu.OpenMainLobby opens it but without the online check (OnlinePlayAvailable: a Live /
-- Demonware sign-in this port has not got). The session goes system-link, as retail's
-- CoD.SwitchToSystemLinkLobby sets it (switchlobbies.lua) without its party: UNC matches are system-link
-- sessions, so Create a Class edits the classes they use, everything unlocked. Its buttons:
--   PUBLIC MATCH (Zombies: MATCHMAKING) -> SERVER BROWSER
--   CUSTOM GAMES -> HOST MATCH (the UNC LOBBY window, then hosting)
--   + CREATE A CLASS, SCORESTREAKS (Multiplayer), after HOST MATCH
--   LEAGUE PLAY, COD TV, STORE, ELITE, BARRACKS / LEADERBOARDS, SOLO (Zombies; a Live lobby):
--   hidden (not on UNC); THEATER and COD TV are restored below (their stock menus).
-- Like retail's OpenMainLobby, the lobby takes the main menu's place: the main menu closes, and MainLobby's
-- Back (CoD.MainLobby.GoBack, previous menu MainMenu) opens it again. Its players-online line is UNC's
-- count (Engine.GetOnlinePlayerCountText above). When MainLobby does not open, the UNC ONLINE screen
-- (onlineIdentity) does instead.
-- ---------------------------------------------------------------------------------------------------------
local function enterUncSession()
    if Engine.T6RIsSwitch ~= nil and Engine.T6RIsSwitch() then Engine.SetDvar("net_lan_only", 0) end
	pcall(Engine.SessionModeSetOnlineGame, false)
	pcall(Engine.SessionModeSetSystemLink, true)
	if CoD.GAMEMODE_PRIVATE_MATCH ~= nil then pcall(Engine.GameModeSetMode, CoD.GAMEMODE_PRIVATE_MATCH) end
end

-- A lobby started with stock's CoD.SwitchToPrivateLobby (switchlobbies.lua: the private ONLINE party), as a mod's own
-- PLAY does (tm_transit_tessie's PLAY WITH FRIENDS; on Plutonium it hosts a public match): without Demonware that party
-- is an online session this port cannot run (sSessionModeState 0x1c: PartyHost_StartParty's hosted-party branch, the
-- migration ping, then MatchRecord_InitMatchDataInternal crashed in SV_SpawnServer, zm_20261121_015105_7c96.log). It
-- takes the UNC host route instead, as HOST UNC LOBBY does (hostServerLobby): a system-link session, listed on UNC as a
-- public lobby (no PIN), and stock's SwitchToSystemLinkLobby for the party. A caller that checks the session then opens
-- the system-link lobby (PrivateLocalGameLobby), as the mod does.
IX.installPrivateLobbyRoute = function()
	if IX.privateLobbyRouted or CoD.SwitchToPrivateLobby == nil or type(CoD.SwitchToSystemLinkLobby) ~= "function" then
		return
	end
	IX.privateLobbyRouted = true
	CoD.SwitchToPrivateLobby = function(controller, ...)
		log("SwitchToPrivateLobby: hosting a public UNC lobby instead (system-link session, listed)")
		enterUncSession()
		Engine.SetDvar("net_matchmaking_playlist", "")
		Engine.SetDvar("net_index_pin", "")
		Engine.ExecNow(controller or 0, "set net_index_menuhost 1\n")
		return CoD.SwitchToSystemLinkLobby(controller, ...)
	end
end
pcall(IX.installPrivateLobbyRoute)

-- (fields of IX: the UNC ONLINE screen above calls them too)
-- NOT RETAIL: Create a Class is the retail unlockable feature_cac, so a recruit cannot open the class
-- editor with every item still locked. Both entry points (the ONLINE screen and MainLobby) go through
-- IX.openClassEditor, and the in-game Select Class asks the same rule as Engine.UNC_ClassEditorLock
-- (lui_cod_init.cpp): the HUD runs in its own LUI state, where this table does not exist.
-- T6Index.ClassLock answers from the earned profile: 0 open, > 0 the level it unlocks at, -1 no
-- readable profile. Unreadable means shut, never the stock IsItemLocked fallback (that one answers
-- from whatever profile the session mounted, and says "not locked" in system link). The fork keeps it
-- shut through the first four ranks (asked on 2026-12-06, down from eleven) and stock retail opens it
-- at level 4 (the item table's feature_cac): both live in UNC_ClassEditorLock_NotRetail, so the
-- padlock here and the Select Class lock there never disagree.
IX.classEditorLock = function()
	if T6Index == nil or type(T6Index.ClassLock) ~= "function" then return 0 end
	local ok, value = pcall(T6Index.ClassLock)
	local level = ok and (tonumber(value) or -1) or -1
	if level == 0 then return nil end
	return level > 0 and level or 0
end

-- NOT RETAIL (2026-12-16): Scorestreaks follows the same gate as Create a Class, through level 5.
IX.scorestreaksLock = function()
	if T6Index == nil or type(T6Index.ScorestreaksLock) ~= "function" then return 0 end
	local ok, value = pcall(T6Index.ScorestreaksLock)
	local level = ok and (tonumber(value) or -1) or -1
	if level == 0 then return nil end
	return level > 0 and level or 0
end

-- NOT RETAIL: a locked entry uses the game's own locked-button look, CoD.CoD9Button.Lock
-- (ui/T6/CoD9Button.lua): disable() puts the label in its disabled animation state, which stays grey
-- even while the entry has focus, and adds the stock "lock" material as a UIImage on the button, so
-- the padlock is the same one the Barracks and the other locked options draw. Retail anchors that
-- image to the button's right edge; here it moves next to the label, which is where the locked
-- entries of this list read best.
IX.applyCacLock = function(button, lockLevel, unlockedHint)
	if button == nil then return end
	if lockLevel ~= nil then
		if not button.uncCacLocked then
			-- LOCKREFRESH-20261217: the stock lobby may have put its own padlock on the button already
			-- (CoD.SetupButtonLock); a second lock() would orphan that image, which then never went away.
			if button.lockImage == nil and type(button.lock) == "function" then
				button:lock()
			else
				button:disable()
			end
			button.uncCacLocked = true
		end
		local icon = button.lockImage
		if icon ~= nil and button.container ~= nil and button.container.textWidth ~= nil then
			local width = 20
			icon:setLeftRight(true, false, button.container.textWidth + 10, button.container.textWidth + 10 + width)
			icon:setTopBottom(false, false, -width / 2, width / 2)
		end
		button.hintText = lockLevel > 0 and ("Unlocks at level " .. lockLevel .. ".") or "Locked."
	else
		-- LOCKREFRESH-20261217: any padlock goes when the gate is open, the stock one included.
		if button.uncCacLocked or button.lockImage ~= nil then
			if button.lockImage ~= nil then
				button.lockImage:close()
				button.lockImage = nil
			end
			if type(button.enable) == "function" then button:enable() end
			button.uncCacLocked = nil
		end
		button.hintText = unlockedHint or "Edit your custom classes."
	end
end

IX.openClassEditor = function(menu, controller)
	controller = controller or 0
	local lockLevel = IX.classEditorLock()
	if lockLevel ~= nil then
		log("CREATE A CLASS: locked until level " .. tostring(lockLevel))
		return nil
	end
	enterUncSession()
	local popup
	local ok, err = pcall(function() popup = menu:openPopup("CACChooseClass", controller) end)
	if not ok then log("CREATE A CLASS: " .. tostring(err)) end
	return popup
end
local openClassEditor = IX.openClassEditor

-- NOT RETAIL: the public/party lobby's own CREATE A CLASS button runs CoD.GameLobby.Button_CAC, which
-- asks UIExpression.IsItemLocked -- that answers "not locked" in system link, so the editor opened
-- there while the frontend entry was padlocked. Same rule as IX.openClassEditor. Installed lazily
-- because the stock GameLobby module may load after this file.
IX.installLobbyCacGate = function()
	local lobby = CoD.GameLobby
	if lobby == nil or type(lobby.Button_CAC) ~= "function" or lobby.uncCacGate then return end
	lobby.uncCacGate = true
			local stockButtonCAC = lobby.Button_CAC
	lobby.Button_CAC = function(menu, event)
		local lockLevel = IX.classEditorLock()
		if lockLevel ~= nil then
			log("CREATE A CLASS: locked until level " .. tostring(lockLevel))
			return true
		end
		return stockButtonCAC(menu, event)
	end
end

-- NOT RETAIL (2026-12-16): same gate for the stock lobby SCORESTREAKS buttons, which ask
-- CoD.CheckButtonLock (that answers "not locked" in system link) instead of the earned profile.
IX.installLobbyRewardsGate = function()
	local function gate(owner, key)
		if owner == nil or type(owner[key]) ~= "function" then return end
		local marker = "uncRewardsGate_" .. key
		if owner[marker] then return end
		owner[marker] = true
		local stock = owner[key]
		owner[key] = function(menu, event)
			local lockLevel = IX.scorestreaksLock()
			if lockLevel ~= nil then
				log("SCORESTREAKS: locked until level " .. tostring(lockLevel))
				return true
			end
			return stock(menu, event)
		end
	end
	gate(CoD.GameLobby, "Button_Rewards")
	gate(CoD.GameLobby, "OpenRewards")
	gate(CoD.PartyLobby, "Button_Rewards")
	gate(CoD.PartyLobby, "OpenRewards")
	local party = CoD.PartyLobby
	if party ~= nil then
		for _, key in ipairs({"PopulateButtons", "PopulateButtons_Multiplayer", "PopulateButtonPaneElements", "UpdateButtonPaneButtonVisibility"}) do
			local marker = "uncRewardsLock_" .. key
			local original = party[key]
			if type(original) == "function" and not party[marker] then
				party[marker] = true
				party[key] = function(pane, ...)
					local result = original(pane, ...)
					local body = pane and (pane.body or (pane.buttonPane and pane.buttonPane.body))
					if body ~= nil and body.rewardsButton ~= nil then
						IX.applyCacLock(body.rewardsButton, IX.scorestreaksLock(), "Choose your scorestreaks.")
					end
					return result
				end
			end
		end
	end
end

IX.openScorestreaks = function(menu, controller)
	local lockLevel = IX.scorestreaksLock()
	if lockLevel ~= nil then
		log("SCORESTREAKS: locked until level " .. tostring(lockLevel))
		return nil
	end
	enterUncSession()
	local popup
	local ok, err = pcall(function() popup = menu:openPopup("Rewards", controller) end)
	if not ok then log("SCORESTREAKS: " .. tostring(err)) end
	return popup
end
local openScorestreaks = IX.openScorestreaks

local function hideButton(button)
	if button ~= nil and button.getParent ~= nil and button:getParent() ~= nil then button:close() end
end
-- NOT RETAIL (2026-12-12): a lista do lobby de Zombies, na ordem pedida:
--   BARRACKS / ACHIEVEMENTS (when installed) / OPTIONS
-- BARRACKS e' a tela de LEADERBOARDS do modo (o mesmo open_barracks) com o nome do original.
-- NOT RETAIL (2026-12-15): READY UP is kept, at the top of the list (JF's removal of it, 2026-12-12, was
-- reverted at the user's request). It is ToeKnee's uncReadyButton (addLobbySettingsButton); a stock
-- readyupButton is closed only when his is there, so there are never two.
IX.styleZombieLobby = function(pane)
	if not CoD.isZombie or pane == nil then return end
	local body = pane.body or (pane.buttonPane and pane.buttonPane.body)
	if body == nil or body.buttonList == nil then return end
	local list = body.buttonList
-- UNC example: achievements/lobby.lua
	if not IX.openLeaderboards then hideButton(body.barracksButton)
	elseif body.barracksButton ~= nil then
		setLabel(body.barracksButton, "BARRACKS")
		body.barracksButton.hintText = "Your Zombies records: one table per statistic."
	end
	local spacer = body.uncZmLobbySpacer
	if spacer == nil then
		spacer = LUI.UIElement.new()
		spacer:setTopBottom(true, false, 0, 12)
		body.uncZmLobbySpacer = spacer
	end
	-- NOT RETAIL (2026-12-15): in Grief and Turned the stock PublicGameLobby.Update closes READY UP, as
	-- retail had no ready votes there; the host starts those modes without votes (cl_party_frame.cpp).
	if body.uncReadyButton ~= nil and body.readyupButton ~= nil and body.readyupButton ~= body.uncReadyButton then
		pcall(function() body.readyupButton:close() end)
		body.readyupButton = nil
	end
	local ordered = {body.uncReadyButton or body.readyupButton, IX.openLeaderboards and body.barracksButton or nil, body.uncAchievements, spacer,
		body.optionsButton or body.uncOptionsButton}
	local orderedCount = 5   -- numeric loops: READY UP (or another button) may be nil, and ipairs stops at a nil
	-- NOT RETAIL (2026-12-12): a ancora e' o primeiro filho que NAO esta' na lista. Antes ela era
	-- `list:getFirstChild()`: na segunda chamada o BARRACKS ja' era o primeiro, ele era fechado e o
	-- `addElementBefore` estourava ("Element has no parent!"), entao o BARRACKS sumia do lobby.
	local function inOrdered(element)
		for i = 1, orderedCount do
			if ordered[i] ~= nil and ordered[i] == element then return true end
		end
		return false
	end
	local anchor = nil
	local child = list:getFirstChild()
	while child ~= nil and anchor == nil do
		if not inOrdered(child) then anchor = child end
		child = child:getNextSibling()
	end
	-- NOT RETAIL (2026-12-16): the host's START MATCH stays the first button (stock order); the lobby's own
	-- buttons go right after it. Before, they went in front of the first stock button, START MATCH included.
	local start = body.startMatchButton
	local previous = (start ~= nil and start:getParent() == list and not inOrdered(start)) and start or nil
	for i = 1, orderedCount do
		local element = ordered[i]
		if element ~= nil then
			if element:getParent() ~= nil then element:close() end
			if previous ~= nil then
				element:addElementAfter(previous)
			elseif anchor ~= nil and anchor:getParent() ~= nil then
				element:addElementBefore(anchor)
			else
				list:addElement(element)
			end
			previous = element
		end
	end
	if list.setLayoutCached ~= nil then list:setLayoutCached(false) end
	if LUI.UIVerticalList ~= nil and LUI.UIVerticalList.UpdateNavigation ~= nil then
		LUI.UIVerticalList.UpdateNavigation(list)
	end
	-- O numero de vagas do lobby ("N Players (M Max)" e as linhas "Searching for player"): um log
	-- por mudanca, para conferir no cliente se o modo esta' pedindo uma vaga a mais que os 4 do mapa.
	-- NOT RETAIL (2026-12-12): Engine.PartyGetMaxPlayerCount ainda nao esta' transcrito, entao a
	-- leitura vai em pcall; sem isso o erro abortava o fim da funcao a cada PopulateButtons.
	local okCount, players, slots = pcall(function()
		return Engine.PartyGetPlayerCount(), Engine.PartyGetMaxPlayerCount()
	end)
	if okCount and players ~= nil and slots ~= nil then
		local stamp = tostring(players) .. "/" .. tostring(slots)
		if body.uncZmCountLogged ~= stamp then
			body.uncZmCountLogged = stamp
			log("ZM LOBBY: players=" .. stamp .. " party_maxplayers=" ..
				tostring(UIExpression.DvarInt(nil, "party_maxplayers")))
		end
	end
end

-- NOT RETAIL (LOCKREFRESH-20261217): the party lobby's CREATE A CLASS and SCORESTREAKS padlocks. The gate
-- changes during a lobby (the host's UNLOCK ALL, a level gained), and retail rebuilds the buttons only on its
-- own events, so a 1 s timer on the button list re-applies them; IX.applyCacLock does nothing when the state
-- is unchanged. The stock CREATE A CLASS hint comes back when the padlock goes.
IX.refreshLobbyLocks = function(body)
    if body == nil then return end
    local cac = body.createAClassButton
    if cac ~= nil then
        if not cac.uncCacLocked then cac.uncStockHint = cac.hintText end
        IX.applyCacLock(cac, IX.classEditorLock(), cac.uncStockHint)
    end
    if body.rewardsButton ~= nil then
        IX.applyCacLock(body.rewardsButton, IX.scorestreaksLock(), "Choose your scorestreaks.")
    end
end

IX.watchLobbyLocks = function(body)
    if body == nil or body.uncLockWatch or CoD.isZombie or LUI.UITimer == nil then return end
    if body.createAClassButton == nil and body.rewardsButton == nil then return end
    body.uncLockWatch = true
    body:registerEventHandler("unc_lobby_lock_tick", function(element, event)
        pcall(IX.refreshLobbyLocks, element)
        return true
    end)
    body:addElement(LUI.UITimer.new(1000, "unc_lobby_lock_tick", false, body))
end

local function hideUnsupportedStats(menu)
    local body=menu and (menu.body or (menu.buttonPane and menu.buttonPane.body))
    if not body then return end
    -- NOT RETAIL: the party lobby's CREATE A CLASS and SCORESTREAKS follow the same padlocks as the frontend.
    IX.installLobbyCacGate()
    IX.installLobbyRewardsGate()
    -- LOCKREFRESH-20261217: both padlocks follow the gate both ways. CREATE A CLASS used to be locked here
    -- but never unlocked, so a low-level host who turned the lobby's UNLOCK ALL on kept the padlock.
    IX.refreshLobbyLocks(body)
    IX.watchLobbyLocks(body)
    -- NOT RETAIL: BARRACKS stays. The emblem seam returns "no set, no icons" for every call
    -- (lui_cod_mp_seam_client.cpp), so CoD.SetupBarracksNew and the Barracks menus open offline.
    hideButton(body.lobbyLeaderboardButton)
    if body.buttonList and not body.optionsButton then
        local kind=T6Index.Lobby()
        if (tonumber(kind) or 0)~=0 then
            if not body.uncOptionsButton then
                body.uncOptionsButton=body.buttonList:addButton(Engine.Localize("MENU_OPTIONS_CAPS"),Engine.Localize("MPUI_OPTIONS_DESC"))
                body.uncOptionsButton:registerEventHandler("button_action",function(button,event)
                    local owner=button
                    while owner and type(owner.openPopup)~="function" do owner=owner:getParent() end
                    if owner then owner:openPopup("OptionsMenu",event.controller or 0) end
                    return true
                end)
            elseif body.uncOptionsButton:getParent()~=body.buttonList then
                body.uncOptionsButton:close()
                body.buttonList:addElement(body.uncOptionsButton)
            end
        end
    end
    if body.mapVoter then body.mapVoter.focusResetElement=body.createAClassButton or body.startMatchButton end
    if body.buttonList and LUI.UIVerticalList and LUI.UIVerticalList.UpdateNavigation then
        LUI.UIVerticalList.UpdateNavigation(body.buttonList)
    end
    if CoD.isZombie then
        local ok, err = pcall(IX.styleZombieLobby, menu)
        if not ok then log("ZM LOBBY list: " .. tostring(err)) end
    end
end
-- Stock lobby constructors return the menu, but population/update callbacks
-- receive its button pane. Apply to both shapes, including later rebuilds.
for _,name in ipairs({"PublicGameLobby","PrivateGameLobby","PrivateLocalGameLobby"}) do
    local lobby=CoD[name]
    if lobby then
        for _,key in ipairs({"PopulateButtons","PopulateButtonPaneElements","UpdateButtonPaneButtonVisibility"}) do
            local original=lobby[key]
            if type(original)=="function" then lobby[key]=function(pane,...)
                local result=original(pane,...)
                hideUnsupportedStats(pane)
                return result
            end end
        end
    end
end
for _,name in ipairs({"PublicGameLobby","PrivateGameLobby","PrivateLocalGameLobby"}) do
    local original=LUI.createMenu[name]
    if original then LUI.createMenu[name]=function(...)
        local menu=original(...);hideUnsupportedStats(menu);return menu
    end end
end

-- After retail fills or updates MainLobby's buttons (pane = its button pane, pane.body.buttonList).
local function uncLobbyButtons(pane)
	IX.installPlaylistGate()
	IX.installLobbyRewardsGate()
	local body = pane and pane.body
	if body == nil or body.buttonList == nil or (IX.onlineLobby == nil and not IX.openingOnline) then return end
	IX.onlinePane = pane
	local list = body.buttonList
	if body.matchmakingButton ~= nil then
		setLabel(body.matchmakingButton, "MATCHMAKING")
		body.matchmakingButton.hintText = CoD.isZombie and "Choose a map and mode on the globe, then join or host a match." or "Choose a playlist and automatically join or host a match."
	end
	if body.customGamesButton ~= nil then
		setLabel(body.customGamesButton, CoD.isZombie and "HOST MATCH" or "HOST A MATCH")
		body.customGamesButton.hintText = "Host a match other players find on UNC: public, or private with a PIN."
	end
	-- not on UNC (Zombies' SOLO is a Live lobby), and Zombies' spacers around them. THEATER stays:
	-- its stock lobby and the local OpenNetStorage films do not need the retail Live service.
	-- BARRACKS stays too: the emblem seam answers offline (lui_cod_mp_seam_client.cpp).
	-- COD TV stays too (COD TV in the main menu, ML.OpenCODTV below): its screen here is the local film
	-- list, because the stock CODTv waits on the fileshare/Demonware service.
	-- NOT RETAIL (2026-12-15): THEATER and COD TV are hidden too, until they are brought back (the user's
	-- request); their entries are also out of the column orders below, which would re-add them.
	for _, key in ipairs({"leaguePlayButton", "ingameStoreButton", "eliteAppButton",
			"soloPlayButton", "customSpacer", "theaterButton", "codtvButton"}) do
		hideButton(body[key])
	end
	if pane.uncBrowserButton == nil then
        pane.uncBrowserButton=list:addButton("SERVER BROWSER")
        pane.uncBrowserButton:setActionEventName("unc_matchmaking_browser")
        pane:registerEventHandler("unc_matchmaking_browser",function(m,e)
            IX.onlineLobby:openPopup(IX.widgetReady and identity or simpleIdentity,e.controller or 0)
            return true
        end)
    end
	if pane.uncBrowserButton and body.matchmakingButton and body.matchmakingButton:getParent()==list and
		body.matchmakingButton:getNextSibling() ~= pane.uncBrowserButton then
        pane.uncBrowserButton:close()
        pane.uncBrowserButton:addElementAfter(body.matchmakingButton)
    end
	-- SERVER BROWSER takes FIND MATCH's place while it is off (IX.findMatchEnabled), focus included:
	-- the stock MainLobby gives a controller's first focus to body.matchmakingButton.
	local hidden = body.matchmakingButton
	if not IX.findMatchEnabled and hidden ~= nil then
		hideButton(hidden)
		if not hidden.uncFocusRedirect then
			hidden.uncFocusRedirect = true
			local processEvent = hidden.processEvent
			hidden.processEvent = function(self, event)
				local browser = pane.uncBrowserButton
				if event ~= nil and event.name == "gain_focus" and browser ~= nil and browser:getParent() ~= nil then
					return browser:processEvent(event)
				end
				return processEvent(self, event)
			end
		end
		-- If it had the focus already, nothing in the list has it now.
		if CoD.useController and pane.uncBrowserButton ~= nil and pane.uncBrowserButton:getParent() == list then
			local child, focused = list:getFirstChild(), false
			while child ~= nil and not focused do
				local ok, inFocus = pcall(child.isInFocus, child)
				focused = ok and inFocus
				child = child:getNextSibling()
			end
			if not focused then pane.uncBrowserButton:processEvent({name = "gain_focus"}) end
		end
	end
-- UNC example: achievements/button.lua
	if not T6Index.Progress then hideButton(body.barracksButton) end
	-- Zombies: BARRACKS stays in the lobby (it was hidden here). The stock button opens through the
	-- open_barracks guard that IX.guardBarracksButton installs on MainLobby; when the stock lobby has
	-- no such button, this one is created with the same event.
	-- NOT RETAIL (2026-12-12): no Zombies o botao chama LEADERBOARDS, como no original; ele abre as
	-- telas do proprio jogo (LeaderboardCarouselZM e LeaderboardZM), com os dados locais ligados nelas.
	if CoD.isZombie and not IX.openLeaderboards then hideButton(body.barracksButton)
	elseif CoD.isZombie then
		-- O botao chama BARRACKS, como no original; ele abre a tela de LEADERBOARDS do modo.
		if body.barracksButton == nil then
			body.barracksButton = list:addButton("BARRACKS")
			body.barracksButton.hintText = "Your Zombies records: one table per statistic."
			body.barracksButton:setActionEventName("open_barracks")
		elseif body.barracksButton:getParent() ~= nil then
			setLabel(body.barracksButton, "BARRACKS")
			body.barracksButton.hintText = "Your Zombies records: one table per statistic."
		end
	end
	local after = body.customGamesButton
	if not CoD.isZombie and after ~= nil and after:getParent() == list then
		if pane.uncCacButton == nil then
			pane.uncCacButton = list:addButton("CREATE A CLASS")
			pane.uncCacButton:setActionEventName("unc_open_cac")
			pane.uncRewardsButton = list:addButton("SCORESTREAKS")
			pane.uncRewardsButton.hintText = "Choose your scorestreaks."
			pane.uncRewardsButton:setActionEventName("unc_open_rewards")
		end
		-- The hint and the padlock follow the earned rank on every rebuild, not only the first one.
		if pane.uncRewardsButton ~= nil then
			local rewardsLock = IX.scorestreaksLock()
			IX.applyCacLock(pane.uncRewardsButton, rewardsLock, "Choose your scorestreaks.")
			if IX.uncRewardsGateLogged ~= tostring(rewardsLock) then
				IX.uncRewardsGateLogged = tostring(rewardsLock)
				log("SCORESTREAKS: " .. (rewardsLock ~= nil and ("locked until level " .. rewardsLock) or "unlocked"))
			end
		end
		if pane.uncCacButton ~= nil then
			local lockLevel = IX.classEditorLock()
			IX.applyCacLock(pane.uncCacButton, lockLevel)
			if IX.uncCacGateLogged ~= tostring(lockLevel) then
				IX.uncCacGateLogged = tostring(lockLevel)
				-- The item table (UIExpression.GetItemUnlockLevel, 0-based) is stock retail; the gate
				-- raises it to IX.cacUnlockLevel for the fork, so log both.
				local stockLevel = nil
				if type(UIExpression.GetItemUnlockLevel) == "function" then
					local item = UIExpression.GetItemIndex(0, "FEATURE_CREATE_A_CLASS")
					local ok, value = pcall(UIExpression.GetItemUnlockLevel, 0, item)
					stockLevel = ok and tonumber(value) or nil
				end
				log("CREATE A CLASS: " .. (lockLevel ~= nil and ("locked until level " .. lockLevel) or "unlocked") ..
					(stockLevel ~= nil and (" (item unlock: level " .. (stockLevel + 1) .. ")") or ""))
			end
		end
		-- MODS here opens the same window the main menu's MODS button opens (ui/t6/unboundmods.lua).
		if pane.uncModsButton == nil then
			pane.uncModsButton = list:addButton("MODS")
			pane.uncModsButton.hintText = "Browse, load, switch or unload a mod. The PC loader restarts the game."
			pane.uncModsButton:setActionEventName("unc_lobby_mods")
			pane:registerEventHandler("unc_lobby_mods", function(m, event)
				local lobby = IX.onlineLobby
				local controller = (event and event.controller) or 0
				if lobby ~= nil then
					local ok, err = pcall(function() lobby:openPopup("UnboundMods", controller) end)
					if not ok then log("MODS: " .. tostring(err)) end
				end
				return true
			end)
		end
		-- The column, in the order asked for on 2026-12-03:
		--   MATCHMAKING / SERVER BROWSER / HOST A MATCH
		--   CREATE A CLASS / SCORESTREAKS / BARRACKS
		--   THEATER / CODTV / MODS / OPTIONS
		-- BARRACKS stays in the loadout group: it is the only way into the Barracks, where the
		-- calling cards and the emblem editor live. The stock buttons are moved, not re-created,
		-- so their own handlers, hints and prompts come along.
		if not pane.uncLoadoutSpacer then
			local function spacer()
				local element = LUI.UIElement.new()
				element:setTopBottom(true, false, 0, 12)
				return element
			end
			pane.uncLoadoutSpacer = spacer()
			pane.uncOptionsSpacer = spacer()
		end
		local ordered = {
			body.matchmakingButton,
			pane.uncBrowserButton,
			body.customGamesButton,
			pane.uncLoadoutSpacer,
			pane.uncCacButton,
			pane.uncRewardsButton,
			T6Index.Progress and body.barracksButton or nil,
			pane.uncAchievements,
			pane.uncOptionsSpacer,
			pane.uncModsButton,
			body.optionsButton,
		}
		local previous = nil
		for index = 1, 11 do
			local button = ordered[index]
			if button ~= nil then
				if previous ~= nil then
					if button:getParent() then button:close() end
					button:addElementAfter(previous)
				end
				previous = button
			end
		end
	end
	-- Zombies: the same grouping as the Multiplayer column, with the Zombies screens kept.
	--   FIND MATCH / SERVER BROWSER / HOST MATCH
	--   BARRACKS / ACHIEVEMENTS
	--   CODTV / THEATER / OPTIONS
	if CoD.isZombie then
		if pane.uncZmSpacerA == nil then
			local function spacer()
				local element = LUI.UIElement.new()
				element:setTopBottom(true, false, 0, 12)
				return element
			end
			pane.uncZmSpacerA = spacer()
			pane.uncZmSpacerB = spacer()
		end
		local ordered = {
			body.matchmakingButton,
			pane.uncBrowserButton,
			body.customGamesButton,
			pane.uncZmSpacerA,
			IX.openLeaderboards and body.barracksButton or nil,
			pane.uncAchievements,
			pane.uncZmSpacerB,
			body.optionsButton,
		}
		local previous = nil
		for index = 1, 8 do
			local button = ordered[index]
			if button ~= nil then
				if previous ~= nil then
					if button:getParent() then button:close() end
					button:addElementAfter(previous)
				end
				previous = button
			end
		end
	end
	if list.setLayoutCached ~= nil then list:setLayoutCached(false) end
	if LUI.UIVerticalList ~= nil and LUI.UIVerticalList.UpdateNavigation ~= nil then LUI.UIVerticalList.UpdateNavigation(list) end
end

local ML = CoD.MainLobby
if ML ~= nil then
	ML.OpenPlayerMatchPartyLobby = function(self, event)
		local c = (event and event.controller) or 0
		openMatchmaking(self,c)
		return true
	end
	ML.OpenCustomGamesLobby = function(self, event)
		openHostSetup(self, (event and event.controller) or 0, function(text) log("HOST MATCH: " .. tostring(text)) end)
		return true
	end
	-- THEATER: the stock TheaterLobby is the Theater screen, and the stock
	-- CODTv is the film list (its LOCAL FILMS carousel reads demos/, see
	-- IX.attachLocalFilmsToCodtv).  A film copied there has no lobby level
	-- load behind it, so load the map zone it was recorded on first;
	-- otherwise its configstrings are missing and Demo_Play_f stops with
	-- EXE_CONFIGSTRINGMISMATCH.  The map/gametype come from the recorded name
	-- (tdm_mp_raid_...), or from unc_local_demo_map / unc_local_demo_gametype.
	local function playLocalFilm(controller, film, map, gametype)
		-- NOT RETAIL (2026-12-08): linha de entrada. As duas linhas de Exec abaixo so' enfileiram
		-- o comando, entao este log e' o unico jeito de saber se o clique no cartao chegou aqui;
		-- sem ele, um log sem "THEATER local film" nao diz se o filme nao abriu ou se travou antes.
		log("THEATER local film: start " .. tostring(film) .. " map " .. tostring(map))
		-- demo_play needs a client session; the stock theater button created
		-- it here.  It does not use the fileshare service, so it works offline.
		if type(CoD.SwitchToTheaterLobby) == "function" then
			local sok, serr = pcall(CoD.SwitchToTheaterLobby, controller)
			if not sok then log("THEATER session: " .. tostring(serr)) end
		end
		film = film or UIExpression.DvarString(nil, "unc_local_demo")
		if film == nil or film == "" then
			log("THEATER local film: no film selected")
			return
		end
		if map == nil or map == "" then map = UIExpression.DvarString(nil, "unc_local_demo_map") or "" end
		if gametype == nil or gametype == "" then gametype = UIExpression.DvarString(nil, "unc_local_demo_gametype") or "tdm" end
		Engine.SetDvar("ui_mapname", map)
		Engine.SetDvar("ui_gametype", gametype)
		if map ~= "" then
			Engine.Exec(controller, "unc_load_demo_map " .. map .. " " .. gametype)
		end
		Engine.SetDvar("ui_demoname", film)
		Engine.Exec(controller, "demo_play " .. film)
		log("THEATER local film: " .. film .. " (map " .. map .. ", " .. gametype .. ")")
	end
	local function localDemos()
		local names, seen = {}, {}
		local ok, list = pcall(function() return Engine.GetLocalDemoList() end)
		if ok and type(list) == "table" then
			for _, name in ipairs(list) do
				if type(name) == "string" and name ~= "" and not seen[name] then
					seen[name] = true
					table.insert(names, name)
				end
			end
		end
		local chosen = UIExpression.DvarString(nil, "unc_local_demo")
		if chosen ~= nil and chosen ~= "" and not seen[chosen] then table.insert(names, chosen) end
		table.sort(names)
		return names
	end
	-- NOT RETAIL (2026-12-05): the stock CODTv fills its carousels from the fileshare service
	-- (Demonware), which this client has not got, so its roots open with no cards. Films in demos/ appear in the
	-- stock carousel under LOCAL FILMS, and a card plays its film through the local demo path.
	IX.localDemoNames = localDemos
	IX.playLocalFilm = playLocalFilm
	-- NOT RETAIL (2026-12-07): o CODTv offline nao tem categorias. As pastas stock vem do fileshare
	-- (Demonware) e chegam vazias, entao a tela abria com um vao e um cartao "Empty". O carrossel passa
	-- a ser montado aqui com as categorias locais, sempre as duas:
	--   LOCAL FILMS   -> <exe>\demos\*.demo       (Engine.GetLocalDemoList)
	--   PROFILE SHOTS -> <exe>\screenshots\*.bmp (Engine.GetLocalScreenshotList, escrito pelo hold R)
	-- Cada categoria mostra seus cartoes; sem arquivo, um cartao diz o que fazer para ter um.
	IX.codtvSizeText = function(bytes)
		bytes = tonumber(bytes) or 0
		if bytes >= 1024 * 1024 then return string.format("%.1f MB", bytes / (1024 * 1024)) end
		if bytes >= 1024 then return string.format("%d KB", math.floor(bytes / 1024)) end
		return string.format("%d B", bytes)
	end

	-- NOT RETAIL (2026-12-07): o cupom de prompts do CODTv. O stock limpa as duas barras antes de
	-- cada cartao (CardGainFocus / FolderCardGainFocus, codtv.dec.lua:60-90); sem isso, cada
	-- gain_focus empilhava outro "ESC Back" (o bug da captura).
	IX.codtvPrompts = function(menu, hint, select)
		if menu == nil then return end
		if menu.rightButtonPromptBar ~= nil then menu.rightButtonPromptBar:removeAllChildren() end
		if menu.leftButtonPromptBar ~= nil then menu.leftButtonPromptBar:removeAllChildren() end
		menu:addBackButton()
		if select and type(menu.addSelectButton) == "function" then menu:addSelectButton() end
		if menu.hintText ~= nil then menu.hintText:updateHintText(hint or "") end
	end

	-- NOT RETAIL (2026-12-07): o CODTv offline nao tem categorias. As pastas stock vem do fileshare
	-- (Demonware) e chegam vazias, entao a tela abria com um vao e um cartao "Empty". O carrossel e'
	-- montado aqui com as categorias locais, sempre as duas:
	--   LOCAL FILMS   -> <exe>\demos\*.demo       (Engine.GetLocalDemoList)
	--   PROFILE SHOTS -> <exe>\screenshots\*.bmp (Engine.GetLocalScreenshotList, escrito pelo hold R)
	-- Cada carrossel segue o stock (CODTv.dec.lua:1451-1512): o titulo desce para baixo da fileira de
	-- cartoes e o horizontalList ganha os handlers de carrossel. A miniatura de um shot e' o material
	-- que o engine monta do BMP (Engine.GetLocalScreenshotMaterial).
	IX.attachLocalFilmsToCodtv = function(menu, controller)
		if menu == nil or menu.m_cardCarouselList == nil or CoD.Codtv == nil then return end
		local root = menu.m_rootRef
		if root ~= nil and root ~= "community" and root ~= "recents" and root ~= "theater" and
			root ~= "combatrecord" then return end
		local list = menu.m_cardCarouselList
		local function newCarousel(title)
			local made = list:addCardCarousel(UIExpression.ToUpper(nil, title))
			if made == nil then return nil end
			made.codtv = menu
			made.uncTitle = UIExpression.ToUpper(nil, title)
			-- O titulo de cada carrossel e' um elemento proprio da lista: sem esta animacao ele fica
			-- em cima da fileira de cartoes e a tela toda parece deslocada.
			if made.title ~= nil and CoD.CardCarousel ~= nil then
				local titleTop = list.cardCarouselSize + 50
				made.title:registerAnimationState("default", {
					leftAnchor = true,
					rightAnchor = false,
					left = 0,
					right = 0,
					topAnchor = true,
					bottomAnchor = false,
					top = titleTop,
					bottom = titleTop + CoD.CardCarousel.TitleSize,
					font = CoD.fonts.Big
				})
				made.title:animateToState("default")
			end
			if made.horizontalList ~= nil then
				made.horizontalList:registerEventHandler("gain_focus", CoD.Codtv.CarouselGainFocus)
				made.horizontalList:registerEventHandler("lose_focus", CoD.Codtv.CarouselLoseFocus)
			end
			return made
		end
		-- NOT RETAIL (2026-12-08): o CODTv e' um popup. Fechar com close() nao percorre o caminho do
		-- popup (o menu de baixo nao recebe menu_close e fica com o blur e o input presos -- era a tela
		-- borrada, sem resposta nenhuma, depois de escolher um cartao). goBack e' o que o stock usa
		-- (CoD.Codtv.DWContentCardSelected).
		local function closeCodtv(menuToClose, controllerIndex)
			if menuToClose == nil then return end
			if type(menuToClose.goBack) == "function" then
				if pcall(menuToClose.goBack, menuToClose, controllerIndex) then return end
			end
			if type(menuToClose.close) == "function" then menuToClose:close() end
		end
		local function cardHandlers(card, hint, onSelect)
			card:registerEventHandler("gain_focus", function(element, event)
				IX.codtvPrompts(menu, hint, true)
				if CoD.CardCarousel ~= nil and type(CoD.CardCarousel.Card_GainFocus) == "function" then
					CoD.CardCarousel.Card_GainFocus(element, event)
				end
				return true
			end)
			card:registerEventHandler("lose_focus", function(element, event)
				if menu.hintText ~= nil then menu.hintText:updateHintText("") end
				if CoD.CardCarousel ~= nil and type(CoD.CardCarousel.Card_LoseFocus) == "function" then
					CoD.CardCarousel.Card_LoseFocus(element, event)
				end
				return true
			end)
			card:registerEventHandler("button_action", function(element, event)
				if onSelect ~= nil then return onSelect(element, event) end
				return true
			end)
		end
		local function note(carousel, text, hint)
			if carousel == nil then return end
			local card = CoD.Codtv.GetGenericCard(carousel)
			card.text:setText(text)
			card.type = "uncnote"
			cardHandlers(card, hint, nil)
		end
		local function addFilms()
			local carousel = newCarousel("LOCAL FILMS")
			if carousel == nil then return end
			local names = localDemos()
			if #names == 0 then
				note(carousel, "No films yet.",
					"No recordings found in demos/.")
				log("CODTV: no films in demos/")
				return carousel
			end
			for _, name in ipairs(names) do
				local card = CoD.Codtv.GetGenericCard(carousel)
				card.text:setText(name)
				card.type = "localfilm"
				-- NOT RETAIL (2026-12-08): a gravacao nao tinha miniatura no CODTv (a do stock vem do
				-- fileshare). O Demo_End grava o ultimo quadro da partida em screenshots/<demo>.bmp;
				-- aqui ele e' montado do mesmo jeito que um PROFILE SHOT.
				local material = nil
				if Engine.GetLocalScreenshotMaterial ~= nil then
					material = Engine.GetLocalScreenshotMaterial(name .. ".bmp")
				end
				-- NOT RETAIL (2026-12-08): filme sem BMP fica so com o texto -- o zone do mapa ja' foi
				-- descarregado no CODTv, entao loadscreen_<mapa> nunca resolve. A miniatura desses filmes
				-- e' gravada ao assisti-los (Demo_ReadDemoMessage, 2 s de playback).
				if material ~= nil and material ~= 0 then
					local image = LUI.UIImage.new()
					image:setLeftRight(true, true, 2, -2)
					image:setTopBottom(true, true, 2, -CoD.textSize.Default - 4)
					image:setImage(material)
					card:addElement(image)
					card.uncImage = image
					log("CODTV: miniatura do filme " .. name .. " = montada")
				else
					log("CODTV: miniatura do filme " .. name .. " = ausente (screenshots/" .. name .. ".bmp)")
				end
				cardHandlers(card, "Local recording. Select to play it.", function(element, event)
					log("THEATER local film: card selected " .. tostring(name))
					closeCodtv(menu, (event and event.controller) or controller)
					local gametype, map = string.match(name, "^(%a+)_(mp_[%w_]-)_%d%d_")
					playLocalFilm((event and event.controller) or controller, name, map, gametype)
					return true
				end)
			end
			log("CODTV: " .. #names .. " local film(s) in demos/")
			return carousel
		end
		local function addShots()
			local carousel = newCarousel("PROFILE SHOTS")
			if carousel == nil then return end
			local ok, items = pcall(function() return Engine.GetLocalScreenshotList() end)
			if not ok or type(items) ~= "table" or #items == 0 then
				note(carousel, "No screenshots yet.",
					"Hold R while a film plays in Theater to save a BMP in screenshots/.")
				log("CODTV: no screenshots in screenshots/")
				return
			end
			local thumbs = 0
			for _, item in ipairs(items) do
				local name = tostring(item.name or "screenshot.bmp")
				local stamp = tostring(item.stamp or "")
				local card = CoD.Codtv.GetGenericCard(carousel)
				card.text:setText(stamp ~= "" and stamp or name)
				card.type = "uncscreenshot"
				card.uncScreenshot = item
				local material = nil
				if Engine.GetLocalScreenshotMaterial ~= nil then
					material = Engine.GetLocalScreenshotMaterial(name)
				end
				log("CODTV: miniatura " .. name .. " = " ..
					((material ~= nil and material ~= 0) and "montada" or "recusada"))
				if material ~= nil and material ~= 0 then
					-- Como a miniatura do fileshare no stock (DWContentCardLoad, codtv.dec.lua:688):
					-- a imagem para acima da faixa do nome, no proprio cartao.
					local image = LUI.UIImage.new()
					image:setLeftRight(true, true, 2, -2)
					image:setTopBottom(true, true, 2, -CoD.textSize.Default - 4)
					image:setImage(material)
					card:addElement(image)
					card.uncImage = image
					thumbs = thumbs + 1
				end
				cardHandlers(card, name .. " - " .. IX.codtvSizeText(item.size) ..
					"  |  Select: use as your Career profile shot.", function(element, event)
					if Engine.SetLocalProfileShot ~= nil then
						Engine.SetLocalProfileShot(name)
						log("CODTV: profile shot = " .. name)
					end
					closeCodtv(menu, (event and event.controller) or controller)
					return true
				end)
			end
			log("CODTV: " .. #items .. " screenshot(s) in screenshots/, " .. thumbs .. " thumbnail(s)")
		end
		-- NOT RETAIL (2026-12-08): addCardCarousel acrescenta no FIM (o log provou: chamar addShots
		-- antes de addFilms deixava 1=PROFILE SHOTS 2=LOCAL FILMS), e o CODTv abre no primeiro
		-- carrossel. Como o cartao do PROFILE SHOTS mostra a mesma imagem do filme, o jogador
		-- apertava Select no cartao errado e o CODTv so' fechava. Agora o carrossel dos filmes e'
		-- montado primeiro e recebe o foco.
		local filmsCarousel = addFilms()
		addShots()
		local order = {}
		local carousels = list.cardCarousels
		if type(carousels) == "table" then
			for i = 1, #carousels do
				local carousel = carousels[i]
				order[#order + 1] = i .. "=" .. tostring(carousel.uncTitle or "?")
			end
		end
		log("CODTV: carrosseis (" .. tostring(#order) .. "): " .. table.concat(order, "  ") ..
			"  [foco=" .. tostring(list.m_currentCardCarouselIndex) .. "]")
		if filmsCarousel ~= nil and type(carousels) == "table" then
			for i = 1, #carousels do
				if carousels[i] == filmsCarousel then
					list.m_currentCardCarouselIndex = i
					log("CODTV: film carousel is index " .. i .. " (focused)")
				end
			end
		end
		if list.setLayoutCached ~= nil then list:setLayoutCached(false) end
		list:focusCurrentCardCarousel(controller)
	end
	local function filmMenuBuilder(identity, title, emptyText)
		return function(controller)
		local menu = CoD.Menu.New(identity)
		menu:setOwner(controller)
		menu.controller = controller
		menu:addTitle(title)
		menu:addSelectButton()
		menu:addBackButton()
		local top = CoD.Menu.TitleHeight
		local list = CoD.ButtonList.new({leftAnchor = true, rightAnchor = false, left = 0, right = CoD.ButtonList.DefaultWidth,
			topAnchor = true, bottomAnchor = true, top = top, bottom = -CoD.ButtonPrompt.Height - 40})
		menu.buttonList = list
		menu:addElement(list)
		local names = localDemos()
		if #names == 0 then
			local note = label(menu, 0, top, 760, 18, emptyText)
			tint(note, ORANGE)
		else
			for _, name in ipairs(names) do
				local button = list:addButton(name)
				button.hintText = "Play this local film."
				button:registerEventHandler("button_action", function(button, event)
					if type(menu.close) == "function" then menu:close() end
					local gametype, map = string.match(name, "^(%a+)_(mp_[%w_]-)_%d%d_")
					playLocalFilm((event and event.controller) or controller, name, map, gametype)
					return true
				end)
			end
		end
		return menu
		end
	end
	LUI.createMenu[theaterIdentity] = filmMenuBuilder(theaterIdentity, "THEATER",
		"No films found in demos/. Copy a .demo file there and reopen Theater.")
	-- NOT RETAIL (2026-12-03): COD TV in the main menu. The stock CoD.MainLobby.OpenCODTV only opens
	-- anything when OnlinePlayAvailable and Engine.IsCodtvContentLoaded() are true, and the stock CODTv
	-- spins until the fileshare event that offline never arrives (see the emblem editor block above). This
	-- client's COD TV is the local film list under its own name: the same screen as the Theater, over demos/.
	local codtvIdentity = "UNCCODTv"
	LUI.createMenu[codtvIdentity] = filmMenuBuilder(codtvIdentity, "COD TV",
		"No films found in demos/. Copy a .demo file there and open COD TV.")
	ML.OpenCODTV = function(self, event)
		local controller = (event and event.controller) or 0
		-- The stock menu (MainLobby.OpenCODTV): root "community", the CODTv popup over the lobby,
		-- without the Live / IsCodtvContentLoaded check this client cannot pass. Its carousel gets
		-- the local recordings (IX.attachLocalFilmsToCodtv).
		if CoD.perController ~= nil and CoD.perController[controller] ~= nil then
			CoD.perController[controller].codtvRoot = "community"
		end
		local ok, err = pcall(function() self:openPopup("CODTv", controller) end)
		if ok then
			log("COD TV: stock CODTv opened")
			return true
		end
		local fallback, ferr
		local fok = pcall(function() fallback = self:openMenu(codtvIdentity, controller, {parent = "MainLobby"}) end)
		if fok and fallback ~= nil then self:close() end
		log("COD TV: " .. tostring(err) .. " / local list: " .. tostring(ferr))
		return true
	end
	ML.OpenTheaterLobby = function(self, event)
		local controller = (event and event.controller) or 0
		-- The stock path (MainLobby.OpenTheaterLobby): the theater session, then its own lobby,
		-- minus the Live sign-in check this client cannot pass.
		if type(CoD.SwitchToTheaterLobby) == "function" then
			local sok, serr = pcall(CoD.SwitchToTheaterLobby, controller)
			if not sok then log("THEATER session: " .. tostring(serr)) end
		end
		local ok, theater = pcall(function()
			return self:openMenu("TheaterLobby", controller, {parent = "MainLobby"})
		end)
		if ok and theater ~= nil then
			self:close()
			log("THEATER: stock TheaterLobby opened")
			return true
		end
		-- Stock menu not available: keep the local film list as the fallback screen.
		local fallback, ferr
		local fok = pcall(function()
			fallback = self:openMenu(theaterIdentity, controller, {parent = "MainLobby"})
		end)
		if fok and fallback ~= nil then
			self:close()
			log("THEATER: stock TheaterLobby failed (" .. tostring(theater) .. "); local film list opened")
		else
			log("THEATER: " .. tostring(theater) .. " / fallback: " .. tostring(ferr))
		end
		return true
	end
	for _, key in ipairs({"PopulateButtons", "PopulateButtons_Multiplayer", "PopulateButtons_Zombie",
			"UpdateButtonPaneButtonVisibilty", "UpdateButtonPaneButtonVisibilty_Multiplayer",
			"UpdateButtonPaneButtonVisibilty_Zombie"}) do
		local original = ML[key]
		if type(original) == "function" then
			ML[key] = function(pane, ...)
				local result = original(pane, ...)
				local ok, err = pcall(uncLobbyButtons, pane)
				if not ok then log("ONLINE buttons: " .. tostring(err)) end
				return result
			end
		end
	end
end


-- ---------------------------------------------------------------------------------------------------------
-- The ONLINE lobby's right side, QUICK JOIN: RECENT, the servers this player joined (T6Index.Recent, from
-- <install>\unc_recent.txt; found on today's list by id, else by name), and POPULAR, today's public lobbies
-- with room, the most players first. One select joins, as in the browser: a private lobby asks for its PIN,
-- and the CONNECTING window follows. Mouse: hover and click. Controller and keys: right from the buttons
-- moves into the rows, up and down between them, left back. Under the buttons, UNC's head count.
-- ---------------------------------------------------------------------------------------------------------
-- The column sits exactly on the party pane's list: its content starts at x 672 and ends at 1070 on a
-- 1280-wide screen (the pane insets its list by LobbyPanes.VoipOffset), so the rows, their badges and
-- the category names line up with the player rows above them instead of hanging past their left edge.
local QUICK_WIDTH, QUICK_ROW, QUICK_GAP = 398, 42, 4
-- Fit names before the ping column, preserving UTF-8 boundaries.
local function quickHostName(text)
    text = tostring(text or "")
    if not GetTextDimensions then return cut(text, 20) end
    local function fits(value)
        local _, _, right = GetTextDimensions(value, CoD.fonts.Default, 23)
        return math.abs(right) <= QUICK_WIDTH - 176
    end
    if fits(text) then return text end
    local n = #text
    repeat
        n = n - 1
        while n > 0 and text:byte(n + 1) >= 128 and text:byte(n + 1) < 192 do n = n - 1 end
    until n == 0 or fits(text:sub(1, n) .. "...")
    return text:sub(1, n) .. "..."
end

local QUICK_RECENT, QUICK_POPULAR = 3, 4
local BLACK = {0, 0, 0}

local function box(parent, x1, y1, x2, y2, color, alpha)
	local r = LUI.UIImage.new()
	r:setLeftRight(true, false, x1, x2)
	r:setTopBottom(true, false, y1, y2)
	tint(r, color, alpha)
	parent:addElement(r)
	return r
end

local function words(parent, x1, y1, x2, y2, font, align, color, value)
	local t = LUI.UIText.new()
	t:setLeftRight(true, false, x1, x2)
	t:setTopBottom(true, false, y1, y2)
	t:setFont(font)
	t:setAlignment(align)
	t:setText(value or "")
	tint(t, color)
	parent:addElement(t)
	return t
end

-- UNC example: globe/panel.lua

-- UNC's head count under the buttons: a beating dot while UNC answers, players online, lobbies listed.
local function onlineStats(menu)
	local w = LUI.UIElement.new()
	w:setLeftRight(true, false, 0, 440)
	w:setTopBottom(false, true, -CoD.ButtonPrompt.Height - 66, -CoD.ButtonPrompt.Height - 16)
	menu:addElement(w)
	box(w, 0, 0, 440, 50, BLACK, 0.55)
	box(w, 0, 0, 4, 50, ORANGE, 1)
	w.dot = box(w, 16, 21, 24, 29, GREEN, 1)
	w.players = words(w, 28, 8, 94, 42, CoD.fonts.Big, LUI.Alignment.Right, WHITE, "--")
	words(w, 102, 12, 230, 27, CoD.fonts.Default, LUI.Alignment.Left, GREY, "PLAYERS")
	words(w, 102, 27, 230, 42, CoD.fonts.Default, LUI.Alignment.Left, GREY, "ONLINE")
	box(w, 238, 10, 239, 40, WHITE, 0.25)
	w.lobbies = words(w, 246, 8, 312, 42, CoD.fonts.Big, LUI.Alignment.Right, WHITE, "--")
	words(w, 320, 12, 436, 27, CoD.fonts.Default, LUI.Alignment.Left, GREY, "LOBBIES")
	words(w, 320, 27, 436, 42, CoD.fonts.Default, LUI.Alignment.Left, GREY, "ON UNC")
	w.beat = 0
	w.update = function(self)
		if not IX.attachHeatmap and T6Index.Heatmap then T6Index.Heatmap() end
		local count = IX.onlineCount
		self.players:setText(count and tostring(count[1]) or "--")
		self.lobbies:setText(count and tostring(count[2]) or "--")
		self.beat = 1 - self.beat
		pcall(function() self.dot:beginAnimation("beat", 900) end)
		if count ~= nil then tint(self.dot, GREEN, self.beat == 1 and 1 or 0.3) else tint(self.dot, GREY, 0.6) end
	end
	w:update()
	return w
end

-- The badge in front of a lobby's name, and the line beside it, say where the lobby comes from: UNC's
-- matchmaking lobbies carry their playlist's own stock icon (the one its card on the playlist screen
-- shows) and the orange line; a player's own host from the server browser shows the custom-game icon
-- and a blue line. An entry's \mm key is the playlist id ("tdm", "ffa", ...).
local badgeImages = {}
local function badgeMaterial(name)
	local material = badgeImages[name]
	if material == nil then
		material = RegisterMaterial(name)
		badgeImages[name] = material
	end
	return material
end
-- NOT RETAIL (2026-12-12): no Zombies o badge e' o icone do mapa no globe, o mesmo que a selecao
-- de mapa desenha (nuked = atomo, transit = roda, highrise = porta de elevador, prison = grade,
-- tomb = robo, buried = cranio de boi). Antes era a arte do mapa (`menu_zm_<mapa>_map`), que no
-- RECENT/POPULAR lia como captura de tela. O nome vem da coluna 4 do mapa na tabela de mapas do
-- ZM (`zm/mapstable.csv`), a mesma que a selecao de mapa le; mapa fora da tabela fica sem badge.
local zombieMapLocation = {
	transit = "transit", town = "transit", farm = "transit", diner = "transit",
	busdepot = "transit", tunnel = "transit",
	highrise = "highrise", dierise = "highrise",
	prison = "prison", mob = "prison",
	tomb = "tomb", origins = "tomb",
	buried = "buried", nuked = "nuked", nuketown = "nuked",
}
local zombieBadgeNames = {}
local function zombieMapBadge(map)
	local raw = string.lower(tostring(map or ""))
	local key = string.gsub(raw, "^zm_", "")
	local location = zombieMapLocation[key]
	if location == nil then
		-- zm_transit_dr, zm_transit_gump_town, ... : o mapa e' a primeira parte conhecida do nome.
		for part in string.gmatch(key, "[a-z0-9]+") do
			if zombieMapLocation[part] ~= nil then location = zombieMapLocation[part]; break end
		end
	end
	local cached = zombieBadgeNames[raw]
	if cached ~= nil then return cached or nil end
	local icon = false
	if location ~= nil and UIExpression ~= nil and type(UIExpression.TableLookup) == "function" then
		local ok, tableName = pcall(UIExpression.GetCurrentMapTableName)
		if ok and type(tableName) == "string" and tableName ~= "" then
			local candidates = { "zm_" .. location, "zm_" .. location .. "_dr", "zm_" .. key }
			for i = 1, #candidates do
				local got, name = pcall(UIExpression.TableLookup, nil, tableName, 0, candidates[i], 4)
				if got and type(name) == "string" and name ~= "" then icon = name; break end
			end
		end
	end
	zombieBadgeNames[raw] = icon
	return icon or nil
end
local function rowBadge(s)
	if CoD.isZombie then
		return zombieMapBadge(s and s.map), ORANGE
	end
	if (s.matchmaking or "") ~= "" then
		local playlist = matchmakingPlaylist(s.matchmaking)
		return (playlist and playlist.icon) or "playlist_generic_01", ORANGE
	end
	-- A recent lobby that is not listed right now: its name is the one NetDirect_LobbyName builds.
	if string.sub(s.host or "", 1, 20) == "Matchmaking Lobby - " then return "playlist_generic_01", ORANGE end
	return "playlist_custom", BLUE
end
local function quickJoin(menu, controller)
	local p = LUI.UIElement.new()
	p:setLeftRight(false, true, -QUICK_WIDTH, 0)
	menu:addElement(p)
	p.rows = {}
	local y = 0
	-- The party pane's own heading (LobbyPlayerLists' status row, "1 Player (6 Max)"): Default font at
	-- the list's left edge, then its divider. The category names keep that type size and that edge, so
	-- they read as the same kind of heading instead of a larger one starting further left.
	local function header(title)
		words(p, 0, y, 300, y + CoD.textSize.Default, CoD.fonts.Default, LUI.Alignment.Left, WHITE, title)
		box(p, 0, y + CoD.textSize.Default + 3, QUICK_WIDTH, y + CoD.textSize.Default + 4, WHITE, 0.2)
		y = y + CoD.textSize.Default + 13
	end
	-- The row is the lobby's own plate (menu_mp_lobby_bar_name, the material every player row of
	-- the party list draws) in the neutral grey the stock rows use, over the same subtle gradient:
	-- no team colours, so it reads as part of the game next to the party rows above it.
	local function row()
		local b = LUI.UIButton.new({leftAnchor = true, rightAnchor = true, left = 0, right = 0,
			topAnchor = true, bottomAnchor = false, top = y, bottom = y + QUICK_ROW})
		p:addElement(b)
		b.plate = LUI.UIImage.new()
		b.plate:setLeftRight(true, true, 0, 0)
		b.plate:setTopBottom(true, true, 0, 0)
		b.plate:setImage(RegisterMaterial("menu_mp_lobby_bar_name"))
		-- The party row's plate is the same material in a dark tint, so it darkens the panel behind it
		-- instead of greying it: the rows read as the player row above them.
		b.plate:setRGB(0, 0, 0)
		b.plate:setAlpha(0.32)
		b:addElement(b.plate)
		local sheen = LUI.UIImage.new()
		sheen:setLeftRight(true, true, 1, -1)
		sheen:setTopBottom(true, false, 1, 18)
		sheen:setImage(RegisterMaterial(CoD.MPZM("menu_mp_cac_grad_stretch", "menu_zm_cac_grad_stretch")))
		sheen:setAlpha(0.04)
		b:addElement(sheen)
		b.glow = box(b, 0, 0, QUICK_WIDTH, QUICK_ROW, ORANGE, 0)
		-- The line is the row's kind (blue: a server browser host, orange: UNC matchmaking); show() tints
		-- it and picks the badge in front of the name.
		b.bar = box(b, 0, 0, 3, QUICK_ROW, ORANGE, 0.35)
		b.badge = LUI.UIImage.new()
		b.badge:setLeftRight(true, false, 10, 34)
		b.badge:setTopBottom(false, false, -12, 12)
		b.badge:setAlpha(1)
		b:addElement(b.badge)
		-- Two lines in the party pane's width: the name and the ping share the first, the map/mode line
		-- and the lobby state the second. Condensed fits the second line beside the state.
		b.name = words(b, 40, 3, QUICK_WIDTH - 122, 21, CoD.fonts.Default, LUI.Alignment.Left, WHITE)
		b.ping = words(b, QUICK_WIDTH - 118, 4, QUICK_WIDTH - 62, 21, CoD.fonts.Default, LUI.Alignment.Right, GREY)
		b.sub = words(b, 40, 21, QUICK_WIDTH - 164, 38, CoD.fonts.Condensed, LUI.Alignment.Left, GREY)
		b.count = words(b, QUICK_WIDTH - 58, 1, QUICK_WIDTH - 6, 25, CoD.fonts.Big, LUI.Alignment.Right, WHITE)
		b.tag = words(b, QUICK_WIDTH - 160, 21, QUICK_WIDTH - 6, 38, CoD.fonts.Condensed, LUI.Alignment.Right, GREY)
		b:registerEventHandler("button_over", function(self) if self.used then p.select(self) end; return true end)
		b:registerEventHandler("button_up", function() return true end)
		b:registerEventHandler("button_action", function(self, event) p.join(self, event.controller or controller); return true end)
		b:setAlpha(0)
		p.rows[#p.rows + 1] = b
		y = y + QUICK_ROW + QUICK_GAP
		return b
	end
	header("RECENT")
	p.recentEmpty = words(p, 0, y + 14, QUICK_WIDTH, y + 32, CoD.fonts.Default, LUI.Alignment.Left, GREY)
	p.recent = {}
	for i = 1, QUICK_RECENT do p.recent[i] = row() end
	y = y + 10
	header("POPULAR")
	p.popularEmpty = words(p, 0, y + 14, QUICK_WIDTH, y + 32, CoD.fonts.Default, LUI.Alignment.Left, GREY)
	p.popular = {}
	for i = 1, QUICK_POPULAR do p.popular[i] = row() end
	p.note = words(p, 0, y + 4, QUICK_WIDTH, y + 22, CoD.fonts.Default, LUI.Alignment.Left, ORANGE)
	p.setNote = function(text) p.noteText = text; p.note:setText(text) end
	-- The lobby's own player list ("1 Player (6 Max)" and the party rows) owns the pane's top; this
	-- column starts under it. Anchored to the bottom prompt bar so the gap does not depend on the
	-- menu height: the stock lobby is 720 design px tall.
	local margin = CoD.ButtonPrompt.Height + 18
	p:setTopBottom(false, true, -(y + 26 + margin), -margin)

	local function paint(b, on)
		local line = b.lineColor or ORANGE
		tint(b.glow, line, on and 0.16 or 0)
		tint(b.bar, line, on and 1 or 0.35)
	end
	-- The lobby's own buttons (its button pane), and the one in focus there.
	local function buttons()
		local pane = IX.onlinePane
		return pane and pane.body and pane.body.buttonList
	end
	p.leftFocused = function()
		local list = buttons()
		local child = list and list:getFirstChild()
		while child ~= nil do
			local ok, focused = pcall(child.isInFocus, child)
			if ok and focused then return child end
			child = child:getNextSibling()
		end
	end
	p.firstRow = function()
		for _, b in ipairs(p.rows) do if b.used then return b end end
	end
	p.select = function(b)
		if p.selected == b then return end
		if p.selected ~= nil then paint(p.selected, false) end
		p.selected = b
		if b == nil then return end
		paint(b, true)
		local left = p.leftFocused()
		if left ~= nil then
			p.leftButton = left
			left:processEvent({name = "lose_focus", controller = controller})
		end
	end
	p.back = function()
		p.select(nil)
		local b = p.leftButton
		if b == nil or b:getParent() == nil then
			local list = buttons()
			b = list and list:getFirstChild()
		end
		if b ~= nil then b:processEvent({name = "gain_focus", controller = controller}) end
	end
	p.step = function(dir)
		local used, at = {}, 1
		for _, b in ipairs(p.rows) do
			if b.used then
				used[#used + 1] = b
				if b == p.selected then at = #used end
			end
		end
		if #used == 0 then p.back(); return end
		p.select(used[math.max(1, math.min(#used, at + dir))])
	end
	p.join = function(b, c)
		if b == nil or not b.used then return end
		if b.s == nil then p.setNote("\"" .. cut(b.host or "", 28) .. "\" is not listed right now."); return end
		if T6Index.JoinBusy() then return end
		T6Index.ClearJoinText()
		p.setNote("")
		joinLobby(menu, c, b.s)
	end

	-- s: what the row names; live: the listed server a select joins (nil: not listed now).
	local function show(b, s, live)
		b.used, b.s, b.host = true, live, s.host
		-- A lobby that is not listed right now keeps its name readable (and its badge with it).
		b:setAlpha(live and 1 or 0.7)
		local badge, line = rowBadge(live or s)
		b.lineColor = line
		-- Sem arte conhecida (mapa de Zombies fora da lista): esconde o badge em vez de desenhar o
		-- material default (quadrado branco).
		if badge ~= nil then
			b.badge:setImage(badgeMaterial(badge))
			b.badge:setAlpha(1)
		else
			b.badge:setAlpha(0)
		end
		paint(b, b == p.selected)
		b.name:setText(quickHostName(s.host))
		b.ping:setText(pingReport(live))
		tint(b.ping, pingColor(live))
		local info = live or s
		local parts = {mapText(info), modeText(info)}
		if live and platText(live) ~= "" then parts[#parts + 1] = platText(live) end
		if live and live.mod ~= "" then parts[#parts + 1] = "Mod " .. live.mod elseif live and live.modded then parts[#parts + 1] = "Modded (server scripts)" end
		b.sub:setText(cut(table.concat(parts, " | "), 34))
		b.count:setText(live and playerText(live) or "")
		local tag, color = "NOT LISTED NOW", GREY
		if live and live.lock then tag, color = "PRIVATE", YELLOW
		elseif live and isFull(live) then tag, color = "FULL", RED
		elseif live and live.state == "match" then tag, color = "MATCH IN PROGRESS", GREEN
		elseif live then tag, color = "IN LOBBY", GREY end
		b.tag:setText(tag)
		tint(b.tag, color)
	end
	local function hide(b)
		if p.selected == b then paint(b, false); p.selected = nil end
		b.used, b.s, b.host = false, nil, nil
		b:setAlpha(0)
	end
	p.fill = function()
		local all = snapshot()
		local byId, byName = {}, {}
		for _, s in ipairs(all) do
			byId[s.id] = s
			if byName[s.host] == nil then byName[s.host] = s end
		end
		local n = 0
		for i = 1, QUICK_RECENT do
			local id, name, gametype, map = T6Index.Recent(i)
			if id == nil then break end
			local live = byId[id]
			if live == nil or live.host ~= name then live = byName[name] end
			-- A modded lobby is not offered again from RECENT; the row goes to the next entry.
			if live == nil or not live.modded then
				n = n + 1
				show(p.recent[n], {host = name, map = map or "", mode = gametype or ""}, live)
			end
		end
		for i = n + 1, QUICK_RECENT do hide(p.recent[i]) end
		p.recentEmpty:setText(n == 0 and "Servers you join show up here." or "")
		local popular = {}
		for _, s in ipairs(all) do
			-- Modded lobbies stay out of POPULAR (and out of RECENT, below).
			if not s.lock and not s.modded and not isFull(s) then popular[#popular + 1] = s end
		end
		table.sort(popular, function(a, b)
			if a.count ~= b.count then return a.count > b.count end
			local pa, pb = a.ping >= 0 and a.ping or 100000, b.ping >= 0 and b.ping or 100000
			if pa ~= pb then return pa < pb end
			return a.host < b.host
		end)
		for i = 1, QUICK_POPULAR do
			if popular[i] ~= nil then show(p.popular[i], popular[i], popular[i]) else hide(p.popular[i]) end
		end
		local text = ""
		if #popular == 0 then
			local _, busy, message = T6Index.Status()
			if indexer() == "" then text = "No UNC server set (net_index)."
			elseif busy then text = "Asking UNC for lobbies ..."
			elseif message ~= nil and message ~= "" then text = message
			elseif #all > 0 then text = "No public lobbies with room right now."
			else text = "No lobbies listed right now. HOST MATCH starts one." end
		end
		p.popularEmptyText = text
		p.popularEmpty:setText(text)
	end
	return p
end

local createMainLobby = LUI.createMenu.MainLobby
-- The party list is filled by the party's events; this client's system-link session raises none, so
-- the pane stays empty. Fill it from the same stock call the lobby itself makes
-- (CoD.Lobby.LobbyListUpdate, Lobby.lua) so the local player's row and the "1 Player (N Max)" line
-- show under the pane's title, as they do in the TheaterLobby.
IX.refreshPartyList = function(menu)
	local pane = menu and menu.lobbyPane
	if pane == nil or pane.body == nil or pane.body.lobbyList == nil then return false end
	if CoD.Lobby == nil or type(CoD.Lobby.LobbyListUpdate) ~= "function" then return false end
	if type(Engine.GetPlayersInLobby) ~= "function" then return false end
	local read, players = pcall(Engine.GetPlayersInLobby)
	if not read or type(players) ~= "table" then
		if not read then log("ONLINE lobby: party list players: " .. tostring(players)) end
		return false
	end
	local ok, err = pcall(CoD.Lobby.LobbyListUpdate, pane, players)
	if not ok then log("ONLINE lobby: party list refresh: " .. tostring(err)) end
	-- O nome de cada jogador do lobby e' um clique para o CAREER dele, como na LOBBY LIST: as
	-- linhas sao do CoD.PlayerListRow e guardam o xuid em playerXuid, que e' o que o gancho usa.
	pcall(IX.attachCareerClicks, pane.body.lobbyList, menu, menu.controller or 0)
	return next(players) ~= nil
end
-- The party system comes up with the session, not with this menu, so the first answer can be empty.
-- Ask again every 250 ms for the first ten seconds, stopping as soon as the list has a row; the
-- timer is a child of the menu, so it goes away with it.
IX.followPartyList = function(menu)
	if menu == nil or IX.refreshPartyList(menu) then return end
	local tries = 0
	local timer = LUI.UITimer.new(250, "unc_party_list_tick", true, menu)
	menu:registerEventHandler("unc_party_list_tick", function(m)
		tries = tries + 1
		if IX.refreshPartyList(m) or tries >= 40 or m.lobbyPane == nil then timer:close() end
		return true
	end)
	menu:addElement(timer)
end
LUI.createMenu.UNCMotdPreview = function(controller)
	local menu = newPopup("UNCMotdPreview", controller, "MESSAGE OF THE DAY", 1, contentHeight(3, 0))
	local y = CoD.textSize.Big + 10
	local heading = popupText(menu, y, false)
	heading:setText("WELCOME TO UNC ONLINE")
	heading:setRGB(1, 0.58, 0.16)
	y = y + CoD.textSize.Default + 14
	popupText(menu, y, false):setText("Find a match in your favorite playlist, or join")
	popupText(menu, y + CoD.textSize.Default, false):setText("an open lobby in the Server Browser.")
	local function dismiss(m, event)
		return closePopup(m, event.controller or controller)
	end
	addAction(menu, "CONTINUE", "unc_dismiss_motd", dismiss)
	menu:registerEventHandler("button_prompt_back", dismiss)
	menu.buttonList:processEvent({name = "gain_focus"})
	return menu
end
if createMainLobby ~= nil then
	LUI.createMenu.MainLobby = function(controller, ...)
		-- Not from the ONLINE button: the stock flows also come back here (leaving the matchmaking lobby).
		-- Without Demonware this is still the ONLINE lobby, so it needs the same session and UNC setup.
		local reopened = not IX.openingOnline
		if reopened then
			log("ONLINE lobby reopened by a stock flow")
			enterUncSession()
			IX.openingOnline = true
			if CoD.MainMenu ~= nil and CoD.MainMenu.InitializeLocalPlayers ~= nil then
				pcall(CoD.MainMenu.InitializeLocalPlayers, controller)
			end
		end
		pcall(IX.installPrivateLobbyRoute)   -- switchlobbies.lua may load after this file
		menuTrace("MainLobby creating (reopened by a stock flow " .. tostring(reopened) .. ")", nil)
		-- Menu trace: a failure here is logged with the menus present, then raised as before.
		local created, menu = pcall(createMainLobby, controller, ...)
		if not created then
			menuTrace("MainLobby creation FAILED: " .. tostring(menu), "MainLobby")
			error(menu, 0)
		end
		if reopened and CoD.isZombie and CoD.GameGlobeZombie ~= nil and CoD.GameGlobeZombie.gameGlobe ~= nil then
			CoD.GameGlobeZombie.gameGlobe.currentMenu = menu
		end
		if IX.openingOnline then
			IX.onlineLobby = menu
			IX.followPartyList(menu)
			local previewMode = UIExpression.DvarString(nil, "ui_unc_motd_demo")
			local preview = previewMode == "1" or previewMode == "2"
			if (preview and not IX.motdPreviewShown) or (not preview and T6Index.Motd) then
				if not preview then T6Index.Motd("start") end
				menu:registerEventHandler("unc_motd_demo", function(m)
					local revision, title, body
					if preview then
						if IX.motdPreviewShown then return true end
					else
						revision, title, body = T6Index.Motd("read")
						if revision == "pending" then
							m:addElement(LUI.UITimer.new(250, "unc_motd_demo", true, m))
							return true
						end
						if not revision or IX.motdSeen == revision or m.uncOccluded or not m:getParent() then return true end
					end
					local popup
					if previewMode ~= "1" then
						if not LUI.createMenu.MOTD then require("ui_mp.T6.Menus.MOTD") end
						local getMessage, newImage = Engine.GetMOTD, LUI.UIImage.new
						Engine.GetMOTD = function()
							return {isValid = true, motdVersion = 0, title = title or "WELCOME TO UNC ONLINE",
								message = body or "Find a match in your favorite playlist, or join an open lobby in the Server Browser.",
								image = "", bannerImage = ""}
						end
						-- The PC port traps on the thumbnail viewer, even for an empty image.
						LUI.UIImage.new = function(...)
							local image = newImage(...)
							image.setupImageViewer = function() end
							return image
						end
						local ok, result = pcall(m.openPopup, m, "MOTD", controller)
						Engine.GetMOTD, LUI.UIImage.new = getMessage, newImage
						if not ok then log("Native MOTD preview failed: " .. tostring(result)); return true end
						popup = result
						if popup then
							-- This text-only UNC notice has no retail URL viewer or commerce session to tear down.
							popup:setOwner(controller)
							-- Gamepad axes can change lastInput without emitting a LUI source-change event.
							local prompts = {}
							local bar = popup.leftButtonPromptBar
							local prompt = bar and bar:getFirstChild()
							while prompt do
								local button = prompt.button
								if prompt.buttonImage and (button == "primary" or button == "secondary") then
									local icon = button == "primary" and "^BXENONButtonA^" or "^BXENONButtonB^"
									local key = button == "primary" and "ENTER" or "ESC"
									local function refresh(p, event)
										local gamepad = event and event.source == 0 or (not event and Engine.LastInput_Gamepad())
										local glyph = gamepad and icon or key
										if p.prompt == glyph then return true end
										p.prompt = glyph
										p.forceMeasureButtonWidth = true
										p.buttonImage:setText(p.prompt)
										CoD.ButtonPrompt.ResizeButtonPrompt(p)
										return true
									end
									prompt:registerEventHandler("input_source_changed", refresh)
									prompts[#prompts + 1] = {element = prompt, refresh = refresh}
									refresh(prompt)
									log("Native MOTD prompt " .. button .. ": " .. prompt.prompt)
								end
								prompt = prompt:getNextSibling()
							end
							popup:registerEventHandler("unc_motd_sync_prompts", function()
								for _, item in ipairs(prompts) do item.refresh(item.element) end
								return true
							end)
							popup:addElement(LUI.UITimer.new(150, "unc_motd_sync_prompts", false, popup))
							popup.close = CoD.Menu.close
							local function dismiss(notice, event)
								if notice:getParent() then
									CoD.Menu.goBack(notice, event.controller or controller)
									if revision then IX.motdSeen = revision; T6Index.Motd("seen",revision) end
									log("Native MOTD dismissed: " .. tostring(event.button or event.name))
								end
								return true
							end
							popup:registerEventHandler("motd_accept", dismiss)
							popup:registerEventHandler("button_prompt_back", dismiss)
							popup:registerEventHandler("gamepad_button", function(notice, event)
								if event.button == "primary" or event.button == "secondary" then
									if event.down and not event.buttonRepeat then return dismiss(notice, event) end
									return true
								end
								return CoD.Menu.GamepadButton(notice, event)
							end)
						end
					else
						popup = m:openPopup("UNCMotdPreview", controller)
					end
					if popup then
						if preview then IX.motdPreviewShown = true end
						log("MOTD preview opened in UNC MainLobby")
					end
					return true
				end)
				menu:addElement(LUI.UITimer.new(600, "unc_motd_demo", true, menu))
			end
			local ok, err = pcall(function()
-- UNC example: achievements/handler.lua
				menu:registerEventHandler("unc_open_cac", function(m, event) openClassEditor(m, event.controller or controller); return true end)
				menu:registerEventHandler("unc_open_rewards", function(m, event) openScorestreaks(m, event.controller or controller); return true end)
				menu.uncStats = onlineStats(menu)
				if IX.attachHeatmap then IX.attachHeatmap(menu) end
				local quick = quickJoin(menu, controller)
				menu.uncQuick = quick
				-- Right into QUICK JOIN and back; up, down and select inside it. The rest as before.
				local nativeGamepad = CoD.Menu.GamepadButton
				menu:registerEventHandler("gamepad_button", function(m, event)
					if not m.uncOccluded and event.down and event.qualifier ~= "mwheel" then
						local b = event.button
						if quick.selected ~= nil then
							if b == "left" then
								if not event.buttonRepeat then quick.back() end
								return true
							elseif b == "up" or b == "down" then
								quick.step(b == "up" and -1 or 1)
								return true
							elseif b == "primary" then
								if not event.buttonRepeat then quick.join(quick.selected, event.controller or controller) end
								return true
							elseif b == "right" then
								return true
							end
						elseif b == "right" and not event.buttonRepeat and quick.firstRow() ~= nil then
							quick.select(quick.firstRow())
							return true
						end
					end
					return nativeGamepad(m, event)
				end)
				-- A popup over the lobby (the browser, Create a Class, CONNECTING): the row lets go, and the
				-- lobby's buttons have the focus when it closes.
				local nativeOcclusion = CoD.Menu.OcclusionChange
				if nativeOcclusion ~= nil then
					menu:registerEventHandler("occlusion_change", function(m, event)
						m.uncOccluded = event.occluded == true or event.occluded == 1
						if m.uncOccluded then
							if quick.selected ~= nil then quick.select(nil); quick.restoreLeft = true end
						elseif quick.restoreLeft then
							quick.restoreLeft = nil
							quick.back()
						end
						return nativeOcclusion(m, event)
					end)
				end
				-- Four ticks a second: the head count every second, the list from UNC every 20 s (while the
				-- lobby is on top), QUICK JOIN when it changes, and a join's PIN window and CONNECTING.
				local ticks, shownGen, lastJoin = 0, -1, T6Index.JoinText()
				menu:registerEventHandler("unc_lobby_tick", function(m, event)
					if m.uncTickFailed then return true end
					local fine, problem = pcall(function()
						ticks = ticks + 1
						if ticks % 4 == 1 then
							pcall(pollOnlineCount)
							m.uncStats:update()
						end
						if m.uncOccluded then return end
						if ticks % 80 == 1 then Engine.Exec(controller, "servers quiet") end
						local gen = T6Index.Status()
						if gen ~= shownGen or ticks % 8 == 1 then
							shownGen = gen
							quick.fill()
						end
						-- The mouse took the lobby's buttons again: the row lets go.
						local left = quick.leftFocused()
						if quick.selected ~= nil and left ~= nil and left ~= quick.leftButton then quick.select(nil) end
						local joinText = T6Index.JoinText()
						if joinText ~= lastJoin then
							lastJoin = joinText
							quick.setNote(joinText)
						end
						askPinIfNeeded(m, controller, joinText)
						showConnecting(m, controller)
					end)
					if not fine then
						m.uncTickFailed = true
						log("ONLINE lobby: " .. tostring(problem))
					end
					return true
				end)
				menu:addElement(LUI.UITimer.new(250, "unc_lobby_tick", false, menu))
				quick.fill()
			end)
			if not ok then log("ONLINE lobby: " .. tostring(err)) end
		end
		if reopened then IX.openingOnline = nil end
		return menu
	end
end

-- ---------------------------------------------------------------------------------------------------------
-- The ONLINE button's first press of a run: a CONNECTING window checks that UNC answers (T6Index.UncProbe)
-- and, on the Switch, that this is the newest release (T6Index.UpdateStatus / UpdateCommand: the updater
-- of nx/host/host_update.cpp, the launcher's). Once both pass, the ONLINE lobby opens and later presses go
-- straight there. An outdated game stays offline: A downloads and installs the update, then the game
-- restarts the way the Multiplayer / Zombies buttons switch modes. A check GitHub does not answer (no
-- route to it, its rate limit) does not keep the player offline: UNC answering is enough then.
-- ---------------------------------------------------------------------------------------------------------
local CHECK_LINES = 10
local CHECK_WIDTH = 72   -- characters on a line of the window (CoD.fonts.Default)

-- A release's description as lines: Markdown marks dropped, wrapped, at most maxLines (the last "...").
local function releaseLines(text, maxLines)
	local lines = {}
	for paragraph in string.gmatch(string.gsub(text or "", "\r", "") .. "\n", "([^\n]*)\n") do
		paragraph = string.gsub(string.gsub(string.gsub(paragraph, "^%s*#+%s*", ""), "%*%*", ""), "^%s*[%*%-]%s+", "- ")
		local line = ""
		for word in string.gmatch(paragraph, "%S+") do
			if line == "" then
				line = word
			elseif string.len(line) + 1 + string.len(word) <= CHECK_WIDTH then
				line = line .. " " .. word
			else
				table.insert(lines, line)
				line = word
			end
		end
		if line ~= "" or (#lines > 0 and lines[#lines] ~= "") then table.insert(lines, line) end
	end
	while #lines > 0 and lines[#lines] == "" do table.remove(lines) end
	if #lines > maxLines then
		while #lines > maxLines do table.remove(lines) end
		lines[maxLines] = cut(lines[maxLines], CHECK_WIDTH - 4) .. " ..."
	end
	return lines
end

LUI.createMenu[checkIdentity] = function(controller)
	local menu = CoD.Menu.New(checkIdentity)
	IX.checkMenu = menu
	menu:setOwner(controller)
	menu.controller = controller
	if menu.addLargePopupBackground then menu:addLargePopupBackground() end
	menu:addBackButton()
	local function text(y, font, size, color)
		local t = LUI.UIText.new()
		t:setLeftRight(false, false, -440, 440)
		t:setTopBottom(false, false, y, y + size)
		t:setFont(font)
		t:setAlignment(LUI.Alignment.Center)
		t:setText("")
		if color then tint(t, color) end
		menu:addElement(t)
		return t
	end
	local big, small = CoD.textSize.Big, CoD.textSize.Default
	menu.heading = text(-220, CoD.fonts.Big, big)
	menu.lines = {}
	for i = 1, CHECK_LINES do
		menu.lines[i] = text(-220 + big + 16 + (i - 1) * (small + 6), CoD.fonts.Default, small)
	end
	menu.status = text(40, CoD.fonts.Default, small)
	menu.hint = text(72, CoD.fonts.Default, small, GREY)
	menu.dots = {}
	for i = 1, SPIN_DOTS do
		local x = math.floor(34 * SPIN_SIN[i] + 0.5)
		local y = math.floor(-34 * SPIN_SIN[(i + 2) % SPIN_DOTS + 1] + 0.5) - 30
		local dot = LUI.UIImage.new()
		dot:setLeftRight(false, false, x - 5, x + 5)
		dot:setTopBottom(false, false, y - 5, y + 5)
		tint(dot, WHITE, 0)
		menu:addElement(dot)
		menu.dots[i] = dot
	end
	menu.head = 1

	-- What the window shows: a heading, lines (each {text, color}), or the spinner with a status line.
	local function show(m, view, heading, lines, status, hint, spinning, prompt)
		m.view = view
		m.spinning = spinning
		m.heading:setText(heading)
		for i = 1, CHECK_LINES do
			local line = lines[i]
			m.lines[i]:setText(line and line[1] or "")
			tint(m.lines[i], (line and line[2]) or WHITE)
		end
		m.status:setText(status or "")
		m.hint:setText(hint or "")
		local hintTop = spinning and 72 or 200   -- under the spinner's status, or under the lines
		m.hint:setTopBottom(false, false, hintTop, hintTop + small)
		if not spinning then
			for i = 1, SPIN_DOTS do m.dots[i]:setAlpha(0) end
		end
		if m.prompt then m.prompt:close(); m.prompt = nil end
		if prompt then
			m.prompt = CoD.ButtonPrompt.new(prompt[1], prompt[2], m, prompt[3], false, nil, false, nil, prompt[4])
			m:addRightButtonPrompt(m.prompt)
		end
	end
	local function start(m)
		m.unc, m.uncWhy = "wait", ""
		T6Index.UncProbe(true)
		m.update = T6Index.UpdateCommand ~= nil and T6Index.UpdateStatus ~= nil
		-- An update installed earlier this run: its restart is still to come, not a new check.
		if m.update and T6Index.UpdateStatus() ~= "installed" then T6Index.UpdateCommand("check") end
		show(m, "wait", "CONNECTING", {}, "Connecting ...", "", true)
	end
	local function finish(m, online)
		if m.done then return end
		m.done = true
		menuTrace("ONLINE check finished: online " .. tostring(online) .. ", proceed " .. tostring(IX.checkProceed ~= nil), nil)
		local proceed = IX.checkProceed
		IX.checkProceed = nil
		CoD.Menu.goBack(m, m.controller)
		if online then
			IX.onlineChecked = true
			if proceed and IX.errorPopup ~= nil then
				-- After a failed join the engine opens its error popup over this window. Building the ONLINE
				-- lobby under it fails (a nil index in the stock MainLobby), and the UNC ONLINE screen then
				-- showed over the main menu. Open the lobby once the player closes the error popup.
				menuTrace("ONLINE: an error popup is up; the ONLINE lobby opens when it closes", nil)
				IX.afterErrorPopup = proceed
			elseif proceed then
				local ok, err = pcall(proceed)
				if not ok then log("ONLINE: " .. tostring(err)) end
			end
		else
            IX.findMatchAfterOnline=nil
		end
	end
	menu:registerEventHandler("unc_check_update", function(m, event)
		if m.update and T6Index.UpdateStatus() == "available" then T6Index.UpdateCommand("install") end
		return true
	end)
	menu:registerEventHandler("unc_check_retry", function(m, event)
		if m.view == "uncfail" or m.view == "failed" then start(m) end
		return true
	end)
	menu:registerEventHandler("unc_check_restart", function(m, event)
		if m.view == "installed" and T6Index.UpdateCommand("restart") then
			log("ONLINE: update installed; restarting")
			Engine.Exec(m.controller, "quit")
		end
		return true
	end)
	menu:registerEventHandler("button_prompt_back", function(m, event)
		if m.view == "downloading" then
			T6Index.UpdateCommand("cancel")   -- back to the update offer
		elseif m.view ~= "extracting" then    -- never leave half-installed files
			finish(m, false)
		end
		return true
	end)
	menu:registerEventHandler("unc_check_tick", function(m, event)
		if m.done then return true end
		if m.spinning then
			m.head = m.head % SPIN_DOTS + 1
			for i = 1, SPIN_DOTS do
				local behind = (m.head - i) % SPIN_DOTS
				m.dots[i]:setAlpha(behind < 6 and (0.15 + 0.85 * (6 - behind) / 6) or 0.15)
			end
		end
		local phase, version, title, notes, err, current, doneKb, totalKb = "uptodate", "", "", "", "", "", 0, 0
		if m.update then phase, version, title, notes, err, current, doneKb, totalKb = T6Index.UpdateStatus() end
		if m.unc == "wait" then m.unc, m.uncWhy = T6Index.UncProbe(false) end
		if phase == "available" then
			if m.view ~= "update" then
				log("ONLINE: version " .. version .. " is out, this game is " .. current .. ": update required")
				local lines = {
					{"Version " .. version .. " is out. This game is version " .. current .. "."},
					{"Update it to play online."},
					{""},
					{cut(title ~= "" and title or version, CHECK_WIDTH), ORANGE},
				}
				for _, line in ipairs(releaseLines(notes, CHECK_LINES - #lines)) do table.insert(lines, {line, GREY}) end
				show(m, "update", "UPDATE REQUIRED", lines, "", "The game restarts once the update is installed.", false,
					{"primary", "UPDATE", "unc_check_update", "U"})
			end
		elseif phase == "downloading" then
			local size = totalKb > 0 and string.format("%.1f / %.1f MB", doneKb / 1024, totalKb / 1024)
				or string.format("%.1f MB", doneKb / 1024)
			if m.view ~= "downloading" then
				show(m, "downloading", "DOWNLOADING UPDATE", {{"Version " .. version}}, size, "Back cancels the download.", true)
			else
				m.status:setText(size)
			end
		elseif phase == "extracting" then
			local done = totalKb > 0 and math.floor(100 * doneKb / totalKb) or 0
			if m.view ~= "extracting" then
				show(m, "extracting", "INSTALLING UPDATE", {{"Version " .. version}}, "", "Do not turn off the console.", true)
			end
			m.status:setText(done .. "%")
		elseif phase == "installed" then
            if not m.restartAttempted then
                m.restartAttempted = true
                show(m, "installed", "UPDATE INSTALLED", {{"Version " .. version .. " is installed."},
                    {"Restarting ..."}}, "", "", false)
                if T6Index.UpdateCommand("restart") then
                    log("ONLINE: update installed; restarting automatically")
                    m.done = true
                    Engine.Exec(m.controller, "quit")
                else
                    show(m, "installed", "UPDATE INSTALLED", {{"Version " .. version .. " is installed."},
                        {"Close and reopen the game to use the update."}}, "", "", false)
                end
            end
		elseif phase == "failed" then
			if m.view ~= "failed" then
				log("ONLINE: the update failed: " .. tostring(err))
				show(m, "failed", "UPDATE FAILED", {{cut(err, 100)}, {""}, {"Online play needs version " .. version .. "."}},
					"", "", false, {"primary", "TRY AGAIN", "unc_check_retry", "R"})
			end
		elseif phase == "checking" or phase == "idle" or m.unc == "wait" then
			local status = (phase == "checking" or phase == "idle") and "Checking for updates ..." or "Reaching the UNC server ..."
			if m.view ~= "wait" then show(m, "wait", "CONNECTING", {}, status, "", true) else m.status:setText(status) end
		elseif m.unc == "fail" then
			if m.view ~= "uncfail" then
				log("ONLINE: " .. tostring(m.uncWhy))
				show(m, "uncfail", "CANNOT CONNECT", {{cut(m.uncWhy or "", 100)}, {""},
					{"Check the console's internet connection, then try again."}}, "", "", false,
					{"primary", "TRY AGAIN", "unc_check_retry", "R"})
			end
		else
			if phase == "checkfailed" then log("ONLINE: no update check (" .. tostring(err) .. "); UNC answered") end
			finish(m, true)
		end
		return true
	end)
	menu:addElement(LUI.UITimer.new(80, "unc_check_tick", false, menu))
	start(menu)
	return menu
end

-- The main menu's ONLINE button (retail: CoD.MainMenu.OpenMainLobbyRequested's checks, then OpenMainLobby).
-- This is a function, not a block: CoD.MainMenu may not exist yet when this file loads (the main menu module
-- creates it), and the T6R system-link patch (hks_pc/hks_lib_package.cpp, T.PatchMainMenu) calls it once the
-- main menu is loaded, before it puts its "Online Mode will be implemented soon" notice on the button.
IX.installOnlineMenu = function()
	if CoD.MainMenu == nil then
		return false
	end
	if IX.onlineMenuInstalled then
		return true
	end
	IX.onlineMenuInstalled = true
	local function openOnline(menu, event)
		mainMenu = menu
		local c = (event and event.controller) or 0
		menuTrace("ONLINE: opening MainLobby from " .. tostring(menu and menu.menuName) .. " ("
			.. ((menu ~= nil and menu.getParent ~= nil and menu:getParent() ~= nil) and "attached" or "DETACHED") .. ")", nil)
		enterUncSession()
		IX.openingOnline = true
		local lobby
		local ok, err = pcall(function()
			if menu.buttonList ~= nil and menu.buttonList.saveState ~= nil then menu.buttonList:saveState() end
			if CoD.MainMenu.InitializeLocalPlayers ~= nil then CoD.MainMenu.InitializeLocalPlayers(c) end
			lobby = menu:openMenu("MainLobby", c)
		end)
		IX.openingOnline = nil
		if ok and lobby ~= nil then
			-- In the main menu's place, as retail's OpenMainLobby leaves it (Zombies: the globe follows it).
			if CoD.isZombie and CoD.GameGlobeZombie ~= nil and CoD.GameGlobeZombie.gameGlobe ~= nil then
				CoD.GameGlobeZombie.gameGlobe.currentMenu = lobby
			end
			menu:close()
            if IX.findMatchAfterOnline then IX.findMatchAfterOnline(lobby) end
		else
			log("ONLINE: MainLobby did not open (" .. tostring(err) .. "); the UNC ONLINE screen instead")
			IX.onlineLobby = nil
            IX.findMatchAfterOnline=nil
			pcall(function() menu:openPopup(onlineIdentity, c) end)
		end
		return true
	end
	CoD.MainMenu.OpenMainLobbyRequested = function(menu, event)
		menuTrace("ONLINE requested from " .. tostring(menu and menu.menuName) .. " (event " .. tostring(event and event.name)
			.. ", onlineChecked " .. tostring(IX.onlineChecked) .. ", check running " .. tostring(IX.checkProceed ~= nil) .. ")", nil)
		-- Um ONLINE lobby ja' aberto (o Career fica por cima dele e o MainMenu atras dispara o pedido ao
		-- voltar): abrir outro empilhava [MainLobby@2,MainLobby@2] e o menu inteiro aparecia duplicado
		-- ao abrir e fechar o Career. O pedido e' ignorado enquanto o lobby existente estiver na arvore.
		local existing = IX.onlineLobby
		if existing ~= nil and existing.getParent ~= nil then
			local alive = false
			pcall(function() alive = existing:getParent() ~= nil end)
			if alive then
				menuTrace("ONLINE requested while the ONLINE lobby is already open; ignored", nil)
				return true
			end
		end
		-- A CONNECTING window is already up (the engine can ask twice, see ReopenServerBrowser): that one goes on.
		local running = IX.checkMenu
		if running ~= nil and not running.done and running.getParent ~= nil and running:getParent() ~= nil then
			menuTrace("ONLINE requested again while the check runs; ignored", nil)
			return true
		end
		if event == nil or event.name ~= "reopen_serverbrowser" then
			-- The player pressed ONLINE (the error popup takes all input while it is up, so it is gone).
			IX.afterErrorPopup = nil
			IX.errorPopup = nil
		end
        -- Clear LAN isolation before the first UNC availability probe, as well as on lobby entry.
        if Engine.T6RIsSwitch ~= nil and Engine.T6RIsSwitch() then Engine.SetDvar("net_lan_only", 0) end
		local testMode = UIExpression.DvarString(nil, "ui_unc_selftest")
		if IX.onlineChecked or T6Index.UncProbe == nil or (testMode ~= nil and testMode ~= "" and testMode ~= "0") then
			return openOnline(menu, event)
		end
		-- The first press of the run: the CONNECTING window's checks, then the ONLINE lobby (or not).
		IX.checkProceed = function() openOnline(menu, event) end
		local ok, err = pcall(function() menu:openPopup(checkIdentity, (event and event.controller) or 0) end)
		if not ok then
			log("ONLINE check: " .. tostring(err))
			IX.checkProceed = nil
			return openOnline(menu, event)
		end
		return true
	end
	-- Back from a match joined through UNC: UI_SetActiveMenu 12 (cl_ui_client.cpp) opens the main menu and
	-- sends it reopen_serverbrowser, which retail answers by reopening its online server browser. That
	-- browser is not in this client (an "attempt to index a nil value", then UI Error 49515); the player
	-- lands in the ONLINE lobby instead, where the SERVER BROWSER is.
	CoD.MainMenu.ReopenServerBrowser = function(menu, event)
		menuTrace("reopen_serverbrowser on " .. tostring(menu and menu.menuName) .. " (back from a match or an error)", "MainMenu")
		-- The engine can send it twice for one main menu (UI_SetActiveMenu 12 twice after a failed join):
		-- the second one opened a second CONNECTING window, then the ONLINE screen over the main menu.
		if menu ~= nil then
			if menu.uncReopened then
				menuTrace("reopen_serverbrowser again on the same main menu; ignored", nil)
				return true
			end
			menu.uncReopened = true
		end
		if menu and not CoD.isZombie and matchmakingSession() and T6Index.JoinBusy and T6Index.JoinBusy() then
			-- Native indexed return will reopen the public lobby. Leave the pending report
			-- for that menu so the automatic join cannot close it over the Online lobby.
			local timer
			menu:registerEventHandler("unc_matchmaking_return_tick", function(m)
				if T6Index.JoinBusy() then return true end
				timer:close()
				CoD.MainMenu.OpenMainLobbyRequested(m, event)
				return true
			end)
			timer = LUI.UITimer.new(250, "unc_matchmaking_return_tick", false, menu)
			menu:addElement(timer)
			return true
		end
		local ok, err = pcall(CoD.MainMenu.OpenMainLobbyRequested, menu, event)
		if not ok then log("ONLINE after the match: " .. tostring(err)) end
		return true
	end
	return true
end
IX.installOnlineMenu()

-- ui_unc_selftest 1 (developers): from the first main menu, press ONLINE, check the lobby's buttons, open
-- Create a Class and Scorestreaks (Multiplayer) and report the unlocks, then Back to the main menu, all to
-- the console ([client] LUI: selftest ...). The steps run on the lobby once it has the main menu's place.
local function selftest(menu, controller)
	local testMode = UIExpression.DvarString(nil, "ui_unc_selftest")
	log("selftest: mode=" .. tostring(testMode))
    if testMode=="10" then
        if IX.selftestDone then return end
        IX.selftestDone=true
        local active=UIExpression.DvarString(nil,"fs_game") or ""
        log("selftest: restart boot mode="..(CoD.isZombie and "zm" or "mp").." fs_game="..active)
        -- The clean restarted process resumes via the native one-shot marker.
        -- Only the initial active-mod process initiates Find Match here.
        if active~="" then
            menu:registerEventHandler("unc_findmatch_restart_smoke",function(self)
                log("selftest: restart initiating Find Match")
                IX.openMatchmakingOnline(self,controller)
                return true
            end)
            menu:addElement(LUI.UITimer.new(1500,"unc_findmatch_restart_smoke",true,menu))
        end
        return
    end
	if (testMode ~= "1" and testMode ~= "2" and testMode ~= "3" and testMode ~= "4" and testMode ~= "5" and testMode ~= "6" and testMode ~= "7" and testMode ~= "8" and testMode ~= "9" and testMode ~= "11" and testMode ~= "12") or IX.selftestDone then return end
	IX.selftestDone = true
	local step, current, popups = 0, menu, {}
    local livePlaylistTries=0
	local function say(text) log("selftest: " .. text) end
	local function try(what, fn)
		local ok, a, b = pcall(fn)
		say(what .. " = " .. (ok and (tostring(a) .. (b ~= nil and (", " .. tostring(b)) or "")) or ("ERROR " .. tostring(a))))
	end
	local handler
	local function arm(m)
		current = m
		m:registerEventHandler("unc_selftest", handler)
		m:addElement(LUI.UITimer.new(2500, "unc_selftest", false, m))
	end
	handler = function(self, event)
		if self ~= current then return true end
		step = step + 1
		if step == 1 then
			try("ONLINE", function() return CoD.MainMenu.OpenMainLobbyRequested(self, {controller = controller}) end)
			try("MainLobby open", function() return IX.onlineLobby ~= nil end)
			try("main menu closed", function() return self:getParent() == nil end)
			if testMode == "4" and not CoD.isZombie and IX.onlinePane then
				try("online menu order", function()
					local p = IX.onlinePane
					local body = p.body
					local names = {}
					local function mark(button, text) if button then names[button] = text end end
					mark(body.matchmakingButton, "Matchmaking")
					mark(p.uncBrowserButton, "Server Browser")
					mark(body.customGamesButton, "Host a Match")
					mark(p.uncLoadoutSpacer, "/")
					mark(p.uncCacButton, "Create a Class")
					mark(p.uncRewardsButton, "Scorestreaks")
					mark(body.barracksButton, "Barracks")
					mark(p.uncOptionsSpacer, "/")
					mark(body.theaterButton, "Theater")
					mark(body.codtvButton, "CodTv")
					mark(p.uncModsButton, "Mods")
					mark(body.optionsButton, "Options")
					local order, child = {}, body.buttonList:getFirstChild()
					for i = 1, 64 do
						if not child then break end
						if names[child] or child.actionEventName then
							order[#order + 1] = names[child] or child.actionEventName
						end
						child = child:getNextSibling()
					end
					return table.concat(order, " ")
				end)
			end
			if IX.onlineLobby ~= nil then arm(IX.onlineLobby) end
		elseif step == 2 then
            if testMode == "11" then
                try("THEATER open", function()
                    self:processEvent({name = "open_theater_lobby", controller = controller})
                    return true
                end)
                step = -1000000
                return true
            end
            if testMode == "9" then
                IX.pagingSelftestTries=(IX.pagingSelftestTries or 0)+1
                if T6Index.PlaylistLatest then T6Index.PlaylistLatest() end
                if not refreshMatchmakingPlaylists() then
                    if IX.pagingSelftestTries<10 then step=1;return true end
                    say("paging ERROR: local catalog did not arrive");step=-1000000;return true
                end
                try("paging stock menu",function()
                    local m=self:openPopup("UNCMatchmakingPlaylists",controller)
                    say("paging total="..#matchmakingPlaylists.." pages="..m.uncPlaylistPageCount.." buttons="..#m.playlistButtons)
                    for page=2,m.uncPlaylistPageCount do
                        m:processEvent({name="playlist_button_action",controller=controller,itemInfo={uncPage=page}})
                        say("paging page="..m.uncPlaylistPage.." buttons="..#m.playlistButtons.." focus="..tostring(IX.matchmakingFocus))
                    end
                    local focus=IX.matchmakingFocus
                    m:processEvent({name="button_prompt_back",controller=controller})
                    m=self:openPopup("UNCMatchmakingPlaylists",controller)
                    say("paging restored page="..m.uncPlaylistPage.." focus="..tostring(IX.matchmakingFocus).." kept="..tostring(IX.matchmakingFocus==focus))
                    return true
                end)
                say("paging done");step=-1000000;return true
            end
            if testMode == "7" or testMode == "8" then
                try("matchmaking globe",function() IX.openZombieMatchmaking(self,controller);return true end)
                if testMode == "7" then step=-1000000 else
                    local globe=CoD.GameGlobeZombie.gameGlobe.currentMenu
                    local stage=0
                    globe:registerEventHandler("unc_zombie_globe_test",function()
                        stage=stage+1
                        local active=CoD.GameGlobeZombie.gameGlobe.currentMenu
                        if stage==1 then
                            try("globe map selection",function() CoD.SelectMapZombie.GamepadButton(active,{controller=controller,down=true,button="primary"});return true end)
                            active=CoD.GameGlobeZombie.gameGlobe.currentMenu
                            active:registerEventHandler("unc_zombie_location_test",function(m)
                                try("globe location selection",function() CoD.SelectStartLocZombie.StartLocInfoSelectedFromMap(m,{controller=controller});return m.selectedMapStartLocation end)
                                try("globe mode selection",function()
                                    local b=m.startLocOptionInfo.buttonList:getFirstChild()
                                    while b and not b.ref do b=b:getNextSibling() end
                                    if not b then error("No stock mode button") end
                                    CoD.SelectStartLocZombie.StartLocOptionButton(b,{controller=controller})
                                    return b.ref
                                end)
                                return true
                            end)
                            active:addElement(LUI.UITimer.new(4000,"unc_zombie_location_test",true,active))
                        end
                        return true
                    end)
                    globe:addElement(LUI.UITimer.new(4000,"unc_zombie_globe_test",true,globe))
                    step=-1000000
                end
                return true
            end
            if testMode == "5" or testMode == "6" then
                if testMode == "6" then
                    try("System Info from Options", function()
                        local options = self:openPopup("OptionsMenu", controller)
                        assert(options and options:getParent(), "OptionsMenu did not attach")
                        local systemInfo
                        local openMenu = options.openMenu
                        options.openMenu = function(menu, name, ...)
                            local opened = openMenu(menu, name, ...)
                            if name == "SystemInfo" then systemInfo = opened end
                            return opened
                        end
                        local opened, err = pcall(CoD.Options.OpenSystemInfo, options, {controller = controller})
                        options.openMenu = openMenu
                        if options:getParent() then options:close() end
                        assert(opened, err)
                        assert(systemInfo and systemInfo:getParent(), "SystemInfo did not attach")
                        systemInfo:close()
                        assert(self:getParent(), "online lobby did not remain attached")
                        for _, row in ipairs({0, 1, 2, 3, 4, 5, 6, 7, 10, 12}) do
                            local value = UIExpression.GetSystemInfo(controller, row)
                            assert(type(value) == "string" and value ~= "", "empty System Info row " .. row)
                        end
                        return "opened, 10 rows verified"
                    end)
                end
                try("matchmaking playlists",function()
                    popups[1]=self:openPopup("UNCMatchmakingPlaylists",controller)
                    return #popups[1].playlistButtons
                end)
                return true
            end
			if testMode == "4" then
				try("heatmap panel", function() return self.uncHeatmap ~= nil end)
				try("heatmap freshness", function() return self.uncHeatmap.uncStatus end)
				try("heatmap located", function() return self.uncHeatmap.uncLocated end)
				step = -1000000 -- leave ONLINE open for visual inspection; no lobby joins
				return true
			end
			if testMode == "2" or testMode == "3" then
				try("HOST LOBBY before match", function() hostServerLobby(self, controller, say); return true end)
				return true
			end
			local pane = IX.onlinePane
			local body = pane and pane.body
			try("buttons", function()
				if body == nil then return "no pane" end
				local function state(b) return b == nil and "none" or (b:getParent() ~= nil and "shown" or "hidden") end
				return "browser " .. state(body.matchmakingButton) .. ", host " .. state(body.customGamesButton) ..
					", cac " .. state(pane.uncCacButton) .. ", streaks " .. state(pane.uncRewardsButton) ..
					", solo " .. state(body.soloPlayButton) .. ", league " .. state(body.leaguePlayButton) ..
					", theater " .. state(body.theaterButton) .. ", codtv " .. state(body.codtvButton) ..
					", barracks " .. state(body.barracksButton) .. ", options " .. state(body.optionsButton)
			end)
			try("players online", onlineCountText)
			-- QUICK JOIN: what it shows, then right into it, select, and left back out (as a controller does).
			local q = self.uncQuick
			try("quick join", function()
				if q == nil then return "none" end
				q.fill()
				local names, popular = {}, 0
				for _, b in ipairs(q.recent) do
					if b.used then names[#names + 1] = b.host .. (b.s and " (listed)" or " (not listed)") end
				end
				for _, b in ipairs(q.popular) do if b.used then popular = popular + 1 end end
				return "recent [" .. table.concat(names, ", ") .. "], popular " .. popular ..
					(q.popularEmptyText ~= "" and (" (" .. q.popularEmptyText .. ")") or "")
			end)
			if q ~= nil then
				local function press(button) self:processEvent({name = "gamepad_button", button = button, down = true, controller = controller}) end
				try("right", function() press("right"); return q.selected and q.selected.host or "no row" end)
				-- select only on a row that names no listed server: the test never joins anyone's lobby
				if q.selected ~= nil and q.selected.s == nil then
					try("select", function() press("primary"); return q.noteText or "" end)
				end
				try("left", function() press("left"); return q.selected == nil and "back on the buttons" or "still on a row" end)
			end
			if CoD.isZombie then step = 8 end   -- no Create a Class or Scorestreaks in Zombies
		elseif step == 3 then
            if testMode == "5" or testMode == "6" then
                if testMode == "6" and popups[1] then
                    local requested=UIExpression.DvarString(nil,"unc_test_playlist")
                    local playlist=requested=="ffa" and "ffa" or "tdm"
                    local fixtureHost=requested=="nukejacked"
                    if fixtureHost then
                        livePlaylistTries=livePlaylistTries+1
                        if livePlaylistTries==1 and T6Index.PlaylistLatest then T6Index.PlaylistLatest() end
                        local match
                        if refreshMatchmakingPlaylists() then
                            for _,row in ipairs(matchmakingPlaylists) do
                                if type(row.name)=="string" and string.lower(row.name):match("^%s*nukejacked%s*$") then
                                    if match then match=false;break end
                                    match=row
                                end
                            end
                        end
                        if not match then
                            if livePlaylistTries<5 then step=2;return true end
                            say("Nukejacked ERROR: live playlist missing or ambiguous")
                            step=-1000000
                            return true
                        end
                        playlist=match.id
                        say("Nukejacked resolved from live catalog as "..playlist)
                    end
                    try(fixtureHost and "matchmaking Nukejacked search" or "matchmaking TDM search",function()
                        popups[1]:processEvent({name="playlist_button_action",controller=controller,
                            itemInfo={uncPlaylist=playlist,uncFixtureHost=fixtureHost}})
                        return true
                    end)
                end
                step=-1000000
                return true
            end
			try("CREATE A CLASS", function() popups[1] = IX.openClassEditor(self, controller); return popups[1] ~= nil end)
		elseif step == 5 then
			try("AreAllItemsUnlocked", function() return Engine.AreAllItemsUnlocked(controller) end)
			-- Every item of the table by its reference: how many are still locked or unpurchased (an unlock
			-- token), and the Peacekeeper (a DLC weapon) itself.
			local item, items, locked, unbought = nil, 0, 0, 0
			try("item scan", function()
				for i = 0, 511 do
					local ok, ref = pcall(UIExpression.GetItemRef, controller, i)
					if ok and type(ref) == "string" and ref ~= "" then
						items = items + 1
						if string.find(string.lower(ref), "peacekeeper", 1, true) then item = i end
						if UIExpression.IsItemLocked(controller, i) == 1 then locked = locked + 1 end
						if UIExpression.IsItemPurchased(controller, i) == 0 then unbought = unbought + 1 end
					end
				end
				return items .. " items, " .. locked .. " locked, " .. unbought .. " unpurchased"
			end)
			try("peacekeeper index", function() return item end)
			if item ~= nil then
				try("peacekeeper ref", function() return UIExpression.GetItemRef(controller, item) end)
				try("peacekeeper locked", function() return UIExpression.IsItemLocked(controller, item) end)
				try("peacekeeper DLC ok", function() return Engine.HasDLCForItem(controller, item) end)
				try("peacekeeper purchased", function() return UIExpression.IsItemPurchased(controller, item) end)
			end
			for _, name in ipairs({"tu6_enableDLCWeapons", "allItemsUnlocked", "allItemsPurchased"}) do
				try(name, function() return UIExpression.DvarString(nil, name) end)
			end
		elseif step == 7 then
			try("SCORESTREAKS", function()
				local lockLevel = IX.scorestreaksLock and IX.scorestreaksLock() or nil
				if lockLevel ~= nil then return true end
				popups[2] = IX.openScorestreaks(self, controller)
				return popups[2] ~= nil
			end)
		elseif step == 9 then
			-- Back out of the popups, then out of the lobby: the main menu again (the MainMenu wrapper says so).
			for i = 2, 1, -1 do
				if popups[i] ~= nil then pcall(function() popups[i]:processEvent({name = "button_prompt_back", controller = controller}) end) end
			end
		elseif step == 10 then
			IX.selftestBack = true
			try("Back", function() self:processEvent({name = "button_prompt_back", controller = controller}); return true end)
		elseif step == 11 then
			try("main menu again", function() return IX.selftestBack == "reopened" end)
			if testMode == "12" then
				try("BARRACKS open", function()
					popups[3] = self:openPopup("Barracks", controller)
					return popups[3] ~= nil
				end)
				arm(self)
			else
				say("done")
			end
		elseif step == 12 then
			try("BARRACKS menu", function() return popups[3] ~= nil and popups[3].menuName or "none" end)
			if popups[3] ~= nil then pcall(function() popups[3]:processEvent({name = "button_prompt_back", controller = controller}) end) end
			try("AAR open", function()
				CoD.AfterActionReport.GetStats(controller)
				popups[4] = self:openPopup("AfterActionReport", controller)
				return popups[4] ~= nil
			end)
			arm(self)
		elseif step == 13 then
			try("AAR stats", function()
				local stats = CoD.AfterActionReport.Stats
				return "rank=" .. tostring(stats and stats.currentRank) .. " scoreboard=" .. tostring(stats and stats.scoreboardData ~= nil)
			end)
			if popups[4] ~= nil then pcall(function() popups[4]:processEvent({name = "button_prompt_back", controller = controller}) end) end
			say("done")
		end
		return true
	end
	IX.selftestArm = arm
	arm(menu)
end

local createMainMenu = LUI.createMenu.MainMenu
LUI.createMenu.MainMenu = function(controller, ...)
	-- Diagnostico do retorno pos-partida: se esta linha nao aparece depois de
	-- EXE_DISCONNECTED, o evento `open_menu` do cliente nao chegou aqui.
	log("MAINMENU: factory start controller=" .. tostring(controller))
	IX.onlineLobby = nil   -- back on the main menu: the ONLINE lobby is gone
	-- NOT RETAIL (2026-12-12): o menu principal nao mostra globo (so' o lobby).
	if IX.hideStockGlobe then IX.hideStockGlobe() end
	local menu = createMainMenu(controller, ...)
	log("MAINMENU: factory done menu=" .. tostring(menu ~= nil))
	mainMenu = menu
	-- NOT RETAIL (2026-12-12): o placar da partida entra na lista ao voltar ao frontend, sem o AAR.
	if type(IX.recordFinishedMatch) == "function" then IX.recordFinishedMatch(controller) end
	-- NOT RETAIL: the main menu is created before the lobby it replaces closes, and the closing lobby can
	-- take the report down with it. The pending AAR is checked one timer tick later (disposable timer).
	if IX.openPendingAAR then
		menu:registerEventHandler("unc_mainmenu_aar", function(m, event)
			IX.openPendingAAR(m, (event and event.controller) or controller)
			return true
		end)
		menu:addElement(LUI.UITimer.new(250, "unc_mainmenu_aar", true, menu))
		log("MAINMENU: AAR timer armed")
	end
	if IX.selftestBack == true then
		IX.selftestBack = "reopened"
		pcall(IX.selftestArm, menu)   -- the self-test's last step runs here
	end
	local testOk, testErr = pcall(selftest, menu, controller)
	if not testOk then log("selftest: ERROR " .. tostring(testErr)) end
	local ok, err = pcall(rejoinAfterRestart, menu, controller)
	if not ok then log("SERVER BROWSER rejoin: " .. tostring(err)) end
	return menu
end

-- ---------------------------------------------------------------------------------------------------------
-- The lobby itself (retail PrivateLocalGameLobby, the CREATE GAME lobby): a lobby UNC lists is titled
-- UNC LOBBY (Engine.Localize gives PLATFORM_SYSTEM_LINK_CAPS that name while the menu builds, the way the
-- SOLO lobby gets its own, lui_inject_local_match.cpp), and its host gets UNC LOBBY SETTINGS. Any other
-- lobby (System Link) is built exactly as before.
-- ---------------------------------------------------------------------------------------------------------
local function uncLobbyKind()
	local ok, kind = pcall(T6Index.Lobby)
	return ok and (tonumber(kind) or 0) or 0
end

-- NOT RETAIL: the stock AAR only opens from PublicGameLobby/LeaguePlayPartyLobby, and an UNC match
-- returns to a PublicGameLobby (matchmaking) or a PrivateGameLobby. CL_DisconnectError sets
-- ui_display_aar for EXE_MATCHENDED; this opens the stock report, online only (System Link has neither
-- Barracks nor AAR).
local function aarPending()
	local ok, value = pcall(UIExpression.DvarBool, nil, "ui_display_aar")
	return ok and tonumber(value) == 1
end

-- NOT RETAIL (2026-12-05): the report stays up until the player closes it. The dvar used to be
-- cleared right after the report opened, and the lobby's own check then took the report down a
-- moment after the lobby loaded. The dvar now stays set while the report is up: the player's Close
-- prompt clears it, and while it is still set the lobby check puts the report back if a lobby
-- rebuild took it down (the report is a popup of the lobby menu).
IX.aarMenu = nil
IX.aarDismissed = false
-- NOT RETAIL (2026-12-05): o relatorio aberto nao depende mais do dvar. O caminho stock da lobby
-- zera `ui_display_aar` no instante em que abre o relatorio; com o dvar zerado o check da lobby
-- desistia e a proxima reconstrucao da lobby derrubava o relatorio. Este flag acompanha o proprio
-- relatorio (a factory marca, o Close do jogador limpa), entao o check da lobby consegue repor um
-- relatorio que caiu sem o jogador ter fechado.
IX.aarPending = false
local function aarOpen()
	return IX.aarMenu ~= nil
end
local function aarRelease()
	Engine.SetDvar("ui_display_aar", 0)
	IX.aarDismissed = false
	IX.aarPending = false
	-- Cada partida grava uma vez so': o proximo relatorio pendente libera a gravacao de novo.
	IX.aarRecorded = false
end
local createAfterActionReport = LUI.createMenu.AfterActionReport
if type(createAfterActionReport) == "function" then
	LUI.createMenu.AfterActionReport = function(controller, ...)
		local menu = createAfterActionReport(controller, ...)
		IX.aarMenu = menu
		IX.installAARScoreboard()
		-- So' um relatorio pedido pelo fim de partida (o dvar) fica pendente; um AAR aberto pelo
		-- Barracks nao deve ser reaberto depois que o jogador o fechar.
		IX.aarPending = aarPending() or IX.aarPending
		local stockProcess = menu.processEvent
		menu.processEvent = function(self, event)
			if event ~= nil and (event.name == "show_rate_match" or event.name == "button_prompt_back") then
				IX.aarDismissed = true
			end
			return stockProcess(self, event)
		end
		local stockClose = menu.close
		menu.close = function(self)
			if IX.aarMenu == self then IX.aarMenu = nil end
			if IX.aarDismissed then aarRelease() end
			return stockClose(self)
		end
		return menu
	end
	log("AAR: report factory hooked")
else
	log("AAR: report factory missing, not hooked")
end

-- NOT RETAIL (2026-12-06): a aba SCOREBOARD do AAR.
--
-- A pagina do placar e' a do proprio jogo (CoD.AfterActionReport.GetScoreboardWidget ->
-- CreateScoreBoardBody com frontEndOnly): no frontend ela le Engine.GetAARScoreboard, que agora devolve
-- todos os jogadores da partida anterior, e desenha o placar igual ao do jogo (nome, time, colunas).
-- Dois problemas a contornar: a chamada stock e' feita aqui dentro (o corpo stock e' local do menu do
-- AAR), com o dono do widget definido -- aberto pela lobby o relatorio nao tem m_ownerController e o
-- corpo cai em "number expected for loop variables", deixando a aba vazia; e, se o corpo stock falhar
-- por qualquer outro motivo, uma tabela simples com os mesmos dados e' desenhada no lugar.
IX.aarScoreboardText = function(value)
	if value == nil then return "" end
	if type(value) == "string" then return value end
	if type(value) == "boolean" then return value and "1" or "0" end
	return tostring(value)
end

-- Uma linha do placar: o nome a esquerda e uma celula por coluna do jogo.
IX.aarScoreboardRow = function(name, values, gray)
	local box = LUI.UIElement.new()
	box:setLeftRight(true, false, 0, 900)
	box:setTopBottom(true, false, 0, 26)
	local player = LUI.UIText.new()
	player:setLeftRight(true, false, 0, 300)
	player:setTopBottom(true, false, 0, 26)
	player:setFont(CoD.fonts["Condensed"])
	player:setAlignment(LUI.Alignment.Left)
	if gray then player:setRGB(CoD.gray.r, CoD.gray.g, CoD.gray.b) end
	player:setText(IX.aarScoreboardText(name))
	box:addElement(player)
	for index = 1, #values do
		local cell = LUI.UIText.new()
		cell:setLeftRight(true, false, 300 + (index - 1) * 120, 300 + (index - 1) * 120 + 120)
		cell:setTopBottom(true, false, 0, 26)
		cell:setFont(CoD.fonts["Condensed"])
		cell:setAlignment(LUI.Alignment.Left)
		if gray then cell:setRGB(CoD.gray.r, CoD.gray.g, CoD.gray.b) end
		cell:setText(IX.aarScoreboardText(values[index]))
		box:addElement(cell)
	end
	return box
end

-- A tabela de reserva: o placar da partida anterior (Engine.GetAARScoreboard) do jeito mais simples,
-- uma linha por jogador, na ordem de pontos.
IX.aarScoreboardPage = function(controller)
	controller = tonumber(controller) or 0
	local widget = LUI.UIElement.new()
	local width = CoD.AfterActionReport.ScoreBoardWidgetContainerWidth
	if width == nil then width = 960 end
	widget:setLeftRight(false, false, -width / 2, width / 2)
	widget:setTopBottom(true, true, CoD.AfterActionReport.ScoreBoardWidgetContainerTopOffset or 50,
		-(CoD.AfterActionReport.ScoreBoardWidgetContainerBottomOffset or 80))
	local list = LUI.UIVerticalList.new()
	list:setLeftRight(true, true, 0, 0)
	list:setTopBottom(true, true, 0, 0)
	widget:addElement(list)
	local scoreboard = Engine.GetAARScoreboard(controller)
	local members = (scoreboard and scoreboard.members) or {}
	local columns = tonumber(CoD.AfterActionReport.NumScoreboardDataColumns) or 5
	-- Os titulos das colunas sao os do jogo (a mesma tabela que o placar do HUD le).
	local titles = {}
	for index = 1, columns do
		local ok, header = pcall(UIExpression.GetScoreboardColumnHeader, controller, index - 1)
		if not ok or type(header) ~= "string" or header == "" then header = "MPUI_SCORE" end
		titles[index] = Engine.Localize(header .. "_CAPS")
	end
	list:addElement(IX.aarScoreboardRow("PLAYER", titles, true))
	list:addSpacer(6)
	local sorted = {}
	for index = 1, #members do sorted[#sorted + 1] = members[index] end
	table.sort(sorted, function(left, right)
		local a = tonumber(left.playerScore) or 0
		local b = tonumber(right.playerScore) or 0
		if a ~= b then return a > b end
		return IX.aarScoreboardText(left.playerName) < IX.aarScoreboardText(right.playerName)
	end)
	for index = 1, #sorted do
		local member = sorted[index]
		local values = {}
		for column = 1, columns do
			values[column] = member["scoreBoardColumn" .. column]
		end
		values[#values + 1] = member.scoreBoardColumn6
		list:addElement(IX.aarScoreboardRow(member.playerName or "", values, false))
		list:addSpacer(2)
	end
	return widget
end

IX.installAARScoreboard = function()
	if IX.aarScoreboardInstalled then return end
	if type(CoD.AfterActionReport) ~= "table" or type(CoD.AfterActionReport.GetScoreboardWidget) ~= "function" then
		log("AAR: scoreboard page not installed, the report module is missing")
		return
	end
	IX.aarScoreboardInstalled = true
	local stockWidget = CoD.AfterActionReport.GetScoreboardWidget
	CoD.AfterActionReport.GetScoreboardWidget = function(controller)
		controller = tonumber(controller) or 0
		IX.guardScoreBoardController()
		local ok, widget = pcall(stockWidget, controller)
		if ok and widget ~= nil then
			log("AAR: scoreboard tab drawn by the stock page")
			return widget
		end
		log("AAR: stock scoreboard page failed (" .. tostring(widget) .. "), drawing the AAR table")
		local pageOk, page = pcall(IX.aarScoreboardPage, controller)
		if pageOk then return page end
		log("AAR: AAR scoreboard table failed (" .. tostring(page) .. ")")
		return LUI.UIElement.new()
	end
	log("AAR: scoreboard page installed")
end

-- NOT RETAIL: the stock CreateScoreBoardBody loops over self.m_ownerController; when the HUD or
-- the AAR builds a scoreboard without an owner (the UNC lobby has no controller) the limit is nil
-- and the whole page is dropped with "number expected for loop variables". Default it to 0.
IX.guardScoreBoardController = function()
	if IX.scoreBoardControllerGuarded then return end
	if type(CreateScoreBoardBody) ~= "function" then return end
	IX.scoreBoardControllerGuarded = true
	local stock = CreateScoreBoardBody
	CreateScoreBoardBody = function(self, controller, frontEndOnly)
		if type(controller) ~= "number" then controller = 0 end
		-- O corpo le o dono do widget para saber quantas linhas desenhar; sem ele a pagina inteira cai
		-- com "number expected for loop variables" e a aba fica vazia.
		if type(self) == "table" and self.m_ownerController == nil then
			self.m_ownerController = controller
		end
		return stock(self, controller, frontEndOnly)
	end
end

IX.openPendingAAR = function(menu, controller)
	local where = tostring(menu and menu.menuName)
	if not aarPending() and not IX.aarPending then
		log("AAR: no pending report on " .. where)
		return
	end
	if aarOpen() then
		log("AAR: report already open, not opening another on " .. where)
		return
	end
	IX.aarDismissed = false
	log("AAR: pending report found on " .. where .. ", opening")
	-- NOT RETAIL (2026-12-12): o placar da partida entra na lista local assim que o relatorio aparece,
	-- mesmo quando a pagina do AAR nao carrega. Antes a gravacao so' rodava depois de o relatorio
	-- abrir, e no Zombies ele falha ("unable to load module t6.menus.afteractionreportmenu"): nenhuma
	-- partida era salva.
	if type(IX.recordLeaderboard) == "function" and not IX.aarRecorded then
		IX.aarRecorded = true
		local saved, saveErr = pcall(IX.recordLeaderboard, controller)
		if not saved then log("LEADERBOARDS: record failed (" .. tostring(saveErr) .. ")") end
	end
	-- The stock AAR keeps the controller in a file-local and hands it to every page, so a nil
	-- controller leaves the scoreboard page indexing nil; PC has controller 0.
	controller = tonumber(controller) or 0
	local ok, err = pcall(function()
		require("T6.Menus.AfterActionReportMenu")
		IX.guardScoreBoardController()
		if type(CoD.AfterActionReport) ~= "table" or type(CoD.AfterActionReport.OpenAfterActionReport) ~= "function" then
			error("CoD.AfterActionReport.OpenAfterActionReport missing")
		end
		CoD.AfterActionReport.OpenAfterActionReport(menu, controller)
	end)
	if ok then
		log("AAR: opened on " .. where)
	else
		log("AAR: ERROR on " .. where .. ": " .. tostring(err))
	end
end

-- The lobby can already exist when the match ends (the client stays in the host's lobby), so the lobby
-- checks the pending dvar itself, once a second, and stops once the report is open.
IX.guardPendingAAR = function(menu, controller)
	if menu.uncAARChecked then return end
	menu.uncAARChecked = true
	log("AAR: lobby check on " .. tostring(menu.menuName))
	-- NOT RETAIL (2026-11-25): this timer fired once only. It had already fired long before the match
	-- ended, so the report set at match end waited for the lobby menu to be rebuilt (20 s in the 19:10
	-- log) and then opened exactly while the next match was starting, drawn on the frontend root that
	-- was just deactivated: the screen froze. Repeat once a second so the report opens right after the
	-- match, and give up after a few failures so a broken report cannot loop.
	local function stop()
		if menu.uncAARTimer ~= nil then
			pcall(function() menu.uncAARTimer:close() end)
			menu.uncAARTimer = nil
		end
	end
	menu.uncAARTimer = LUI.UITimer.new(1000, "unc_pending_aar", true, menu)
	menu:registerEventHandler("unc_pending_aar", function(m, event)
		if not aarPending() and not IX.aarPending then stop(); return true end
		if aarOpen() then m.uncAARMissing = 0; return true end   -- up: nothing to do
		if IX.aarDismissed then stop(); return true end
		-- Um relatorio que apareceu e que o jogador nao fechou caiu por uma reconstrucao da lobby,
		-- mesmo quando o dvar ja' foi zerado no caminho stock. Desiste so' se ele nao voltar.
		m.uncAARMissing = (m.uncAARMissing or 0) + 1
		if m.uncAARMissing > 3 then
			stop()
			aarRelease()
			log("AAR: report will not come back on " .. tostring(m.menuName))
			return true
		end
		-- Something other than the player took the report down (a lobby rebuild while the match
		-- results load): put it back, a bounded number of times so a broken report cannot loop.
		m.uncAARTries = (m.uncAARTries or 0) + 1
		if m.uncAARTries > 30 then
			stop()
			aarRelease()
			log("AAR: giving up on " .. tostring(m.menuName))
			return true
		end
		log("AAR: report went away, reopening on " .. tostring(m.menuName))
		IX.openPendingAAR(m, (event and event.controller) or controller)
		return true
	end)
	menu:addElement(menu.uncAARTimer)
	-- NOT RETAIL (2026-11-25): o relatorio ja esta pendente quando o lobby abre. Abrir aqui, e
	-- nao so no timer, porque o log de 20:06 mostrou `AAR: lobby check on PublicGameLobby` e mais
	-- nada: o timer nunca disparou e o relatorio ficou sem abrir.
	if aarPending() then IX.openPendingAAR(menu, controller) end
end

-- NOT RETAIL: both menu openers create through LUI.createMenu and return the menu, so one hook each
-- covers every menu however it is opened -- including a factory registered only later (PrivateGameLobby
-- is). These are the menus with a BARRACKS button that can also be up when a match ends: the matchmaking
-- lobby, the hosted/joined lobbies and the ONLINE lobby (a match can return there).
local aarMenus = {MainLobby = true, PublicGameLobby = true, PrivateGameLobby = true, PrivateLocalGameLobby = true}
local function guardOpenedMenu(menu, name, controller)
	if menu == nil or name == nil then return end
	if aarMenus[name] then IX.guardBarracksButton(menu, controller) end
	if name == "Barracks" then IX.installBarracksGuards(menu, controller) end
	-- NOT RETAIL (2026-12-12): o placar da partida entra na lista aqui, sem esperar o AAR.
	if aarMenus[name] and type(IX.recordFinishedMatch) == "function" then
		IX.recordFinishedMatch(controller)
	end
	if aarMenus[name] then IX.guardPendingAAR(menu, controller) end
end
for _, opener in ipairs({"openMenu", "openPopup"}) do
	local original = CoD.Menu[opener]
	if type(original) == "function" then
		CoD.Menu[opener] = function(menu, name, controller, ...)
			-- NOT RETAIL (2026-12-12): as telas de LEADERBOARDS do Zombies tambem abrem direto pelo
			-- lobby do jogo, sem o evento open_barracks. Instalar antes de criar o menu garante que ele
			-- registre as funcoes locais e nao as do stock (que ficam em "Loading...").
			if (name == "LeaderboardCarouselZM" or name == "LeaderboardZM") and
				type(IX.installZombieLeaderboards) == "function" then
				local installed = pcall(IX.installZombieLeaderboards)
				if not installed then log("LEADERBOARDS: install failed on " .. name) end
			end
			local opened = original(menu, name, controller, ...)
			guardOpenedMenu(opened, name, controller)
			return opened
		end
		log("BARRACKS/AAR: hooked CoD.Menu." .. opener)
	else
		log("BARRACKS/AAR: CoD.Menu." .. opener .. " missing, not hooked")
	end
end

-- ---------------------------------------------------------------------------------------------------------
-- NOT RETAIL (2026-12-09): a LOBBY LIST dos lobbies de espera, como o original: um menu separado.
--   O `lobbyPane` stock do lobby (ui/t6/lobbypanes.lua, addLobbyPaneElements) mostra a lista de
--     jogadores dentro do lobby. A LOBBY LIST e' a versao estendida dessa lista: um CoD.Menu
--     proprio, com o titulo MENU_LOBBY_LIST_CAPS, a lista a' esquerda e o playercard de quem esta'
--     focado a' direita -- os dois paineis que o original monta (`lobbyPane` + `overviewPane`).
--   A lista e' a mesma do lobby: CoD.LobbyPlayerLists.New/Update alimentado por
--     Engine.GetPlayersInLobby, com as linhas do original (rank, clantag, gamertag, status), a
--     linha de contagem ("N Players (M Max)") e a selecao da propria lista. Nao e' uma copia de
--     linhas de texto.
--   O card tem quatro blocos: o emblema quadrado e, embaixo, o calling card (4:1) a' esquerda; a'
--     direita, o bloco do nivel em cima e um vazio embaixo, do mesmo tamanho. Nao ha estatisticas.
--   O CAREER de quem esta' focado abre com C (o prompt da barra) ou clicando na linha do jogador na
--     lista; a do proprio jogador sai do perfil local e a de outro jogador avisa que nao foi
--     possivel puxar, porque o UNC nao manda esses numeros.
--   Abre pelo prompt L do lobby de espera (IX.ensureLobbyListPrompt) e pelo PLAYER CARD do popup
--     de um jogador; o Back refaz o lobby, sem deixar um lobby por cima do outro.
-- So' e' registrado nos lobbies de espera (PublicGameLobby/PrivateGameLobby/PrivateLocalGameLobby),
-- nunca no menu do multiplayer.
-- ---------------------------------------------------------------------------------------------------------
local function profileMember(xuid)
	local wanted = tostring(xuid or "")
	if wanted == "" or type(Engine.GetPlayersInLobby) ~= "function" then return nil end
	local ok, members = pcall(Engine.GetPlayersInLobby)
	if not ok or type(members) ~= "table" then return nil end
	for _, member in pairs(members) do
		if type(member) == "table" and tostring(member.xuid or "") == wanted then return member end
	end
	return nil
end

-- NOT RETAIL (2026-12-08): o painel do lobby e o popup de jogador stock perguntam
-- GetPlayerInfoByXuid pelo card do selecionado; offline ele responde um card vazio. Preenche
-- a partir da tabela de membros, que e' de onde a propria lista tira o rank e o nome.
local stockPlayerInfo = Engine.GetPlayerInfoByXuid
if type(stockPlayerInfo) == "function" then
	Engine.GetPlayerInfoByXuid = function(controller, xuid)
		local ok, info = pcall(stockPlayerInfo, controller, xuid)
		if not ok or type(info) ~= "table" then info = {} end
		local member = profileMember(xuid)
		if member ~= nil then
			if (member.clean_gamertag or member.gamertag) ~= nil then info.name = member.clean_gamertag or member.gamertag end
			if member.rank ~= nil then info.rank = tonumber(member.rank) or info.rank end
			if member.prestige ~= nil then info.prestige = tonumber(member.prestige) or info.prestige end
			local tag = string.gsub(tostring(member.clantag or ""), "[%z\1-\31]", "")
			if tag ~= "" then info.clanname = tag end
		end
		return info
	end
end

-- O card de quem esta' focado, na coluna da direita do menu da LOBBY LIST.
--   A lista e' a stock: CoD.LobbyPlayerLists.New (a mesma que o `lobbyPane` do lobby monta) com
--   as linhas do original. O card fica ao lado dela, na coluna do `overviewPane`.
--   O card segue o CoD.PlayerIdentity.New de ui/t6/playeridentity.lua: a mesma placa (preto a 0.6, o
--   gradiente menu_mp_cac_grad_stretch a 0.1 e a borda a 0.1), com o emblema do perfil (o widget
--   setupEmblem, que le players\t6r_emblem.dat), o calling card (EmblemBackgroundMaterial sobre o
--   cartao salvo), o icone do rank e o nivel da tabela do Barracks (Engine.GetPlayerStats).
IX.lobbyListMetrics = function(menu)
	-- Medidas no canvas do menu deste cliente: 864 x 648 (4:3), desenhado 1:1 no centro da tela.
	-- A coluna da esquerda e' o emblema quadrado, com o calling card embaixo e 1/4 da altura dele:
	-- a arte de fundo de emblema do jogo e' 256 x 64 (4:1), entao o bloco tem a mesma proporcao de
	-- um calling card da UI. A coluna da direita tem 0.53 da esquerda e e' dividida em dois blocos
	-- iguais, o do nivel em cima e um vazio embaixo. Os blocos se encostam, sem vao.
	local designW = tonumber(menu and menu.width) or (CoD.Menu and CoD.Menu.Width) or 864
	local designH = tonumber(menu and menu.height) or (CoD.Menu and CoD.Menu.Height) or 648
	local gap = math.max(8, math.floor(designH * 0.02))
	local top = ((CoD.Menu and CoD.Menu.TitleHeight) or 0) + gap
	-- A barra de prompts ocupa ~40 px da tela; CoD.ButtonPrompt.Height nao serve de medida aqui.
	local promptGap = 40
	-- O cabecalho e' o nome do focado e o rotulo do card, em duas linhas de fonte default.
	local heading = CoD.textSize.Default * 2 + 8
	-- A lista e' a stock, nas margens do menu; o card ocupa o que sobra a' direita: comeca no fim da
	-- lista (com o mesmo vao do menu) e termina na margem oposta do canvas, entao acompanha as duas
	-- pontas em vez de fracoes fixas da largura.
	local listLeft = math.floor(designW * 0.097)
	local listRight = math.floor(designW * 0.454)
	local cardGap = math.max(8, math.floor(designW * 0.02))
	local cardLeft = listRight + cardGap
	local cardRight = designW - listLeft
	local cardWidth = cardRight - cardLeft
	local rightRatio = 0.53
	local square = math.floor(cardWidth / (1 + rightRatio))
	local rightW = cardWidth - square
	local stripH = math.floor(square * 0.25)
	local leftH = square + stripH
	local levelH = math.floor(leftH / 2)
	-- O card so' encolhe se passar da area util, mantendo as proporcoes dos blocos.
	local room = designH - top - heading - promptGap
	if room > 0 and leftH > room then
		local scale = room / leftH
		square = math.floor(square * scale)
		rightW = math.floor(rightW * scale)
		stripH = math.floor(stripH * scale)
		leftH = square + stripH
		levelH = math.floor(leftH / 2)
	end
	local card = {
		leftW = square, rightW = rightW, gapX = 0, leftH = leftH,
		levelH = levelH,
		gapY = 0,
		stripH = stripH,
	}
	log(string.format("LOBBY LIST: card %dx%d em %d..%d (left %d, right %d, level %d, strip %d) lista %d..%d vao %d design %dx%d top %d",
		square + rightW, leftH, cardLeft, cardLeft + square + rightW, square, rightW, levelH, stripH,
		listLeft, listRight, cardGap, designW, designH, top))
	return {
		top = top, bottom = promptGap,
		listLeft = listLeft,
		listRight = listRight,
		cardLeft = cardLeft,
		heading = heading,
		card = card,
	}
end

-- O rotulo do card vem da string do jogo, sem o markup: MENU_PLAYERCARD_TITLE_CAPS monta o
-- cabecalho "<nome>'s" + o rotulo do card, com os slots/markup &&n que deixavam a fonte grande.
-- Sem o argumento do nome a primeira parte vira "'s"; o rotulo e' o que sobra, com o markup
-- removido. Assim o texto continua sendo o localizado (traduzivel), nao um texto fixo em ingles.
local PLAYERCARD_LABEL_FALLBACK = "PLAYERCARD" -- ultimo recurso, quando a extracao nao da' rotulo

IX.playercardLabel = function()
	local raw = nil
	if type(Engine.Localize) == "function" then
		local ok, text = pcall(Engine.Localize, "MENU_PLAYERCARD_TITLE_CAPS", "")
		if ok and text ~= nil then raw = tostring(text) end
	end
	-- O que o jogo manda (visto no log do build 232): "\x15's \nPLAYERCARD\x14". O markup sao'
	-- bytes de controle (< 0x20), nao os &&n: o \x15 abre o trecho de fonte grande e o \x14 fecha,
	-- e eram eles que deixavam o texto gigante. Todos saem antes de procurar o rotulo.
	local function printable(s)
		return (string.gsub(tostring(s), "%c", function(c)
			return string.format("<%02X>", string.byte(c))
		end))
	end
	local source = "localize"
	local label = ""
	if raw ~= nil and raw ~= "" and raw ~= "MENU_PLAYERCARD_TITLE_CAPS" then
		label = string.gsub(raw, "&&%d+", "")
		label = string.gsub(label, "%c", " ")
		label = string.gsub(label, "%s+", " ")
		-- Sem o argumento do nome a primeira parte do cabecalho vira "'s"; ela nao e' o rotulo.
		label = string.gsub(label, "^%s*'s%s*", "")
		label = string.gsub(label, "^%s+", "")
		label = string.gsub(label, "%s+$", "")
	end
	if label == "" or string.match(label, "^[%p%s]*$") ~= nil then
		-- String ausente, so' o markup, ou so' sobra de pontuacao: texto limpo em vez de sumir.
		label = PLAYERCARD_LABEL_FALLBACK
		source = (raw == nil or raw == "" or raw == "MENU_PLAYERCARD_TITLE_CAPS")
			and "fallback (no string)" or "fallback (no label in string)"
	end
	log("LOBBY LIST: playercard label=[" .. label .. "] source=" .. source ..
		" raw=[" .. printable(raw or "") .. "]")
	return label
end

-- O cabecalho do card: uma linha com o nome do focado e, embaixo, o rotulo localizado do jogo.
-- As duas usam a fonte default, com altura de uma linha cada.
IX.cardHeader = function(parent, x, y, width, name, alpha)
	local title = LUI.UIText.new()
	title:setLeftRight(true, false, x, x + width)
	title:setTopBottom(true, false, y, y + CoD.textSize.Default)
	title:setFont(CoD.fonts.Default)
	title:setAlignment(LUI.Alignment.Left)
	title:setText(tostring(name ~= nil and name or ""))
	title:setAlpha(alpha or 0.9)
	parent:addElement(title)
	local labelText = IX.playercardLabel()
	if labelText ~= nil then
		local label = LUI.UIText.new()
		label:setLeftRight(true, false, x, x + width)
		label:setTopBottom(true, false, y + CoD.textSize.Default + 2, y + CoD.textSize.Default * 2 + 2)
		label:setFont(CoD.fonts.Default)
		label:setAlignment(LUI.Alignment.Left)
		label:setText(labelText)
		label:setAlpha(0.3)
		parent:addElement(label)
	end
	return title
end

IX.profileText = function(parent, x, y, width, value, alpha)
	local text = LUI.UIText.new()
	text:setLeftRight(true, false, x, x + width)
	text:setTopBottom(true, false, y, y + CoD.textSize.Default)
	text:setFont(CoD.fonts.Default)
	text:setAlignment(LUI.Alignment.Left)
	text:setText(value ~= nil and tostring(value) or "")
	text:setAlpha(alpha or 0.7)
	parent:addElement(text)
	return text
end

-- O log do icone e' curto: o card e' redesenhado a cada foco.
-- NOT RETAIL: o chunk embutido tem limite de 200 locais do Lua, entao os auxiliares novos ficam em IX
-- e nao como `local function` do arquivo.
IX.rankIconLogs = 0
IX.rankIconLog = function(text)
	IX.rankIconLogs = (IX.rankIconLogs or 0) + 1
	if IX.rankIconLogs <= 6 then log(text) end
end
IX.profileRankIcon = function(parent, x, y, size, level, prestige)
	if level == nil or level < 1 or CoD.rankIconTable == nil or type(UIExpression.TableLookup) ~= "function" then
		IX.rankIconLog("IDENTITY: rank icon sem nivel ou tabela (level=" .. tostring(level) .. ")")
		return
	end
	local ok, value = pcall(UIExpression.TableLookup, nil, CoD.rankIconTable, 0, level - 1, (prestige or 0) + 1)
	if not ok or type(value) ~= "string" or value == "" then
		IX.rankIconLog("IDENTITY: rank icon sem nome (level=" .. tostring(level) .. ", prestige=" ..
			tostring(prestige) .. ")")
		return
	end
	local material = materialOrNil(value)
	if material == nil then
		IX.rankIconLog("IDENTITY: rank icon " .. tostring(value) .. " nao registrou")
		return
	end
	local icon = LUI.UIImage.new()
	icon:setLeftRight(true, false, x, x + size)
	icon:setTopBottom(true, false, y, y + size)
	icon:setImage(material)
	parent:addElement(icon)
end

-- O nivel do perfil local: a tabela do Barracks (Engine.GetPlayerStats), onde RANK e' a linha
-- 0-based do rank e o nivel mostrado e' RANK + 1 (o log dizia rank=22 e o card mostrava 1, porque
-- T6Index.Progress responde pela escada do perfil ganho, que esta' zerada).
IX.profileLocalLevel = function()
	if type(Engine.GetPlayerStats) ~= "function" then return nil end
	local ok, stats = pcall(Engine.GetPlayerStats, 0)
	local list = ok and stats and stats.PlayerStatsList or nil
	if list == nil then return nil end
	local function value(key)
		local slot = list[key]
		if slot == nil or slot.StatValue == nil then return nil end
		local read, number = pcall(slot.StatValue.get, slot.StatValue)
		return read and tonumber(number) or nil
	end
	local rank = value("RANK")
	if rank == nil then return nil end
	return rank + 1, value("PLEVEL") or 0
end

IX.profileLevel = function(member, isLocal)
	local level = tonumber(member and member.rank)
	local prestige = tonumber(member and member.prestige) or 0
	if isLocal then
		local ok, localLevel, localPrestige = pcall(IX.profileLocalLevel)
		if ok and localLevel ~= nil then
			level = tonumber(localLevel) or level
			prestige = tonumber(localPrestige) or prestige
		elseif T6Index ~= nil and type(T6Index.Progress) == "function" then
			-- NOT RETAIL (2026-12-14): as vezes GetPlayerStats nao responde e o card ficava sem nivel
			-- e sem o icone do rank. A escada do perfil gained tem o mesmo numero.
			local got, progress, progressPrestige = pcall(T6Index.Progress)
			if got and tonumber(progress) ~= nil then
				level = tonumber(progress)
				prestige = tonumber(progressPrestige) or prestige
			end
		end
	end
	return level, prestige
end

-- Os numeros da carreira do perfil local: a mesma tabela do Barracks (Engine.GetPlayerStats). De
-- outro jogador o UNC nao manda esses numeros, entao o card dele mostra so' o playercard.
IX.profileCareer = function()
	if type(Engine.GetPlayerStats) ~= "function" then return nil end
	local ok, stats = pcall(Engine.GetPlayerStats, 0)
	local list = ok and stats and stats.PlayerStatsList or nil
	if list == nil then return nil end
	local function value(key)
		local slot = list[key]
		if slot == nil or slot.StatValue == nil then return nil end
		local read, number = pcall(slot.StatValue.get, slot.StatValue)
		return read and tonumber(number) or nil
	end
	return {
		kills = value("KILLS"), deaths = value("DEATHS"), wins = value("WINS"),
		losses = value("LOSSES"), score = value("SCORE"), timePlayed = value("TIME_PLAYED_TOTAL"),
	}
end

IX.profileNumber = function(value)
	if value == nil then return nil end
	return tostring(math.floor(value + 0.5))
end

IX.profileRatio = function(top, bottom)
	if top == nil or bottom == nil then return nil end
	return string.format("%.2f", top / math.max(1, bottom))
end

-- Os quatro blocos do card, como no playercard do original, cada um com a placa preta a 0.6, o
-- gradiente a 0.1 e a borda a 0.1 do CoD.PlayerIdentity.New.
IX.cardBlock = function(parent, x0, y0, x1, y1)
	local block = LUI.UIElement.new()
	block:setLeftRight(true, false, x0, x1)
	block:setTopBottom(true, false, y0, y1)
	local w, h = x1 - x0, y1 - y0
	local back = LUI.UIImage.new()
	back:setLeftRight(true, true, 0, 0)
	back:setTopBottom(true, true, 0, 0)
	back:setRGB(0, 0, 0)
	back:setAlpha(0.6)
	block:addElement(back)
	local gradient = materialOrNil("menu_mp_cac_grad_stretch")
	if gradient ~= nil then
		local sheen = LUI.UIImage.new()
		sheen:setLeftRight(true, true, 2, -2)
		sheen:setTopBottom(true, true, 2, -2)
		sheen:setImage(gradient)
		sheen:setAlpha(0.1)
		block:addElement(sheen)
	end
	-- A borda do CoD.Border.new(1, 1, 1, 1, 1, 0.1), desenhada em quatro linhas para nao depender
	-- do CoD.Border deste cliente.
	local function edge(l, t, r, b)
		local line = LUI.UIImage.new()
		line:setLeftRight(true, false, l, r)
		line:setTopBottom(true, false, t, b)
		line:setRGB(1, 1, 1)
		line:setAlpha(0.1)
		block:addElement(line)
	end
	edge(0, 0, w, 1)
	edge(0, h - 1, w, h)
	edge(0, 0, 1, h)
	edge(w - 1, 0, w, h)
	parent:addElement(block)
	return block
end


-- UNC example: player-cards/calling-card.lua

-- O bloco do nivel: o icone do rank e, embaixo, o nivel atual (e o prestigio, quando ha').
IX.cardLevel = function(parent, x, y, w, h, level, prestige)
	local block = IX.cardBlock(parent, x, y, x + w, y + h)
	local iconSize = math.floor(math.min(h * 0.44, w * 0.62))
	local textLines = (prestige ~= nil and prestige > 0) and 2 or 1
	local textH = textLines * (CoD.textSize.Default + 2)
	local iconY = math.max(4, math.floor((h - iconSize - textH) / 2))
	IX.profileRankIcon(block, math.floor((w - iconSize) / 2), iconY, iconSize, level, prestige)
	local ty = iconY + iconSize + 2
	if level ~= nil then
		local text = LUI.UIText.new()
		text:setLeftRight(true, true, 2, -2)
		text:setTopBottom(true, false, ty, ty + CoD.textSize.Default)
		text:setFont(CoD.fonts.Default)
		text:setAlignment(LUI.Alignment.Center)
		text:setText(Engine.Localize("MPUI_LEVEL_N", level))
		text:setAlpha(0.85)
		block:addElement(text)
		ty = ty + CoD.textSize.Default + 2
	end
	if prestige ~= nil and prestige > 0 then
		local text = LUI.UIText.new()
		text:setLeftRight(true, true, 2, -2)
		text:setTopBottom(true, false, ty, ty + CoD.textSize.Default)
		text:setFont(CoD.fonts.Default)
		text:setAlignment(LUI.Alignment.Center)
		text:setText(Engine.Localize("MPUI_PRESTIGE_N", prestige))
		text:setAlpha(0.7)
		block:addElement(text)
	end
	return block
end

-- A carreira de quem esta' no card: so' o perfil local tem os numeros aqui (Engine.GetPlayerStats,
-- a mesma tabela do Barracks e do CRCareer). De outro jogador nao ha' de onde puxar.
IX.careerRows = function()
	local career = IX.profileCareer()
	if career == nil then return nil end
	-- O tempo jogado sai como o CRCareer mostra: UIExpression.SecondsAsTime sobre os segundos.
	local played = nil
	if career.timePlayed ~= nil and type(UIExpression.SecondsAsTime) == "function" then
		local ok, text = pcall(UIExpression.SecondsAsTime, nil, career.timePlayed)
		if ok and text ~= nil then played = tostring(text) end
	end
	local rows = {
		{Engine.Localize("MENU_KILLS"), IX.profileNumber(career.kills)},
		{Engine.Localize("MENU_KDRATIO_ABBR"), IX.profileRatio(career.kills, career.deaths)},
		{Engine.Localize("MENU_WINS"), IX.profileNumber(career.wins)},
		{Engine.Localize("MENU_WLRATIO"), IX.profileRatio(career.wins, career.losses)},
		{Engine.Localize("MENU_LB_SCORE"), IX.profileNumber(career.score)},
		{Engine.Localize("MENU_PLAYED_COLON"), played},
	}
	local list = {}
	for _, row in ipairs(rows) do
		if row[2] ~= nil then list[#list + 1] = row end
	end
	return list
end

-- O CAREER de um jogador e' o CRCareer do Combat Record, como o build 213 abria: a tela inteira do
-- jogo, com o nivel, o prestigio e os numeros do perfil local. Quando o CRCareer nao esta' neste
-- build ou nao abre, o popup UNCCareer responde no lugar dele, com os mesmos numeros: o C nunca fica
-- sem fazer nada. De outro jogador o UNC nao manda a carreira, entao o popup so' diz que nao foi
-- possivel puxar as estatisticas. O log diz qual dos caminhos respondeu.
IX.openCareerPopup = function(menu, controller, data)
	if menu == nil or type(menu.openPopup) ~= "function" then return false end
	local ok, popup = pcall(function() return menu:openPopup("UNCCareer", controller, data) end)
	if not ok then log("CAREER: the UNCCareer popup failed (" .. tostring(popup) .. ")") end
	return ok and popup ~= nil
end

-- NOT RETAIL (2026-12-08): o CRCareer tem dois submenus que o stock abre FECHANDO a carreira
-- (CODTv no profile shot, EmblemBackgroundSelector no SHOWCASE). Ao sair deles, CoD.Menu.goBack cai em
-- returnToPreviousMenu, que RECRIA o menu anterior pelo LUI.createMenu.CRCareer. Essa recriacao passava
-- por fora de tudo o que a carreira ganhou neste cliente: o previousMenuName nil (sem ele o goBack
-- recria outro CRCareer no meio do fechamento), o back que devolve a LOBBY LIST e o aviso do profile
-- shot. Era isso que deixava a interface quebrada/preta depois do CODTv e do seletor de calling card.
-- A montagem agora e' uma funcao so', chamada no openMenu daqui E no createMenu (o caminho da
-- recriacao), entao qualquer CRCareer volta com a mesma pilha e o mesmo back.
IX.careerControllerOf = function(value, fallback)
	if type(value) == "number" then return value end
	if type(value) == "table" and type(value.controller) == "number" then return value.controller end
	return fallback
end

-- A LOBBY LIST volta a aparecer quando o Career fecha de verdade, sem redesenhar o card junto.
IX.restoreCareerLobbyList = function()
	local hidden = IX.lobbyListHidden
	IX.lobbyListHidden = nil
	if hidden == nil then return end
	-- O input e o goBack da lista voltam ao normal antes de ela reaparecer.
	if IX.lobbyListHiddenGoBackSaved then
		hidden.goBack = IX.lobbyListHiddenGoBack
		IX.lobbyListHiddenGoBack = nil
		IX.lobbyListHiddenGoBackSaved = nil
	end
	hidden.m_inputDisabled = nil
	IX.lobbyListQuiet = true
	pcall(function() hidden:setAlpha(1) end)
	-- O gain_focus no menu NAO volta: ele reabria o ONLINE lobby por um fluxo stock e cada saida do
	-- Career criava outro MainLobby por cima ([MainLobby@2,MainLobby@2] no log). O foco quem devolve
	-- e' a recriacao do menu anterior.
	IX.lobbyListQuiet = nil
	log("CAREER: the LOBBY LIST is back")
end

-- NOT RETAIL (2026-12-14): o CRCareer nao desenha fundo proprio. O openMenu deixa o menu atual
-- atras e o fechamento do Career nao o remove, entao abrir e fechar o Career varias vezes empilhava
-- MainMenu/MainLobby/listas atras dele: a coluna de botoes e as linhas do SERVER BROWSER apareciam
-- por cima dos paineis do Career (a captura com dois titulos, CAREER sobre PLAYER). Enquanto o Career
-- esta' aberto os menus irmaos dele ficam com alpha 0; o alpha de cada um volta no fechamento.
IX.careerHiddenMenus = nil
-- As telas que ficam na frente do Career. O seletor de calling card ABRE FECHANDO o CRCareer, entao
-- esconder/restaurar tem que olhar a pilha inteira: enquanto uma delas estiver na arvore, as outras
-- telas (MainLobby inclusive) ficam escondidas e sem input.
IX.CAREER_SCREENS = {CRCareer = true, EmblemBackgroundSelector = true, CODTv = true, UNCStatSummary = true}

IX.showMenusBehindCareer = function()
	local hidden = IX.careerHiddenMenus
	IX.careerHiddenMenus = nil
	if hidden == nil then return end
	for i = 1, #hidden do
		local item = hidden[i]
		pcall(function()
			if item.element:getParent() ~= nil then
				item.element:setAlpha(item.alpha or 1)
				item.element.m_inputDisabled = item.input
			end
		end)
	end
	log("CAREER: " .. tostring(#hidden) .. " menu(s) de volta atras do Career")
end

-- `carrier` e' qualquer tela do Career (o CRCareer, o seletor ou o CODTv). O alpha 0 sozinho nao
-- bastava: o MainLobby escondido continuava recebendo input e se fechava sozinho por tras do
-- seletor (o log mostrava `close MainLobby` e o MainMenu abrindo por cima). Por isso o
-- m_inputDisabled entra junto, como na LOBBY LIST escondida.
IX.hideMenusBehindCareer = function(carrier)
	if carrier == nil then return end
	IX.showMenusBehindCareer()
	local parent = nil
	pcall(function() parent = carrier:getParent() end)
	if parent == nil or type(parent.getFirstChild) ~= "function" then
		log("CAREER: sem o pai do menu; nada escondido atras")
		return
	end
	IX.careerRoot = parent
	-- NOT RETAIL (2026-12-14): esconder nao bastava para o teclado. Ver o portao do input abaixo.
	if type(IX.installCareerInputGate) == "function" then IX.installCareerInputGate(parent) end
	local hidden, names = {}, {}
	local child = parent:getFirstChild()
	while child ~= nil do
		local name = child.menuName
		local isScreen = name ~= nil and IX.CAREER_SCREENS[name] == true
		-- O fundo do jogo (lui_bkg/globo, BlackMenu) fica: o Career so' tira as telas de menu.
		if not isScreen and name ~= nil and name ~= "main" and name ~= "BlackMenu" then
			-- -1 = o elemento nao tem getAlpha (o log mostrou um erro desse metodo): conta como visivel.
			local alpha = -1
			if type(child.getAlpha) == "function" then
				local ok, value = pcall(function() return child:getAlpha() end)
				if ok and type(value) == "number" then alpha = value end
			end
			-- Um menu ja' invisivel (a LOBBY LIST escondida pelo openCareerFromList) fica de fora: o
			-- alpha dela volta pelo IX.restoreCareerLobbyList, nao por esta lista.
			if alpha ~= 0 then
				hidden[#hidden + 1] = {element = child, alpha = (alpha > 0) and alpha or 1,
					input = child.m_inputDisabled}
				names[#names + 1] = tostring(name)
				pcall(function() child:setAlpha(0) end)
				pcall(function() child.m_inputDisabled = true end)
			end
		end
		child = child:getNextSibling()
	end
	IX.careerHiddenMenus = hidden
	log("CAREER: " .. tostring(#hidden) .. " menu(s) escondidos atras do Career: " ..
		table.concat(names, ","))
end

-- Olha a pilha: se alguma tela do Career ainda esta' aberta, esconde o resto; se nenhuma esta',
-- devolve todas as telas. Usado no abrir e no fechar de cada uma delas.
IX.refreshCareerBackdrop = function(root)
	IX.showMenusBehindCareer()
	if root == nil or type(root.getFirstChild) ~= "function" then return nil end
	local carrier = nil
	local child = root:getFirstChild()
	while child ~= nil do
		local name = child.menuName
		if name ~= nil and IX.CAREER_SCREENS[name] then
			local alive = false
			pcall(function() alive = child:getParent() ~= nil end)
			if alive then carrier = child; break end
		end
		child = child:getNextSibling()
	end
	if carrier ~= nil then
		IX.hideMenusBehindCareer(carrier)
	else
		-- Nenhuma tela do Career na pilha: a sessao acaba e o proximo seletor aberto pelo
		-- BARRACKS nao esconde mais as telas de tras.
		IX.careerRoot = nil
		IX.careerSession = false
	end
	return carrier
end

-- NOT RETAIL (2026-12-14): o input chega ao processEvent do root, que repassa o MESMO
-- `gamepad_button` para todas as telas presas nele. Esconder as telas de tras (alpha 0 +
-- m_inputDisabled) nao bastava: com o Career aberto o Enter caiu no SERVER BROWSER do MainLobby
-- escondido e o cliente entrou numa sala (`[index] asking ... to join QY7TY9`,
-- `openPopup UNCConnecting from MainLobby`). Enquanto uma tela do Career esta' aberta, o
-- gamepad_button vai so' para a tela da frente do Career; o menu de tras nao recebe nada.
IX.careerInputGateRoots = {}

-- NOT RETAIL (2026-12-14): a tela da frente e' a ULTIMA tela do Career na pilha -- o CRCareer, o
-- seletor ou o CODTv -- e tambem um popup aberto DEPOIS dela (o UNCConnecting, um aviso, o card de
-- jogador): todos sao filhos do root e ficam depois no encadeamento. O que esta' escondido atras do
-- Career (IX.careerHiddenMenus) nunca e' escolhido.
IX.frontCareerScreen = function(root)
	if root == nil or type(root.getFirstChild) ~= "function" then return nil end
	local hidden = {}
	local list = IX.careerHiddenMenus
	if type(list) == "table" then
		for i = 1, #list do hidden[list[i].element] = true end
	end
	local found = nil
	local child = root:getFirstChild()
	while child ~= nil do
		local name = child.menuName
		if name ~= nil and tostring(name) ~= "main" and tostring(name) ~= "BlackMenu" and
			not hidden[child] then
			local alive = false
			pcall(function() alive = child:getParent() ~= nil end)
			if alive then found = child end
		end
		child = child:getNextSibling()
	end
	return found
end

-- O que o portao leva so' para a tela da frente: o botao do controle e os cliques do mouse. O
-- `mousemove` fica com o root stock, que move o cursor e alimenta o hover das telas do Career.
IX.careerGateEvents = {gamepad_button = true, mousedown = true, mouseup = true}

IX.installCareerInputGate = function(root)
	if root == nil or type(root.processEvent) ~= "function" then return end
	local roots = IX.careerInputGateRoots
	for i = 1, #roots do
		if roots[i] == root then return end
	end
	local stockProcessEvent = root.processEvent
	local ok = pcall(function()
		root.processEvent = function(self, event)
			if type(event) == "table" and IX.careerSession == true and IX.careerGateEvents[event.name] then
				local screen = IX.frontCareerScreen(self)
				if screen ~= nil then
					if (IX.careerInputBlocked or 0) < 5 then
						IX.careerInputBlocked = (IX.careerInputBlocked or 0) + 1
						log("CAREER: o " .. tostring(event.name) .. " vai so' para a tela da frente (" ..
							tostring(screen.menuName) .. "); o menu de tras nao recebe")
					end
					-- O root stock manda o clique ao elemento sob o cursor como leftmousedown /
					-- leftmouseup. Aqui a tela da frente recebe o evento e o derivado, e o menu de tras
					-- nao recebe nenhum dos dois.
					if event.name == "mousedown" or event.name == "mouseup" then
						local derived = {}
						for k, v in pairs(event) do derived[k] = v end
						derived.name = (event.name == "mousedown") and "leftmousedown" or "leftmouseup"
						pcall(function() screen:processEvent(derived) end)
					end
					return screen:processEvent(event)
				end
			end
			return stockProcessEvent(self, event)
		end
	end)
	if ok then roots[#roots + 1] = root end
end

IX.installCareerMenu = function(opened, controller)
	if opened == nil or opened.uncCareerInstalled then return opened end
	opened.uncCareerInstalled = true
	IX.careerMenu = opened
	IX.installCareer()
	-- A montagem roda dentro do createMenu, antes de o menu ser preso na arvore: o pai ainda e' nil
	-- ("sem o pai do menu" no log). O timer de um tiro espera o Career aparecer e so' entao esconde
	-- as telas de tras; cobre tambem o Career recriado pelo seletor do SHOWCASE.
	local hideTimer = LUI.UITimer.new(80, "unc_career_hide_behind", false, opened)
	opened:registerEventHandler("unc_career_hide_behind", function(m)
		pcall(function() hideTimer:close() end)
		IX.hideMenusBehindCareer(m)
		return true
	end)
	opened:addElement(hideTimer)
	-- O back do CRCareer e' do stock: CoD.CRCareer.GoBack roda fileshareAbortSummary,
	-- resetThumbnailViewer e uploadprofile e depois chama CoD.Menu.goBack, que cai em
	-- returnToPreviousMenu (ui/T6/CoDMenu.lua:656). Com previousMenuName setado -- e o openMenu
	-- seta -- essa funcao RECRIA o menu anterior. Sem previousMenuName o goBack nao recria nada e a
	-- saida e' nossa.
	log("CAREER: mount previousMenuName=" .. tostring(opened.previousMenuName))
	opened.previousMenuName = nil
	opened.previousUserData = nil
	local stockGoBack = opened.goBack
	local closing = false
	local function careerBack(m, e)
		if closing then
			log("CAREER: back ignored, the career is already closing")
			return true
		end
		closing = true
		IX.careerMenu = nil
		local target = (type(m) == "table" and m) or opened
		local c = IX.careerControllerOf(e, controller or 0)
		-- Um menu ja' fechando tem o pai nil. Fechar duas vezes (o nosso handler e o do stock, ou
		-- o back apertado de novo durante a animacao) e' o que travava a saida.
		local stillOpen = true
		pcall(function() stillOpen = target:getParent() ~= nil end)
		log("CAREER: back (stillOpen=" .. tostring(stillOpen) .. ", controller=" .. tostring(c) ..
			", stockGoBack=" .. tostring(type(stockGoBack) == "function") .. ")")
		if stillOpen and type(stockGoBack) == "function" then
			local ok, err = pcall(stockGoBack, target, c)
			if not ok then log("CAREER: the stock back failed (" .. tostring(err) .. ")") end
			pcall(function() stillOpen = target:getParent() ~= nil end)
		end
		if stillOpen and type(target.close) == "function" then
			pcall(function() target.close(target) end)
		end
		IX.restoreCareerLobbyList()
		IX.refreshCareerBackdrop(IX.careerRoot)
		log("CAREER: the Combat Record career is closed")
		return true
	end
	opened.goBack = careerBack
	opened:registerEventHandler("button_prompt_back", function(m, e) return careerBack(m, e) end)
	log("CAREER: the Combat Record career is mounted")
	return opened
end

-- NOT RETAIL (2026-12-07): o shot escolhido no CODTv, desenhado no botao do profile shot do Career.
-- O nome vem de players\t6r_profile_shot.txt (Engine.GetLocalProfileShotName) e a imagem do mesmo
-- material do CODTv; sem shot escolhido, ou com o BMP ilegivel, o botao fica no default do stock.
IX.showLocalProfileShot = function(container)
	local button = container and container.profileShotButton
	if button == nil or button.profileShotImageContainer == nil then return end
	local name = nil
	if Engine.GetLocalProfileShotName ~= nil then name = Engine.GetLocalProfileShotName() end
	if name == nil or name == "" then return end
	local material = nil
	if Engine.GetLocalScreenshotMaterial ~= nil then material = Engine.GetLocalScreenshotMaterial(name) end
	if material == nil or material == 0 then
		log("CAREER: profile shot " .. tostring(name) .. " sem material (BMP nao lido)")
		return
	end
	local image = CoD.CRCommon.GetStretchedImage()
	image:setImage(material)
	button.profileShotImageContainer:addElement(image)
	button.profileShotImage = image
	button.defaultProfileShot = false
	button.fileName = name
	if button.profileShotTextElem ~= nil then button.profileShotTextElem:setText(name) end
	log("CAREER: profile shot local " .. tostring(name))
end

-- O gancho do slot do SHOWCASE: o ganho de foco do stock e depois o select prompt no slot cheio.
IX.careerShowcaseGainFocus = function(button, event)
	local career = CoD.CRCareer
	if type(career) == "table" and type(career.BackgroundButtonGainFocus) == "function" then
		local ok, err = pcall(career.BackgroundButtonGainFocus, button, event)
		if not ok then log("CAREER: BackgroundButtonGainFocus failed (" .. tostring(err) .. ")") end
	end
	if button == nil or CoD.CRCommon == nil or CoD.CRCommon.OtherPlayerCRMode then return end
	if button.defaultBackground then return end
	pcall(function()
		button:dispatchEventToParent({name = "add_select_button_prompt",
			buttonPromptText = Engine.Localize("MENU_PERSONALIZE_SHOWCASE_SHOT")})
		button:setActionEventName("showcase_button_action")
	end)
end

IX.installCareer = function()
	local career = CoD.CRCareer
	-- NOT RETAIL (2026-12-14): o stock so' desenha o SHOWCASE quando CoD.CRCommon.CurrentXuid tem
	-- valor (`if CurrentXuid and CurrentXuid ~= "" and CurrentXuid ~= "0"` em SetupShowcase). Neste
	-- cliente UIExpression.GetXUID responde nil, entao os tres slots saiam com "Slot 1/2/3" e nada
	-- desenhado. O id nao depende do xuid (o store e' local, players\t6r_cr_bg.dat), entao a montagem
	-- recebe um id de reserva durante o SetupShowcase e o valor antigo volta no fim.
	if type(career) == "table" and type(career.SetupShowcase) == "function" and
		not career.uncShowcaseWrapped then
		career.uncShowcaseWrapped = true
		local stockSetupShowcase = career.SetupShowcase
		career.SetupShowcase = function(container, controller, top)
			local common = CoD.CRCommon
			local saved, placeholder = nil, false
			if common ~= nil then
				local xuid = tostring(common.CurrentXuid or "")
				if xuid == "" or xuid == "0" then
					saved = common.CurrentXuid
					common.CurrentXuid = "local"
					placeholder = true
				end
			end
			local ok, err = pcall(stockSetupShowcase, container, controller, top)
			if common ~= nil and saved ~= nil then common.CurrentXuid = saved end
			if not ok then log("CAREER: SetupShowcase failed (" .. tostring(err) .. ")") end
			local buttons = (type(container) == "table") and container.showcaseButtons or nil
			if type(buttons) == "table" and #buttons > 0 then
				local parts = {}
				for i = 1, #buttons do
					local button = buttons[i]
					parts[#parts + 1] = tostring(button.bgIndex) .. "=" ..
						tostring(button.backgroundId or "nil") ..
						(button.defaultBackground and "(vazio)" or "")
					-- NOT RETAIL (2026-12-14): o stock so' deixa o Enter funcionar no slot VAZIO
					-- (BackgroundButtonGainFocus so' chama setActionEventName quando defaultBackground).
					-- Num slot com cartao so' o S (clear) respondia e o Enter nao abria o seletor. O gancho
					-- devolve o Enter ao slot cheio: o select prompt e' o mesmo do slot vazio e o S
					-- continua limpando o slot.
					pcall(function()
						button:registerEventHandler("gain_focus", function(b, e)
							IX.careerShowcaseGainFocus(b, e)
							return true
						end)
					end)
				end
				log("CAREER: showcase slots " .. table.concat(parts, " ") ..
					(placeholder and " (CurrentXuid de reserva)" or ""))
			end
			return ok
		end
	end
	-- O cartao escolhido no seletor cai no slot por CoD.CRCareer.SetBackgroundID (so' no caminho
	-- CRMode, que o ShowcaseButtonAction liga). A linha do log diz de qual slot se trata.
	if type(career) == "table" and type(career.SetBackgroundID) == "function" and
		not career.uncSetBackgroundWrapped then
		career.uncSetBackgroundWrapped = true
		local stockSetBackgroundID = career.SetBackgroundID
		career.SetBackgroundID = function(controller, id, index)
			log("CAREER: SetBackgroundID id=" .. tostring(id) .. " slot=" .. tostring(index))
			local ok, err = pcall(stockSetBackgroundID, controller, id, index)
			if not ok then log("CAREER: SetBackgroundID failed (" .. tostring(err) .. ")") end
			return ok
		end
	end
	if type(career) == "table" and not career.uncProfileShotWrapped and
		type(career.ProfileShotButtonActionDefault) == "function" then
		career.uncProfileShotWrapped = true
		local stockProfileShot = career.ProfileShotButtonActionDefault
		career.ProfileShotButtonActionDefault = function(menu, event)
			log("CAREER: profile shot -> CODTv combatrecord")
			return stockProfileShot(menu, event)
		end
	end
	-- NOT RETAIL (2026-12-07): o profile shot do Career com o screenshot local. O stock
	-- (crcareer.dec.lua:288-303) desenha o shot do fileshare com image:setupImageViewer, que nesta
	-- build e' trap dura. O corpo stock fica com o default e o shot escolhido no CODTv entra por cima,
	-- com o material que o engine monta do BMP (Engine.GetLocalScreenshotMaterial).
	if type(career) == "table" and not career.uncProfileShotButtonWrapped and
		type(career.SetupProfileShotButton) == "function" then
		career.uncProfileShotButtonWrapped = true
		local stockSetupProfileShot = career.SetupProfileShotButton
		career.SetupProfileShotButton = function(container, controller, left, top)
			stockSetupProfileShot(container, controller, left, top)
			local okShot, errShot = pcall(IX.showLocalProfileShot, container)
			if not okShot then log("CAREER: profile shot local: " .. tostring(errShot)) end
		end
	end
	-- returnToPreviousMenu recria o CRCareer por aqui depois do CODTv e do seletor; a montagem entra
	-- no proprio createMenu para a carreira recriada nao voltar crua.
	-- O require do CRCareer pode rodar de novo (um reload da zona de UI troca a funcao stock). A
	-- comparacao e' com a funcao embrulhada, nao com um sinalizador: com o sinalizador a carreira
	-- recriada voltava sem a montagem e o goBack dela abria outro menu anterior por cima.
	if LUI.createMenu ~= nil and LUI.createMenu.CRCareer ~= nil and
		LUI.createMenu.CRCareer ~= IX.careerWrappedCreate then
		local createCareer = LUI.createMenu.CRCareer
		local function uncCareerCreate(controller, ...)
			local opened = createCareer(controller, ...)
			local c = controller or 0
			if opened ~= nil and CoD.CRCommon ~= nil then
				if CoD.CRCommon.CurrentXuid == nil or tostring(CoD.CRCommon.CurrentXuid) == "" then
					CoD.CRCommon.CurrentXuid = tostring(IX.profileXuidOf(c) or "")
				end
				CoD.CRCommon.OtherPlayerCRMode = false
				CoD.CRCommon.CRMode = false
			end
			return IX.installCareerMenu(opened, c)
		end
		IX.careerWrappedCreate = uncCareerCreate
		LUI.createMenu.CRCareer = uncCareerCreate
		log("CAREER: createMenu.CRCareer wrapped (recriacao do CODTv/seletor cai na montagem)")
	end
end

IX.openCareer = function(menu, controller, xuid)
	local c = controller or 0
	local wanted = xuid ~= nil and tostring(xuid) or nil
	local member = wanted ~= nil and profileMember(wanted) or nil
	local localXuid = IX.profileXuidOf(c)
	local isLocal = wanted == nil or member == nil or tonumber(member.isLocal) == 1 or
		tostring(member.xuid or "") == tostring(localXuid or "")
	local name = member ~= nil and (member.clean_gamertag or member.gamertag) or nil
	if not isLocal then
		log("CAREER: " .. tostring(name or wanted) .. " is not the local profile; the UNCCareer popup opens")
		local level, prestige = IX.profileLevel(member, false)
		return IX.openCareerPopup(menu, c, {name = name, isLocal = false, level = level, prestige = prestige})
	end
	-- A queda do perfil local: o popup UNCCareer com os numeros do Barracks, no lugar do CRCareer.
	local function fallback(reason)
		log("CAREER: " .. reason .. "; the UNCCareer popup opens instead")
		local level, prestige = IX.profileLevel(member, true)
		return IX.openCareerPopup(menu, c, {name = name, isLocal = true, level = level, prestige = prestige})
	end
	-- A carreira aberta guarda o menu: se ele ja' foi fechado (pelo Back ou por outro caminho), a
	-- proxima chamada abre de novo em vez de ficar presa no em aberto.
	if IX.careerMenu ~= nil then
		local stillOpen = false
		pcall(function() stillOpen = IX.careerMenu:getParent() ~= nil end)
		if stillOpen then
			log("CAREER: the Combat Record career is already open")
			return true
		end
		IX.careerMenu = nil
	end
	-- NOT RETAIL (2026-12-16): no Zombies o CAREER e' a tela stock STAT SUMMARY
	-- (ui/t6/lobbypanes.lua: populateOverviewPaneElements_Zombies e populateStatsPaneElements_Zombies),
	-- com o card do jogador, os 12 icones de estatisticas e o mapa favorito. O CRCareer do MP nao
	-- existe no ZM; esta tela usa os mesmos dados e assets do lobby stock.
	local opener = menu
	if opener == nil or type(opener.openMenu) ~= "function" then opener = IX.lobbyListMenu end
	if opener == nil or type(opener.openMenu) ~= "function" then opener = IX.onlineLobby end
	-- NOT RETAIL (2026-12-16, CAREERMP): o STAT SUMMARY e' so' do Zombies. No MP o CAREER volta a ser o
	-- Combat Record (CRCareer), com as estatisticas do MP; 32179d7a tinha trocado os dois modos.
	if not CoD.isZombie then
		pcall(require, "T6.Menus.CombatRecord")
		pcall(require, "T6.Menus.CRCareer")
		IX.installCareer()
		log(string.format("CAREER: CRCareer=%s CRCommon=%s CombatRecord=%s",
			tostring(LUI.createMenu.CRCareer ~= nil), tostring(CoD.CRCommon ~= nil),
			tostring(LUI.createMenu.CombatRecord ~= nil)))
		if LUI.createMenu.CRCareer == nil or CoD.CRCommon == nil then
			return fallback("the Combat Record career is not in this build")
		end
		if opener == nil or type(opener.openMenu) ~= "function" then
			return fallback("no open menu can open the Combat Record career")
		end
		local ok, opened = pcall(function()
			CoD.CRCommon.CurrentXuid = tostring(localXuid or "")
			CoD.CRCommon.OtherPlayerCRMode = false
			CoD.CRCommon.CRMode = false
			return opener:openMenu("CRCareer", c)
		end)
		if not ok or opened == nil then
			return fallback("the Combat Record career did not open (" .. tostring(opened) .. ")")
		end
		IX.careerOpener = opener
		IX.careerController = c
		IX.installCareerMenu(opened, c)
		IX.hideMenusBehindCareer(opened)
		log("CAREER: the Combat Record career opened")
		return true
	end
	if opener == nil or type(opener.openMenu) ~= "function" then
		return fallback("no open menu can open the Stat Summary")
	end
	if LUI.createMenu.UNCStatSummary == nil then
		return fallback("the Stat Summary screen is not loaded")
	end
	IX.statSummaryData = {xuid = localXuid, name = name}
	local ok, opened = pcall(function() return opener:openMenu("UNCStatSummary", c, IX.statSummaryData) end)
	if not ok or opened == nil then
		return fallback("the Stat Summary did not open (" .. tostring(opened) .. ")")
	end
	IX.careerOpener = opener
	IX.careerController = c
	IX.installCareerMenu(opened, c)
	IX.hideMenusBehindCareer(opened)
	log("CAREER: the Stat Summary opened")
	return true
end

-- O CAREER de um xuid da LOBBY LIST: esconde a lista (o CRCareer e' tela cheia) enquanto ele
-- esta' aberto. O mesmo caminho serve para o C, para o clique na linha e para o Enter/A nela.
-- A lista escondida continua na MESMA pilha do CRCareer (log do build 234: UIRootFull[UNCLobbyList@2,
-- CRCareer@2]) e o primeiro ESC chegava nela: ela se fechava e reabria o PublicGameLobby atras, e
-- so' o segundo ESC fechava o Career. Por isso o input dela e' desligado (CoD.Menu.GamepadButton
-- respeita m_inputDisabled) e o goBack dela desvia para o Career em vez de fechar a lista.
IX.openCareerFromList = function(menu, controller, xuid)
	local ok = IX.openCareer(menu, controller, xuid)
	if ok and IX.careerMenu ~= nil and menu ~= nil then
		local career = IX.careerMenu
		pcall(function() menu:setAlpha(0) end)
		if not IX.lobbyListHiddenGoBackSaved then
			IX.lobbyListHiddenGoBack = menu.goBack
			IX.lobbyListHiddenGoBackSaved = true
		end
		menu.goBack = function()
			log("LOBBY LIST: back while the career is open goes to the career")
			-- O CODTv e o seletor recriam o CRCareer (IX.installCareerMenu), entao o alvo e' sempre o
			-- menu atual, nunca o que abriu a lista.
			local current = IX.careerMenu or career
			if current ~= nil then pcall(function() current:goBack(controller) end) end
			return true
		end
		menu.m_inputDisabled = true
		IX.lobbyListHidden = menu
	end
	return ok
end

-- Os nomes de evento que o aceite (Enter/A) pode chegar. O log do build 235 mostra qual deles a
-- linha focada recebe de verdade; enquanto isso, todos abrem o career do jogador destacado.
IX.lobbyListAcceptEvents = {"button_action", "button_accept", "button_primary", "button_select",
	"accept", "button_alt1"}

-- O card: a coluna da esquerda e' um bloco so' (placa e borda) com o emblema no quadrado de cima
-- e o calling card (4:1) cobrindo o rodape; a' direita ficam dois blocos do mesmo tamanho, o do
-- nivel (icone, nivel e prestigio) em cima e um vazio embaixo.
IX.drawPlayerCard = function(card, member, isLocal, controller, geo)
	if card == nil or geo == nil then return end
	pcall(function() card:removeAllChildren() end)
-- UNC example: player-cards/profile.lua
	local level, prestige = IX.profileLevel(member, isLocal)
	local leftW, leftH = geo.leftW, geo.leftH
	local rightX = leftW + geo.gapX
	local emblemArea = leftH - geo.stripH
-- UNC example: player-cards/draw.lua
	IX.cardLevel(card, rightX, 0, geo.rightW, geo.levelH, level, prestige)
	IX.cardBlock(card, rightX, geo.levelH + geo.gapY, rightX + geo.rightW, leftH)
	return card
end

-- Clicar na linha de um jogador abre o CAREER dele. As linhas sao UIButton e sao refeitas pelo
-- Update, entao o gancho e' recolocado depois de cada atualizacao (uncCareerClick evita repetir).
IX.attachCareerClicks = function(list, menu, controller)
	if list == nil or type(list.getFirstChild) ~= "function" then return end
	local stack = {list}
	while #stack > 0 do
		local node = table.remove(stack)
		if node ~= nil and type(node.getFirstChild) == "function" then
			local child = node:getFirstChild()
			while child ~= nil do
				stack[#stack + 1] = child
				child = child:getNextSibling()
			end
			if node.playerXuid ~= nil and not node.uncCareerClick then
				node.uncCareerClick = true
				-- So' a linha que ja' esta' selecionada abre o CAREER. O handler devolve false para o
				-- botao stock seguir com o que ele faz no clique, entao a selecao da lista nao muda.
				node:registerEventHandler("leftmouseup", function()
					-- Na LOBBY LIST o clique destaca a linha e o segundo clique abre o career. A lista do
					-- lobby da tela inicial nao tem selectedPlayerXuid: ali o nome e' o proprio botao.
					local selected = list ~= nil and list.selectedPlayerXuid or nil
					if selected == nil or tostring(selected) == tostring(node.playerXuid or "") then
						log("CAREER: click on " .. tostring(node.playerXuid))
						IX.openCareerFromList(menu, controller, node.playerXuid)
					end
					return false
				end)
				-- DIAGNOSTICO (build 235): o nome de todo evento de botao que a linha recebe, para
				-- confirmar no log qual deles o Enter manda. Tira quando o nome estiver confirmado.
				local stockProcessEvent = node.processEvent
				if type(stockProcessEvent) == "function" then
					node.processEvent = function(self, event)
						if type(event) == "table" and event.name ~= nil and not IX.lobbyListQuiet then
							local name = tostring(event.name)
							if string.find(name, "button") ~= nil or name == "accept" or name == "enter" then
								log("LOBBY LIST: row event " .. name)
							end
						end
						return stockProcessEvent(self, event)
					end
				end
				-- Enter/A na linha focada abre o CAREER do jogador, como o clique. Os nomes de reserva
				-- cobrem o caso do aceite nao ser "button_action"; o log diz qual deles disparou.
				for _, acceptName in ipairs(IX.lobbyListAcceptEvents) do
					node:registerEventHandler(acceptName, function(button, event)
						local c = (event and type(event) == "table" and type(event.controller) == "number")
							and event.controller or controller
						log("CAREER: accept via " .. acceptName .. " on " .. tostring(node.playerXuid))
						IX.openCareerFromList(menu, c, node.playerXuid)
						return true
					end)
				end
			end
		end
	end
end


IX.lobbyListPlayers = function()
	if type(Engine.GetPlayersInLobby) ~= "function" then return nil end
	local ok, players = pcall(Engine.GetPlayersInLobby)
	if not ok or type(players) ~= "table" then return nil end
	return players
end

-- O que muda quando alguem entra ou sai: os xuids, ordenados. Enquanto o lobby esta' parado a
-- assinatura e' a mesma e a lista nao e' tocada.
IX.lobbyListSignature = function()
	local players = IX.lobbyListPlayers()
	if players == nil then return "" end
	local xuids = {}
	for _, member in pairs(players) do
		if type(member) == "table" then xuids[#xuids + 1] = tostring(member.xuid or member.gamertag or "?") end
	end
	table.sort(xuids)
	return table.concat(xuids, ",")
end

IX.profileXuidOf = function(controller)
	if type(UIExpression.GetXUID) ~= "function" then return nil end
	local ok, value = pcall(UIExpression.GetXUID, controller or 0)
	if not ok or value == nil then return nil end
	local text = tostring(value)
	if text == "" or text == "0" then return nil end
	return text
end

-- A lista stock e' atualizada pelo caminho do proprio lobby (CoD.LobbyPlayerLists.Update): ela
-- refaz as linhas e devolve o foco ao xuid selecionado, entao a linha focada nao se perde.
IX.refreshLobbyList = function(list)
	if list == nil or CoD.LobbyPlayerLists == nil or type(CoD.LobbyPlayerLists.Update) ~= "function" then return false end
	local players = IX.lobbyListPlayers()
	if players == nil then return false end
	local ok, err = pcall(CoD.LobbyPlayerLists.Update, list, players)
	if not ok then log("LOBBY LIST: refresh failed (" .. tostring(err) .. ")") end
	return ok
end

-- A LOBBY LIST substitui o lobby na tela, como o CoD.Lobby.OpenMenu faz ao trocar de menu: abre o
-- menu novo e so' depois fecha o lobby, sem tocar na sessao. O globo continua atras e o Back refaz
-- o lobby pelo previousMenu que o openMenu guarda -- e' por isso que o lobby nao pode ficar aberto
-- atras: o goBack abria um segundo lobby por cima. `xuid` leva o foco para a linha do jogador.
IX.openLobbyList = function(menu, controller, xuid)
	local function usable(m)
		return m ~= nil and type(m.openMenu) == "function"
			and (type(m.getParent) ~= "function" or m:getParent() ~= nil)
	end
	local opener = menu
	if not usable(opener) then opener = IX.lobbyListMenu end
	if not usable(opener) then opener = IX.onlineLobby end
	if not usable(opener) then return false end
	IX.lobbyListFocus = xuid ~= nil and tostring(xuid) or nil
	local ok, opened = pcall(function() return opener:openMenu("UNCLobbyList", controller or 0) end)
	if not ok then
		log("LOBBY LIST: " .. tostring(opened))
		return false
	end
	if opened == nil then
		log("LOBBY LIST: the menu did not open")
		return false
	end
	pcall(function() opener:close() end)
	IX.lobbyListMenu = nil
	return true
end

-- O L dos lobbies de espera abre a LOBBY LIST, como o F dos amigos: um prompt na barra e o mesmo
-- evento para o clique. So' existe onde o embrulho dos lobbies de espera o instala.
IX.ensureLobbyListPrompt = function(menu, controller)
	if menu == nil or type(menu.registerEventHandler) ~= "function" then return end
	IX.lobbyListMenu = menu
	if menu.uncLobbyListPromptTried then return end
	menu.uncLobbyListPromptTried = true
	menu:registerEventHandler("unc_open_lobby_list", function(m, event)
		return IX.openLobbyList(m, (event and event.controller) or controller or m.controller)
	end)
	if type(menu.addRightButtonPrompt) ~= "function" or CoD.ButtonPrompt == nil or type(CoD.ButtonPrompt.new) ~= "function" then return end
	local ok, prompt = pcall(CoD.ButtonPrompt.new, "alt2", Engine.Localize("MENU_LOBBY_LIST_CAPS"),
		menu, "unc_open_lobby_list", false, nil, false, nil, "L")
	if not ok or prompt == nil then return end
	if not pcall(function() menu:addRightButtonPrompt(prompt) end) then return end
	menu.uncLobbyListPrompt = prompt
	log("LOBBY LIST: prompt added to " .. tostring(menu.menuName))
end

-- O popup do CAREER de um jogador: os mesmos numeros do CRCareer para o perfil local e, de outro
-- jogador, o aviso de que nao foi possivel puxar as estatisticas.
LUI.createMenu.UNCCareer = function(controller, data)
	data = data or {}
	local name = data.name ~= nil and tostring(data.name) or ""
	local title = name ~= "" and name or Engine.Localize("MENU_CHALLENGES_CAREER")
	-- So' o perfil local tem os numeros aqui: e' o mesmo caminho que o C usa quando o CRCareer nao
	-- responde (IX.openCareer). De outro jogador o popup mostra o nivel e o aviso.
	local rows = data.isLocal and IX.careerRows() or nil
	local level, prestige = data.level, data.prestige
	-- A altura sai das linhas que o popup de fato escreve: o nivel, os numeros (ou o aviso, de duas
	-- linhas). Era um 9 fixo, que sobrava em todo caso e faltava se um dia houvesse mais numeros.
	local lines = (level ~= nil and 1 or 0) + ((rows ~= nil and #rows > 0) and #rows or 2)
	local menu = newPopup("UNCCareer", controller, title, 1, contentHeight(lines, 0))
	local y = CoD.textSize.Big + 16
	if level ~= nil then
		local line = popupText(menu, y, false)
		local text = Engine.Localize("MPUI_LEVEL_N", level)
		if prestige ~= nil and prestige > 0 then
			text = text .. "  " .. Engine.Localize("MPUI_PRESTIGE_N", prestige)
		end
		line:setText(text)
		line:setAlpha(0.7)
		y = y + CoD.textSize.Default + 8
	end
	if rows == nil or #rows == 0 then
		local note = popupText(menu, y, false)
		note:setText("Couldn't load this player's career stats.")
		local hint = popupText(menu, y + CoD.textSize.Default + 10, false)
		hint:setText(data.isLocal and "This profile has no career stats yet."
			or "Only your own career is stored on this console.")
		hint:setAlpha(0.55)
	else
		for _, row in ipairs(rows) do
			local label = popupText(menu, y, false)
			label:setText(row[1])
			label:setAlpha(0.6)
			local value = popupText(menu, y, false)
			value:setAlignment(LUI.Alignment.Right)
			value:setText(row[2])
			y = y + CoD.textSize.Default + 8
		end
	end
	addAction(menu, "BACK", "unc_career_back", function(m, e)
		return closePopup(m, (e and e.controller) or controller)
	end)
	menu:registerEventHandler("button_prompt_back", function(m, e)
		return closePopup(m, (e and e.controller) or controller)
	end)
	menu.buttonList:processEvent({name = "gain_focus"})
	return menu
end

-- NOT RETAIL (2026-12-16): a tela STAT SUMMARY do ZM (o CAREER do Barracks/lobby stock). As medidas
-- seguem o desenho 1280x720 do lobby stock: card do jogador a' esquerda, 12 blocos de estatisticas
-- (icone + numero) em 4 colunas, e o mapa favorito embaixo. Os icones sao os materiais stock
-- menu_zm_lobby_aar_icons_* e os textos sao as mesmas chaves ZMUI_* de lobbypanes.lua.
IX.statSummaryDefs = {
	{icon = "menu_zm_lobby_aar_icons_kills", key = "KILLS"},
	{icon = "menu_zm_lobby_aar_icons_bulletsfired", key = "TOTAL_SHOTS"},
	{icon = "menu_zm_lobby_aar_icons_downs", key = "DOWNS"},
	{icon = "menu_zm_lobby_aar_icons_revives", key = "REVIVES"},
	{icon = "menu_zm_lobby_aar_icons_grenadekills", key = "GRENADE_KILLS"},
	{icon = "menu_zm_lobby_aar_icons_headshots", key = "HEADSHOTS"},
	{icon = "menu_zm_lobby_aar_icons_dealths", key = "DEATHS"},
	{icon = "menu_zm_lobby_aar_icons_gibs", key = "GIBS"},
	{icon = "menu_zm_lobby_aar_icons_perksdrank", key = "PERKS_DRANK"},
	{icon = "menu_zm_lobby_aar_icons_doorspurchased", key = "DOORS_PURCHASED"},
	{icon = "menu_zm_lobby_aar_icons_accuracy", key = "ACCURACY"},
	{icon = "menu_zm_lobby_aar_icons_distancetraveled", key = "DISTANCE_TRAVELED"},
}

LUI.createMenu.UNCStatSummary = function(controller, data)
	local menu = CoD.Menu.New("UNCStatSummary")
	menu:setOwner(controller)
	menu.controller = controller
	if menu.addLargePopupBackground then pcall(menu.addLargePopupBackground, menu) end
	menu:addTitle(Engine.Localize("MENU_STAT_SUMMARY_CAPS"))
	if menu.addBackButton then pcall(menu.addBackButton, menu) end
	-- Mesmos prompts do lobby stock: Voltar, NAT, Amigos e privacidade da party (quando existirem).
	for _, methodName in ipairs({"addFriendsButton", "addNATType", "addPartyPrivacyButton"}) do
		if type(menu[methodName]) == "function" then pcall(menu[methodName], menu) end
	end
	data = data or IX.statSummaryData or {}
	local c = controller or 0
	local info = {}
	if data.xuid ~= nil and type(Engine.GetPlayerInfoByXuid) == "function" then
		local ok, got = pcall(Engine.GetPlayerInfoByXuid, c, tostring(data.xuid))
		if ok and type(got) == "table" then info = got end
	end
	local member = nil
	if data.xuid ~= nil and type(profileMember) == "function" then
		local ok, got = pcall(profileMember, tostring(data.xuid))
		if ok then member = got end
	end
	local name = data.name or info.name or (member and (member.clean_gamertag or member.gamertag)) or ""
	if name == "" then name = Engine.Localize("MENU_PLAYERID_NAME_CAPS") end
	if name == nil or name == "" or name == "MENU_PLAYERID_NAME_CAPS" then name = "Player" end

	-- O root do LUI tem 720 unidades de altura (largura = 720 * aspecto; 1280 em 16:9). O corpo do
	-- menu (864 x 648) fica centrado no root, entao os elementos sao posicionados pelo centro
	-- (ancoras false,false) e as medidas do desenho 1280x720 do lobby stock valem direto.
	local ts = tonumber(CoD.textSize and CoD.textSize.Default) or 22
	local aspect = 16 / 9
	if type(Engine.GetAspectRatio) == "function" then
		local ok, got = pcall(Engine.GetAspectRatio)
		if ok and tonumber(got) and tonumber(got) > 0.1 then aspect = tonumber(got) end
	end
	local rootW = 720 * aspect
	local scale = math.min(rootW / 1280, 1)
	local function X(v) return (v - 640) * scale end
	local function Y(v) return (v - 360) * scale end
	local function material(materialName)
		if type(RegisterMaterial) ~= "function" then return nil end
		local ok, mat = pcall(RegisterMaterial, materialName)
		if ok and mat ~= nil and mat ~= 0 then return mat end
		return nil
	end

	-- Card do jogador (esquerda): icone do rank do ZM e a placa com o gamertag.
	local rankValue = tonumber(info.rank) or tonumber(member and member.rank) or nil
	if rankValue == nil and type(IX.profileLocalLevel) == "function" then
		local ok, level = pcall(IX.profileLocalLevel)
		if ok then rankValue = tonumber(level) end
	end
	rankValue = rankValue or 1
	local rankMaterialName = nil
	if type(UIExpression.TableLookup) == "function" and CoD.rankIconTable ~= nil then
		local ok, got = pcall(UIExpression.TableLookup, nil, CoD.rankIconTable, 0, math.max(0, rankValue - 1), 3)
		if ok and got ~= nil and tostring(got) ~= "" then rankMaterialName = tostring(got) end
	end
	local rankMat = material(rankMaterialName) or material("menu_zm_rank_1")
	local emblem = LUI.UIImage.new()
	emblem:setLeftRight(false, false, X(324), X(524))
	emblem:setTopBottom(false, false, Y(121), Y(321))
	if rankMat ~= nil then emblem:setImage(rankMat) end
	emblem:setAlpha(rankMat ~= nil and 1 or 0)
	menu:addElement(emblem)

	local backing = LUI.UIElement.new()
	backing:setLeftRight(false, false, X(300), X(548))
	backing:setTopBottom(false, false, Y(311), Y(374))
	local backFill = LUI.UIImage.new()
	backFill:setLeftRight(true, true, 0, 0)
	backFill:setTopBottom(true, true, 0, 0)
	backFill:setRGB(0, 0, 0)
	backFill:setAlpha(0.45)
	backing:addElement(backFill)
	local tagMat = material("menu_zm_gamertag")
	if tagMat ~= nil then
		local tagImage = LUI.UIImage.new()
		tagImage:setLeftRight(true, true, 0, 0)
		tagImage:setTopBottom(true, true, 0, 0)
		tagImage:setImage(tagMat)
		backing:addElement(tagImage)
	end
	if CoD.Border ~= nil and type(CoD.Border.new) == "function" then
		pcall(function()
			local border = CoD.Border.new(1, 1, 1, 1, 0.25)
			backing:addElement(border)
		end)
	end
	-- O UIText desenha com a altura da caixa: a altura da caixa e' o tamanho da fonte (Default),
	-- centrada na barra, entao o nickname fica em uma linha dentro da placa preta.
	local nameText = LUI.UIText.new()
	nameText:setLeftRight(false, false, -124 * scale, 124 * scale)
	nameText:setTopBottom(false, false, -ts * scale / 2, ts * scale / 2)
	nameText:setFont(CoD.fonts.Default)
	nameText:setAlignment(LUI.Alignment.Center)
	nameText:setRGB(1, 1, 1)
	nameText:setText(tostring(name))
	backing:addElement(nameText)
	menu:addElement(backing)

	-- Estatisticas (direita): titulo, 12 blocos e o mapa favorito.
	local header = LUI.UIText.new()
	header:setLeftRight(false, false, X(641), X(1041))
	header:setTopBottom(false, false, Y(105), Y(105 + ts))
	header:setFont(CoD.fonts.Default)
	header:setAlignment(LUI.Alignment.Left)
	header:setRGB(1, 1, 1)
	header:setAlpha(0.9)
	header:setText(Engine.Localize("ZMUI_CAREER_STATS_VS_CAPS"))
	menu:addElement(header)

	local profileList = nil
	if type(IX.emblemProfileStats) == "function" then
		local ok, list = pcall(IX.emblemProfileStats, c)
		if ok then profileList = list end
	end
	local function statValue(key)
		local value = nil
		if type(IX.emblemStatValue) == "function" then
			local ok, got = pcall(IX.emblemStatValue, c, {stat = key}, profileList)
			if ok then value = tonumber(got) end
		end
		if value == nil and type(UIExpression.GetDStat) == "function" then
			local ok, got = pcall(UIExpression.GetDStat, c, "PlayerStatsList", string.lower(key), "StatValue")
			if ok then value = tonumber(got) end
		end
		return value or 0
	end
	local totalShots = statValue("TOTAL_SHOTS")
	local hits = statValue("HITS")
	local accuracy = (totalShots > 0) and (hits / totalShots * 100) or 0
	for i = 1, #IX.statSummaryDefs do
		local def = IX.statSummaryDefs[i]
		local col = (i - 1) % 4
		local row = math.floor((i - 1) / 4)
		local cx = 675 + col * 84
		local top = 136 + row * 120
		local icon = LUI.UIImage.new()
		icon:setLeftRight(false, false, X(cx - 39), X(cx + 39))
		icon:setTopBottom(false, false, Y(top), Y(top + 78))
		local mat = material(def.icon)
		if mat ~= nil then icon:setImage(mat) end
		icon:setAlpha(mat ~= nil and 1 or 0)
		menu:addElement(icon)
		local valueText = tostring(math.floor(statValue(def.key) + 0.5))
		if def.key == "ACCURACY" then valueText = string.format("%.2f", accuracy) end
		local value = LUI.UIText.new()
		value:setLeftRight(false, false, X(cx - 50), X(cx + 50))
		value:setTopBottom(false, false, Y(223 + row * 120), Y(223 + row * 120 + ts))
		value:setFont(CoD.fonts.Default)
		value:setAlignment(LUI.Alignment.Center)
		value:setRGB(1, 1, 1)
		value:setAlpha(0.95)
		value:setText(valueText)
		menu:addElement(value)
	end

	local favLabel = LUI.UIText.new()
	favLabel:setLeftRight(false, false, X(658), X(1058))
	favLabel:setTopBottom(false, false, Y(505), Y(505 + ts))
	favLabel:setFont(CoD.fonts.Default)
	favLabel:setAlignment(LUI.Alignment.Left)
	favLabel:setRGB(1, 1, 1)
	favLabel:setAlpha(0.9)
	favLabel:setText(Engine.Localize("ZMUI_FAVORITE_CAPS"))
	menu:addElement(favLabel)

	local favMap, favType, favLoc = nil, nil, nil
	if CoD.LobbyPanes ~= nil and type(CoD.LobbyPanes.GetFavoriteMapGameTypeLocation_Zombies) == "function" then
		local ok, a, b, d = pcall(CoD.LobbyPanes.GetFavoriteMapGameTypeLocation_Zombies, {controller = c})
		if ok then favMap, favType, favLoc = a, b, d end
	end
	if type(favMap) ~= "string" or favMap == "" then
		local dvarMap = nil
		if type(UIExpression.DvarString) == "function" then
			local ok, got = pcall(UIExpression.DvarString, nil, "ui_mapname")
			if ok then dvarMap = got end
		end
		if type(dvarMap) == "string" and dvarMap ~= "" then favMap = dvarMap else favMap = "zm_transit" end
	end
	if type(favType) ~= "string" or favType == "" then favType = "zstandard" end
	if type(favLoc) ~= "string" or favLoc == "" then favLoc = string.gsub(tostring(favMap), "^zm_", "") end

	local favBox = LUI.UIElement.new()
	favBox:setLeftRight(false, false, X(658), X(868))
	favBox:setTopBottom(false, false, Y(533), Y(650))
	local favBack = LUI.UIImage.new()
	favBack:setLeftRight(true, true, 0, 0)
	favBack:setTopBottom(true, true, 0, 0)
	local popupMat = material("menu_zm_popup")
	if popupMat ~= nil then favBack:setImage(popupMat) else favBack:setRGB(0, 0, 0); favBack:setAlpha(0.45) end
	favBox:addElement(favBack)
	local favMat = nil
	for _, candidate in ipairs({
		"menu_" .. tostring(favMap) .. "_" .. tostring(favType) .. "_" .. tostring(favLoc),
		"menu_" .. tostring(favMap) .. "_" .. tostring(favLoc),
		"menu_" .. tostring(favMap) .. "_map_select_final",
		"menu_" .. tostring(favMap) .. "_map",
		"menu_zm_transit_map",
	}) do
		favMat = material(candidate)
		if favMat ~= nil then break end
	end
	if favMat ~= nil then
		local favImage = LUI.UIImage.new()
		favImage:setLeftRight(true, true, 3 * scale, -3 * scale)
		favImage:setTopBottom(true, true, 3 * scale, -3 * scale)
		favImage:setImage(favMat)
		favBox:addElement(favImage)
	end
	if CoD.Border ~= nil and type(CoD.Border.new) == "function" then
		pcall(function()
			local border = CoD.Border.new(1, 1, 1, 1, 0.2)
			favBox:addElement(border)
		end)
	end
	local mapTitle, mapSub = nil, nil
	if type(UIExpression.TableLookup) == "function" then
		local tableName = nil
		if type(UIExpression.GetCurrentMapTableName) == "function" then
			local ok, got = pcall(UIExpression.GetCurrentMapTableName)
			if ok then tableName = got end
		end
		if tableName ~= nil then
			local ok, got = pcall(UIExpression.TableLookup, c, tableName, 0, tostring(favMap), 3)
			if ok and got ~= nil and tostring(got) ~= "" then mapTitle = Engine.Localize(tostring(got)) end
		end
	end
	local mapCode = string.upper(string.gsub(tostring(favMap), "^zm_", ""))
	mapTitle = string.upper(mapTitle or mapCode)
	-- A segunda linha e' o nome do modo/mapa (Tranzit, Survival, Grief...), nao a chave de material
	-- do mapa (menu_zm_map_signpost_*). Antes o codigo lia a coluna 4 da tabela de mapas, que e'
	-- o nome do material do signpost.
	local modeKey = string.lower(tostring(favType or ""))
	mapSub = modeNames[modeKey]
	if mapSub == nil and type(UIExpression.TableLookup) == "function" and CoD.gametypesTable ~= nil then
		local ok, got = pcall(UIExpression.TableLookup, nil, CoD.gametypesTable, 0, 0, 1, tostring(favType), 4)
		if ok and type(got) == "string" and got ~= "" then
			local okLoc, loc = pcall(Engine.Localize, got)
			if okLoc and type(loc) == "string" and loc ~= "" then mapSub = loc end
		end
	end
	mapSub = mapSub or mapCode
	local titleText = LUI.UIText.new()
	titleText:setLeftRight(true, true, 8 * scale, -11 * scale)
	titleText:setTopBottom(false, true, -39 * scale, -23 * scale)
	titleText:setFont(CoD.fonts.Condensed)
	titleText:setAlignment(LUI.Alignment.Right)
	titleText:setRGB(1, 1, 1)
	titleText:setText(tostring(mapTitle))
	favBox:addElement(titleText)
	local subText = LUI.UIText.new()
	subText:setLeftRight(true, true, 8 * scale, -11 * scale)
	subText:setTopBottom(false, true, -23 * scale, -10 * scale)
	subText:setFont(CoD.fonts.Condensed)
	subText:setAlignment(LUI.Alignment.Right)
	subText:setRGB(1, 1, 1)
	subText:setText(tostring(mapSub))
	favBox:addElement(subText)
	menu:addElement(favBox)
	return menu
end

-- O menu da LOBBY LIST: o titulo, a lista stock a' esquerda e o playercard a' direita. Sem fundo
-- proprio, como o lobby: o globo continua atras.
LUI.createMenu.UNCLobbyList = function(controller)
	local menu = CoD.Menu.New("UNCLobbyList")
	menu:setOwner(controller)
	menu.controller = controller
	menu:addTitle(Engine.Localize("MENU_LOBBY_LIST_CAPS"))
	menu:addBackButton()
	local metrics = IX.lobbyListMetrics(menu)
	local list = nil
	if CoD.LobbyPlayerLists ~= nil and type(CoD.LobbyPlayerLists.New) == "function" then
		local rect = {leftAnchor = true, rightAnchor = true, left = 0, right = 0,
			topAnchor = true, bottomAnchor = true, top = 0, bottom = 0}
		local ok, built = pcall(CoD.LobbyPlayerLists.New, rect, controller or 0,
			Engine.Localize("MENU_LOBBY_LIST_CAPS"), "UNCLobbyList.PlayerLists", nil, false, nil)
		if ok and built ~= nil then list = built end
	end
	if list == nil then log("LOBBY LIST: CoD.LobbyPlayerLists is not loaded") end
	if list ~= nil then
		list:setLeftRight(true, false, metrics.listLeft, metrics.listRight)
		list:setTopBottom(true, true, metrics.top, -metrics.bottom)
		menu:addElement(list)
	end
	-- O card de quem esta' focado, na coluna da direita: o quadrado dos quatro blocos.
	local geo = metrics.card
	local cardWidth = geo.leftW + geo.gapX + geo.rightW
	local card = LUI.UIElement.new()
	card:setLeftRight(true, false, metrics.cardLeft, metrics.cardLeft + cardWidth)
	card:setTopBottom(true, false, metrics.top, metrics.top + metrics.heading + geo.leftH)
	menu:addElement(card)
	-- O cabecalho e' montado em duas linhas de fonte default (IX.cardHeader): o nome do focado e o
	-- rotulo PLAYERCARD.
	local header = IX.cardHeader(card, 0, 0, cardWidth, "")
	local holder = LUI.UIElement.new()
	holder:setLeftRight(true, false, 0, cardWidth)
	holder:setTopBottom(true, false, metrics.heading, metrics.heading + geo.leftH)
	card:addElement(holder)
	local localXuid = IX.profileXuidOf(controller)
	local function show(xuid)
		local wanted = xuid ~= nil and tostring(xuid) or nil
		local member = wanted ~= nil and profileMember(wanted) or nil
		if member == nil then member = profileMember(localXuid) end
		if member == nil then
			local players = IX.lobbyListPlayers()
			if players ~= nil then
				for _, candidate in pairs(players) do
					if type(candidate) == "table" then member = candidate; break end
				end
			end
		end
		local isLocal = member ~= nil and (tonumber(member.isLocal) == 1 or
			tostring(member.xuid or "") == tostring(localXuid or ""))
		local name = member ~= nil and (member.clean_gamertag or member.gamertag) or ""
		header:setText(tostring(name) .. "'s")
		IX.drawPlayerCard(holder, member, isLocal, controller, geo)
	end
	-- O CAREER abre com C, como o L abre esta tela: o prompt fica na barra e o mesmo evento e' o
	-- caminho do teclado. Nada de rotulo embaixo do card.
	menu:registerEventHandler("unc_open_career", function(m, event)
		local c = (event and event.controller) or controller
		log("CAREER: C pressed on " .. tostring(m.menuName))
		-- O CRCareer e' a tela inteira: a LOBBY LIST fica invisivel enquanto ele esta' aberto,
		-- senao o titulo e a lista/ card continuam desenhados atras dos paineis (visto no build 230).
		return IX.openCareerFromList(m, c, (list ~= nil and list.selectedPlayerXuid) or IX.profileXuidOf(c))
	end)
	-- Reserva do Enter: se o aceite subir ate' o menu (sem a linha consumir), este handler abre o
	-- career do jogador destacado e loga o nome do evento que o trouxe.
	for _, acceptName in ipairs(IX.lobbyListAcceptEvents) do
		menu:registerEventHandler(acceptName, function(m, event)
			local c = (event and type(event) == "table" and type(event.controller) == "number")
				and event.controller or controller
			local xuid = list ~= nil and list.selectedPlayerXuid or nil
			log("LOBBY LIST: menu accept via " .. acceptName .. " on " .. tostring(xuid))
			if xuid == nil then return false end
			return IX.openCareerFromList(m, c, xuid)
		end)
	end
	if type(menu.addRightButtonPrompt) == "function" and CoD.ButtonPrompt ~= nil and
		type(CoD.ButtonPrompt.new) == "function" then
		local okPrompt, prompt = pcall(CoD.ButtonPrompt.new, "alt2",
			Engine.Localize("MENU_CHALLENGES_CAREER"), menu, "unc_open_career", false, nil, false, nil, "C")
		if okPrompt and prompt ~= nil then
			local okAdd = pcall(function() menu:addRightButtonPrompt(prompt) end)
			log("CAREER: prompt added to " .. tostring(menu.menuName) .. " (" .. tostring(okAdd) .. ")")
		end
	end
	if list == nil then
		show(nil)
	else
		-- A linha focada redesenha o card: o evento e' o mesmo que o lobby stock escuta.
		menu:registerEventHandler("playerlist_row_selected", function(m, event)
			-- Na volta do Career a lista refoca e o evento viria junto: redesenhar o card custa um
			-- emblemGetProfile inteiro (le' players\t6r_emblem.dat) no meio do fechamento, e era
			-- isso que fazia a saida do Career engasgar. O card nao mudou, entao nao redesenha.
			if IX.lobbyListQuiet then return false end
			show(event and event.playerXuid)
			return false
		end)
		IX.refreshLobbyList(list)
		if IX.lobbyListFocus ~= nil then list.selectedPlayerXuid = tostring(IX.lobbyListFocus) end
		IX.lobbyListFocus = nil
		pcall(CoD.LobbyPlayerLists.SetFocus, list)
		show(list.selectedPlayerXuid)
		IX.attachCareerClicks(list, menu, controller)
		-- Alguem entrou ou saiu: a assinatura dos xuids muda. A lista e' atualizada no lugar (o
		-- Update refoca pelo xuid) e o card do focado e' redesenhado. O timer e' filho do menu, nao
		-- da lista stock: fecha junto com a tela e nao deixa um filho estranho na lista do lobby.
		local signature = IX.lobbyListSignature()
		local timer = LUI.UITimer.new(500, "unc_lobby_list_tick", true, menu)
		menu:registerEventHandler("unc_lobby_list_tick", function(m)
			if m:getParent() == nil then
				pcall(function() timer:close() end)
				return true
			end
			local now = IX.lobbyListSignature()
			if now ~= signature then
				signature = now
				IX.refreshLobbyList(list)
				IX.attachCareerClicks(list, menu, controller)
				show(list.selectedPlayerXuid)
			end
			return true
		end)
		menu:addElement(timer)
	end
	menu:registerEventHandler("button_prompt_back", function(m, event) return closePopup(m, event and event.controller) end)
	log("LOBBY LIST: menu opened")
	return menu
end

-- NOT RETAIL (2026-12-08): a lista de amigos abre sempre. O LUI.createMenu.FriendsList stock
-- monta as abas de Demonware (League Friends, Players, Game Invites, Text Messages) e pode
-- falhar sem sessao Live; quando falha, esta lista local abre no lugar. Sem funcao por
-- enquanto, de proposito: so' o cabecalho, o aviso e o Voltar.
local function friendsFallback(controller)
	local menu = newPopup("FriendsList", controller, Engine.Localize("MENU_TAB_FRIENDS_CAPS"), 1, contentHeight(2, 0))
	local note = popupText(menu, CoD.textSize.Big + 16, false)
	note:setText("No friends online.")
	local hint = popupText(menu, CoD.textSize.Big + 16 + CoD.textSize.Default + 10, false)
	hint:setText("The friends list needs a live service session.")
	hint:setAlpha(0.55)
	local function back(m, e) return closePopup(m, e.controller) end
	addAction(menu, "BACK", "unc_friends_back", back)
	menu:registerEventHandler("button_prompt_back", back)
	menu:registerEventHandler("close_friends_list", back)
	menu.buttonList:processEvent({name = "gain_focus"})
	return menu
end
local stockFriendsList = LUI.createMenu.FriendsList
LUI.createMenu.FriendsList = function(controller, ...)
	if stockFriendsList ~= nil then
		local ok, menu = pcall(stockFriendsList, controller, ...)
		if ok and menu ~= nil then return menu end
		log("FRIENDS: the stock list failed (" .. tostring(menu) .. "); the local list opens")
	end
	return friendsFallback(controller)
end

-- Keep the stock player-row -> FriendPopup -> KickPlayerPopup flow. UNC uses
-- the same medium popup and button events, with only actions this session supports.
local playerActionsIdentity="FriendPopup"
local createFriendPopup=LUI.createMenu.FriendPopup
local createKickPopup=LUI.createMenu.KickPlayerPopup
if createFriendPopup and CoD.FriendPopup then
    LUI.createMenu.FriendPopup=function(controller,...)
        if uncLobbyKind()==0 then return createFriendPopup(controller,...) end
        local selected={xuid=CoD.FriendPopup.SelectedPlayerXuid,name=CoD.FriendPopup.SelectedPlayerName or "Player"}
        local menu=CoD.Menu.NewMediumPopup("FriendPopup")
        menu:setOwner(controller);menu.controller=controller;menu.uncPlayerOptions=true
        menu.selectedPlayerXuid=selected.xuid;menu.selectedPlayerName=selected.name
        menu:addTitle(Engine.Localize("MENU_N_PLAYERCARD_CAPS",selected.name))
        menu:addSelectButton();menu:addBackButton()
        local note=popupText(menu,CoD.textSize.Big+10,false)
        menu.buttonList=CoD.ButtonList.new({leftAnchor=true,rightAnchor=false,left=0,right=CoD.ButtonList.DefaultWidth,
            topAnchor=true,bottomAnchor=true,top=CoD.textSize.Big+CoD.textSize.Default+30,bottom=-CoD.ButtonPrompt.Height})
        menu:addElement(menu.buttonList)
        local function refresh()
            local found,ready,canKick=T6Index.Player(selected.xuid)
            local voiceFound,muted,canMute=T6Index.PlayerVoice(selected.xuid)
            note:setText(found and (CoD.isZombie and (ready and "READY" or "NOT READY") or "") or "This player has left the lobby.")
            if menu.muteButton then
                setLabel(menu.muteButton,Engine.Localize(muted and "MENU_UNMUTE_CAPS" or "MENU_MUTE_CAPS"))
                if voiceFound and canMute then menu.muteButton:enable() else menu.muteButton:disable() end
            end
            if menu.kickPlayerButton then
                if found and canKick then menu.kickPlayerButton:enable() else menu.kickPlayerButton:disable() end
            end
            return true
        end
        -- NOT RETAIL (2026-12-08): o card do jogador, o "abrir o perfil" desta sessao.
        -- NOT RETAIL (2026-12-09): o card de um jogador e' a linha dele no painel de jogadores do
        -- lobby (ui/t6/lobby.lua): fecha o popup e leva o foco para essa linha.
        menu.playercardButton=addAction(menu,Engine.Localize("MENU_PLAYERCARD_TITLE_CAPS"),"unc_player_playercard",function(m,e)
            local c=(e and e.controller) or controller
            IX.openLobbyList(IX.lobbyListMenu or IX.onlineLobby,c,selected.xuid)
            return closePopup(m,c)
        end)
        -- NOT RETAIL (2026-12-10): o CAREER daquele jogador, do mesmo lugar do card.
        menu.careerButton=addAction(menu,Engine.Localize("MENU_CHALLENGES_CAREER"),"unc_player_career",function(m,e)
            return IX.openCareer(m,(e and e.controller) or controller,selected.xuid)
        end)
        local _,_,canMute=T6Index.PlayerVoice(selected.xuid)
        if canMute then
            menu.muteButton=addAction(menu,Engine.Localize("MENU_MUTE_CAPS"),"friend_muteButtonAction",function()
                T6Index.ToggleMute(selected.xuid);return refresh()
            end)
        end
        local _,_,canKick=T6Index.Player(selected.xuid)
        if canKick then
            menu.kickPlayerButton=addAction(menu,Engine.Localize("MENU_KICK_PLAYER_CAPS"),"player_kick",function(m,e)
                local found,_,allowed=T6Index.Player(selected.xuid)
                if not found or not allowed then return refresh() end
                -- Stock confirmation reads these globals at creation; the popup
                -- then captures this XUID so later selections cannot retarget it.
                CoD.FriendPopup.SelectedPlayerXuid=selected.xuid
                CoD.FriendPopup.SelectedPlayerName=selected.name
                m:openPopup("KickPlayerPopup",e.controller or controller);return true
            end)
        end
        menu:registerEventHandler("unc_player_refresh",refresh)
        menu:addElement(LUI.UITimer.new(250,"unc_player_refresh",false,menu))
        menu:registerEventHandler("button_prompt_back",function(m,e) return closePopup(m,e.controller) end)
        menu:registerEventHandler("closeallpopups",CoD.FriendPopup.Close)
        refresh();menu.buttonList:processEvent({name="gain_focus"});return menu
    end
end
if createKickPopup then
    LUI.createMenu.KickPlayerPopup=function(controller,...)
        local menu=createKickPopup(controller,...)
        if uncLobbyKind()==0 then return menu end
        local target=menu.selectedPlayerXuid
        menu:registerEventHandler("kickplayer_yes",function(m,e)
            local found,_,allowed=T6Index.Player(target)
            if found and allowed and T6Index.Kick(target) then
                m:processEvent({name="closeallpopups",controller=e.controller or controller})
            else closePopup(m,e.controller or controller) end
            return true
        end)
        return menu
    end
end

-- The existing stock Options > Settings > Voice Chat tab owns all voice controls.
-- Load its stock factory table even when Options has not yet been opened.
require("T6.Options")
local optionsBack=CoD.OptionsSettings.Back
CoD.OptionsSettings.Back=function(menu,event)
    Engine.SetDvar("unc_voice_options_test",0)
    return optionsBack(menu,event)
end
local createOptionsSettings=LUI.createMenu.OptionsSettingsMenu
LUI.createMenu.OptionsSettingsMenu=function(...)
    local menu=createOptionsSettings(...)
    local close=menu.close
    menu.close=function(self,...)
        Engine.SetDvar("unc_voice_options_test",0)
        return close(self,...)
    end
    return menu
end
CoD.OptionsSettings.CreateVoiceChatTab=function(manager,controller)
    T6Index.VoiceInit()
    Engine.SetDvar("unc_voice_options_test",1)
    local menu=LUI.UIContainer.new()
    menu.controller=controller
    menu.buttonList=CoD.Options.CreateButtonList()
    menu.buttonList:setLeftRight(true,false,0,800)
    manager.buttonList=menu.buttonList
    menu:addElement(menu.buttonList)
    local instruction,statusLine,framesLine,meterFill
    local function action(label,callback)
        local button=menu.buttonList:addButton(label)
        -- The tab manager receives the creator call; actions belong to the row.
        button:registerEventHandler("button_action",function(_,e) return callback(menu,e) end)
        return button
    end
    local function number(key,default)
        return tonumber(UIExpression.DvarString(nil,key)) or default
    end
    local function binding()
        local key=Engine.GetKeyBindingLocalizedString(controller,"+talk",0)
        return key and key~="" and key or "UNBOUND"
    end
    local function enabled()
        return number("unc_voice_p2p",0)~=0 and number("cl_voice",1)~=0
    end
    local function deviceName(output,key)
        local index=number(key,-1)
        local name=T6Index.VoiceDeviceName(output,index)
        return index<0 and ("SYSTEM DEFAULT"..(name~="" and " - "..name or "")) or (name~="" and name or "UNAVAILABLE")
    end
    local function refresh()
        setLabel(menu.enabled,"VOICE CHAT: "..(enabled() and "ENABLED" or "DISABLED"))
        setLabel(menu.mode,"MIC MODE: "..(number("unc_voice_open_mic",0)~=0 and "OPEN MIC" or "PUSH TO TALK"))
        setLabel(menu.microphone,"MICROPHONE: "..cut(deviceName(0,"unc_voice_mic_device"),56))
        setLabel(menu.output,"PLAYBACK: "..cut(deviceName(1,"unc_voice_output_device"),56))
        setLabel(menu.gain,"MIC GAIN: "..math.floor(number("unc_voice_mic_gain",1)*100+0.5).."%")
        setLabel(menu.volume,"PLAYBACK VOLUME: "..math.floor(number("unc_voice_output_volume",1)*100+0.5).."%")
        setLabel(menu.ptt,menu.binding and "PRESS A KEY (ESC CANCELS)" or "PUSH TO TALK: "..binding())
        local status=UIExpression.DvarString(nil,"unc_voice_status") or "Disabled"
        instruction:setText("Outside a lobby, hold "..binding().." to test the microphone.")
        statusLine:setText(status.." | Input level: "..math.floor(number("unc_voice_peak",0)).."%")
        framesLine:setText("PTT: "..(number("unc_voice_ptt",0)~=0 and "HELD" or "RELEASED").." | Routes: "..number("unc_voice_routes",0)..
            " | Sent frames: "..number("unc_voice_tx_frames",0).." | Received frames: "..number("unc_voice_rx_frames",0))
        meterFill:setLeftRight(true,false,0,3*math.max(0,math.min(100,number("unc_voice_peak",0))))
        return true
    end
    local function cycleDevice(output,key)
        local count=T6Index.VoiceDeviceCount(output)
        local selected=number(key,-1)+1
        if selected>=count then selected=-1 end
        Engine.SetDvar(key,selected);return refresh()
    end
    menu.enabled=action("VOICE CHAT",function()
        local value=enabled() and 0 or 1
        if value==1 then Engine.SetDvar("cl_voice",1) end
        Engine.SetDvar("unc_voice_p2p",value);return refresh()
    end)
    menu.mode=action("MIC MODE",function()
        Engine.SetDvar("unc_voice_open_mic",number("unc_voice_open_mic",0)==0 and 1 or 0);return refresh()
    end)
    menu.microphone=action("MICROPHONE",function() return cycleDevice(0,"unc_voice_mic_device") end)
    menu.output=action("PLAYBACK",function() return cycleDevice(1,"unc_voice_output_device") end)
    menu.gain=action("MIC GAIN",function()
        local gain=number("unc_voice_mic_gain",1)+0.25
        Engine.SetDvar("unc_voice_mic_gain",gain>2 and 0 or gain);return refresh()
    end)
    menu.volume=action("PLAYBACK VOLUME",function()
        local volume=number("unc_voice_output_volume",1)+0.1
        Engine.SetDvar("unc_voice_output_volume",volume>1.001 and 0 or volume);return refresh()
    end)
    menu.ptt=action("PUSH TO TALK",function()
        menu.binding=true;Engine.BindCommand(controller,"+talk",0);return refresh()
    end)
    -- Vertical-list text keeps the native font at one normal line per element.
    menu.buttonList:addSpacer(10)
    instruction=popupText(menu.buttonList,0,false)
    statusLine=popupText(menu.buttonList,0,false)
    framesLine=popupText(menu.buttonList,0,false)
    local meter=LUI.UIElement.new()
    meter:setLeftRight(true,false,0,300);meter:setTopBottom(true,false,0,8)
    local meterBack=LUI.UIImage.new()
    meterBack:setLeftRight(true,true,0,0);meterBack:setTopBottom(true,true,0,0)
    meterBack:setRGB(0.2,0.2,0.2);meter:addElement(meterBack)
    meterFill=LUI.UIImage.new()
    meterFill:setTopBottom(true,true,0,0);meterFill:setRGB(0.2,0.8,0.3);meter:addElement(meterFill)
    menu.buttonList:addElement(meter)
    menu:registerEventHandler("key_bound",function() menu.binding=false;return refresh() end)
    menu:registerEventHandler("unc_voice_refresh",refresh)
    local timer=LUI.UITimer.new(250,"unc_voice_refresh",false,menu)
    menu:addElement(timer)
    menu:registerEventHandler("close_tab",function()
        timer:close();menu.binding=false;Engine.SetDvar("unc_voice_options_test",0);return true
    end)
    refresh();return menu
end

-- NOT RETAIL (2026-12-14): o nivel e o icone do rank do proprio jogador na linha do lobby. A linha
-- stock so' revela os dois quando a sessao UNC/matchmaking existe (`uncLobbyKind()~=0 or
-- matchmakingSession()`), entao no lobby local a linha saia sem nada (a captura com "1 Player (18
-- Max)" e "JFlol [PC]" sem nivel). O nivel vem do perfil (Engine.GetPlayerStats, com a escada
-- gained como reserva) e o icone da mesma `CoD.rankIconTable` do Barracks.
IX.drawUncSelfRank = function(row, level, prestige, stockIcon)
	level = tonumber(level)
	if row == nil or level == nil or level < 1 then return end
	if row.rankNumber == nil then
		local font = CoD.PlayerListRow.Font
		local height = CoD.textSize[font]
		row.rankNumber = LUI.UIText.new()
		row.rankNumber:setLeftRight(true, false, 5, 30)
		row.rankNumber:setTopBottom(false, false, -height / 2, height / 2)
		row.rankNumber:setFont(CoD.fonts[font])
		row:addElement(row.rankNumber)
	end
	row.rankNumber:setText(tostring(math.floor(level)))
	row.rankNumber:setAlpha(1)
	prestige = tonumber(prestige) or 0
	local material = nil
	if CoD.rankIconTable ~= nil and UIExpression ~= nil and type(UIExpression.TableLookup) == "function" then
		local ok, value = pcall(UIExpression.TableLookup, nil, CoD.rankIconTable, 0, level - 1, prestige + 1)
		if ok and type(value) == "string" and value ~= "" then material = materialOrNil(value) end
	end
	if material == nil then
		if stockIcon and row.rankIcon ~= nil then
			pcall(function() row.rankIcon:setAlpha(1) end)
		end
		return
	end
	if row.rankIcon == nil or type(row.rankIcon) ~= "table" or type(row.rankIcon.setImage) ~= "function" then
		local icon = LUI.UIImage.new()
		icon:setLeftRight(true, false, 5, 27)
		icon:setTopBottom(false, false, -11, 11)
		row:addElement(icon)
		row.rankIcon = icon
		-- Com o icone a' esquerda o numero anda para a direita dele.
		row.rankNumber:setLeftRight(true, false, 32, 60)
	end
	pcall(function() row.rankIcon:setImage(material) end)
	pcall(function() row.rankIcon:setAlpha(1) end)
end

if CoD.PlayerListRow and CoD.PlayerListRow.CreateRow then
	local createRow=CoD.PlayerListRow.CreateRow
	CoD.PlayerListRow.CreateRow=function(controller,data,...)
		local row=createRow(controller,data,...)
		if not CoD.isZombie and row and data and data.xuid and (uncLobbyKind()~=0 or matchmakingSession()) then
			-- The stock System Link row reserves room for rank but waits for
			-- online player info before revealing the number.
			local level=tonumber(data.rank)
			if data.isLocal==1 and data.controller==0 and T6Index.Progress then
				level=T6Index.Progress() or level
			end
			if level and level>=1 then
				local prestige = tonumber(data.prestige) or 0
				if data.isLocal==1 and data.controller==0 then
					local _, localPrestige = IX.profileLevel(nil, true)
					prestige = tonumber(localPrestige) or prestige
				end
				IX.drawUncSelfRank(row, level, prestige, data.rankIcon ~= nil)
				if UIExpression.DvarString(nil,"unc_test_lobby_ranks")=="1" and row.rankNumber and row.rankNumber:getParent()==row then
					log("UNC lobby rank local="..tostring(data.isLocal).." level="..tostring(level))
				end
			end
		end
		-- A linha do proprio jogador fora da sessao UNC (lobby local/System Link).
		if not CoD.isZombie and row and data and data.isLocal==1 and data.controller==0 and row.rankNumber==nil then
			local level, prestige = IX.profileLevel(nil, true)
			IX.drawUncSelfRank(row, level, prestige, data.rankIcon ~= nil)
		end
		if CoD.isZombie and uncLobbyKind()~=0 and data and data.xuid and row then
			-- System Link hides the retail ready bubble. Restore its materials in
			-- the reserved left margin for UNC without changing names or clan tags.
			-- READYSELF-20261215: a propria linha tambem mostra o balao; o nivel que JF desenhava ali
			-- (2026-12-11) saiu.
			if not row.isReady then
				row.isReady=LUI.UIImage.new()
				row.isReady:setLeftRight(true,false,5,27)
				row.isReady:setTopBottom(false,false,-CoD.textSize[CoD.PlayerListRow.Font]/2,CoD.textSize[CoD.PlayerListRow.Font]/2)
				row:addElement(row.isReady)
			end
			local function updateReady()
				local found,ready=T6Index.Player(data.xuid)
				row.isReady:setImage(RegisterMaterial(ready and "menu_lobby_ready" or "menu_lobby_not_ready"))
				row.isReady:setAlpha(found and 1 or 0)
				return true
			end
			row:registerEventHandler("unc_player_ready_tick",updateReady)
			row:addElement(LUI.UITimer.new(250,"unc_player_ready_tick",false,row))
			updateReady()
		end
		return row
	end
end

local function addUncLobbyStatus(menu,controller)
	local status=LUI.UIText.new()
	status:setLeftRight(false,false,-240,240)
	status:setTopBottom(true,false,CoD.Menu.TitleHeight-25,CoD.Menu.TitleHeight-5)
	status:setFont(CoD.fonts.Default);status:setAlignment(LUI.Alignment.Center)
	menu:addElement(status)
	local function update()
		local phase,ready,total=T6Index.LobbyStatus()
		status:setText((phaseText[phase] or "In lobby")..(CoD.isZombie and (" | "..ready.."/"..total.." ready") or ""))
		return true
	end
	menu:registerEventHandler("unc_status_tick",update)
	menu:addElement(LUI.UITimer.new(250,"unc_status_tick",false,menu));update()
end

-- Controllers: Right from the lobby's buttons to its players, Left back. Online lobbies get there by
-- sliding their panels; retail's System Link lobby, which the UNC lobby is, turns the sliding off
-- (PrivateLocalGameLobby.New: setSlidingAllowed), so here the focus moves between the two panes in
-- place (LobbyPanes: ButtonPaneSetFocus, LobbyPaneSetFocus). Looked up on every press: the lobby
-- rebuilds its button pane.
local function addUncLobbyNavigation(menu)
	if CoD.LobbyPlayerLists == nil or CoD.LobbyPlayerLists.SetFocus == nil or CoD.Menu.GamepadButton == nil then return end
	local function panes(m)
		local panels = m.panelManager and m.panelManager.panels
		local buttons = panels and panels.buttonPane and panels.buttonPane.body and panels.buttonPane.body.buttonList
		local players = panels and panels.lobbyPane and panels.lobbyPane.body and panels.lobbyPane.body.lobbyList
		return buttons, players
	end
	local native = CoD.Menu.GamepadButton
	menu:registerEventHandler("gamepad_button", function(m, event)
		if event.down and not event.buttonRepeat and event.qualifier ~= "mwheel" then
			local buttons, players = panes(m)
			if buttons ~= nil and players ~= nil then
				if event.button == "right" and not m.uncOnPlayers then
					buttons:processEvent({name = "lose_focus", controller = event.controller})
					CoD.LobbyPlayerLists.SetFocus(players)
					m.uncOnPlayers = true
					return true
				elseif event.button == "left" and m.uncOnPlayers then
					players:processEvent({name = "lose_focus", controller = event.controller})
					buttons:processEvent({name = "gain_focus", controller = event.controller})
					m.uncOnPlayers = nil
					return true
				end
			end
		end
		return native(m, event)
	end)
	-- Back from a popup opened on a player (PLAYER ACTIONS): the focus returns to the players.
	local nativeOcclusion = CoD.Menu.OcclusionChange
	if nativeOcclusion ~= nil then
		menu:registerEventHandler("occlusion_change", function(m, event)
			local result = nativeOcclusion(m, event)
			if not (event.occluded == true or event.occluded == 1) and m.uncOnPlayers then
				local _, players = panes(m)
				if players ~= nil then CoD.LobbyPlayerLists.SetFocus(players) end
			end
			return result
		end)
	end
end

-- The Zombies lobby globe turns to the current map from the frontend's map table. A mod map
-- (zm_octagonal) is not in the stock table once the match is over and its zones are unloaded,
-- and the globe's arithmetic on the missing entry ("nil * number") failed the whole lobby
-- (UI Error 52714 / 86), UNC or local. Each globe function now only logs its failure; the
-- globe stays put.
local function globeResult(name, ok, ...)
	if not ok then
		log("GameGlobeZombie." .. name .. ": " .. tostring((...)))
		return nil
	end
	return ...
end

local function guardGameGlobe()
	local globe = CoD.GameGlobeZombie
	if globe == nil or globe.uncGuarded then return end
	globe.uncGuarded = true
	for name, fn in pairs(globe) do
		if type(fn) == "function" then
			globe[name] = function(...) return globeResult(name, pcall(fn, ...)) end
		end
	end
end

local createLobby = LUI.createMenu.PrivateLocalGameLobby
if createLobby ~= nil then
	LUI.createMenu.PrivateLocalGameLobby = function(controller, ...)
		guardGameGlobe()
        local playlist=matchmakingSession()
        if playlist and LUI.createMenu.PublicGameLobby then
            if CoD.isZombie then
                Engine.SetDvar("party_readyPercentRequired",0.51)
                CoD.PlaylistCategoryFilter="player"
            end
            local menu=LUI.createMenu.PublicGameLobby(controller,...)
            if IX.bindMatchmakingBack then IX.bindMatchmakingBack(menu) end
            if not CoD.isZombie then
                menu:registerEventHandler("open_menu", function(m, event)
                    -- System Link's native lobby ID resolves to this public matchmaking menu.
                    -- Party state can repeat the request while the report is still open.
                    if event.menuName == "PrivateLocalGameLobby" and matchmakingSession() then return true end
                    return CoD.Lobby.OpenMenu(m, event)
                end)
            end
            -- Sample the attached pane on the existing cold-start selftest routes.
            local testMode=UIExpression.DvarString(nil,"ui_unc_selftest")
            if testMode=="6" or testMode=="8" then
                menu:registerEventHandler("unc_test_lobby_controls",function(m)
                    local body=m.buttonPane and m.buttonPane.body
                    local voter=body and body.mapVoter
                    local mapButton=body and (body.changePlaylistButton or body.changeMapButton)
                    log("selftest: matchmaking controls friends="..tostring(m.friendsButton~=nil)
                        .." map="..tostring(mapButton and mapButton:getParent()~=nil or false)
                        .." previous="..tostring(voter and voter.previousMap)
                        .." next="..tostring(voter and voter.nextMap)
                        .." inputDisabled="..tostring(voter and voter.m_inputDisabled))
                    return true
                end)
                for _,delay in ipairs({1000,4000,8000}) do
                    menu:addElement(LUI.UITimer.new(delay,"unc_test_lobby_controls",true,menu))
                end
            end
            log("Matchmaking public lobby opened: "..playlist.id)
            return menu
        end
		if uncLobbyKind() == 0 then return createLobby(controller, ...) end
		local localize = Engine.Localize
		Engine.Localize = function(key, ...)
			if key == "PLATFORM_SYSTEM_LINK_CAPS" then return "UNC LOBBY" end
			return localize(key, ...)
		end
		local ok, menu = pcall(createLobby, controller, ...)
		Engine.Localize = localize
		if not ok then error(menu) end
		addUncLobbyStatus(menu,controller)
		local navOk, navErr = pcall(addUncLobbyNavigation, menu)
		if not navOk then log("UNC LOBBY navigation: " .. tostring(navErr)) end
		return menu
	end
end

local function addLobbySettingsButton(lobby)
	if lobby == nil or lobby.body == nil or lobby.body.buttonList == nil or uncLobbyKind() == 0 then return end
	if CoD.isZombie then
		-- NOT RETAIL (2026-12-15): ToeKnee's READY UP is back (JF removed it on 2026-12-12; reverted at the
		-- user's request). The host needs a majority ready again (cl_party_frame.cpp).
		local readyButton=lobby.body.buttonList:addButton("READY UP")
		lobby.body.uncReadyButton=readyButton
		local list=lobby.body.buttonList
		local start=lobby.body.startMatchButton
		local first=list:getFirstChild()
		if uncLobbyKind()==2 and first and first~=readyButton then
			-- Retail gives the first focusable item initial focus when opening the pane.
			readyButton:close();readyButton:addElementBefore(first)
		elseif start and start:getParent()==list then
			readyButton:close();readyButton:addElementAfter(start)
		elseif first and first~=readyButton then
			readyButton:close();readyButton:addElementBefore(first)
		end
		if list.setLayoutCached then list:setLayoutCached(false) end
		if LUI.UIVerticalList and LUI.UIVerticalList.UpdateNavigation then LUI.UIVerticalList.UpdateNavigation(list) end
		readyButton.hintText="Let the host know you are ready to play. The host can start at any time. Select again to unready."
		readyButton:registerEventHandler("button_action",function() T6Index.ToggleReady();return true end)
		-- Only the match phase below enables or disables READY UP: the lobby's own button
		-- updates gray out the non-host's buttons, this one included.
		local enableReady,disableReady=readyButton.enable,readyButton.disable
		readyButton.enable=function() end
		readyButton.disable=function() end
		local lastPhase
		local function update()
			local phase,ready,total,mine=T6Index.LobbyStatus()
			setLabel(readyButton,mine and "UNREADY" or "READY UP")
			if phase=="start" then disableReady(readyButton) else enableReady(readyButton) end
			if phase~=lastPhase then log("UNC READY: phase "..tostring(phase).." ready "..tostring(ready).."/"..tostring(total));lastPhase=phase end
			return true
		end
		readyButton:registerEventHandler("unc_ready_tick",update)
		readyButton:addElement(LUI.UITimer.new(250,"unc_ready_tick",false,readyButton));update()
		if uncLobbyKind()==2 then
			-- PopulateButtons may run after the pane already gained focus. Select once
			-- here too; the ready-status timer must never steal the user's selection.
			list:processEvent({name="lose_focus"})
			readyButton:processEvent({name="gain_focus"})
		end
		-- No UNC LOBBY SETTINGS in Zombies, as JF had it (his 2026-12-12 return also skipped it).
		return
	end
	if uncLobbyKind()~=1 then return end
	if lobby.panelManager ~= nil and CoD.PrivateGameLobby ~= nil and CoD.PrivateGameLobby.IsHost ~= nil then
		local ok, host = pcall(CoD.PrivateGameLobby.IsHost, lobby, lobby.panelManager.m_ownerController)
		if ok and host == false then return end
	end
	local button = lobby.body.buttonList:addButton("UNC LOBBY SETTINGS")
	button.hintText = "This lobby's name on the SERVER BROWSER, and whether joining needs a PIN."
	button:registerEventHandler("button_action", function(element, event)
		-- the lobby table is not the menu: the first parent that opens popups is
		local menu = element
		while menu ~= nil and menu.openPopup == nil do menu = menu:getParent() end
		if menu ~= nil then
			IX.setup = {host = false}
			menu:openPopup(setupIdentity, event.controller)
		end
		return true
	end)
end

if CoD.PrivateLocalGameLobby ~= nil and CoD.PrivateLocalGameLobby.PopulateButtons ~= nil then
	local populate = CoD.PrivateLocalGameLobby.PopulateButtons
	CoD.PrivateLocalGameLobby.PopulateButtons = function(self, ...)
		populate(self, ...)
		local ok, err = pcall(addLobbySettingsButton, self)
		if not ok then log("UNC LOBBY SETTINGS: " .. tostring(err)) end
	end
end
-- Developer smoke test 2: run the actual HOST LOBBY route, then inspect it before any map starts.
if UIExpression.DvarString(nil, "ui_unc_selftest") == "2" or UIExpression.DvarString(nil, "ui_unc_selftest") == "3" then
	for _, menuName in ipairs({"PrivateLocalGameLobby", "SelectMapZM"}) do
		local create = LUI.createMenu[menuName]
		if create ~= nil then
			LUI.createMenu[menuName] = function(controller, ...)
				local menu = create(controller, ...)
				menu:registerEventHandler("unc_host_selftest", function()
					if UIExpression.DvarString(nil,"ui_unc_selftest")=="3" then
						if menuName=="SelectMapZM" then
							local nextMenu=menu:openMenu("PrivateLocalGameLobby",controller)
							if CoD.GameGlobeZombie and CoD.GameGlobeZombie.gameGlobe then CoD.GameGlobeZombie.gameGlobe.currentMenu=nextMenu end
							menu:close();return true
						end
						local phase,ready,total,mine,canStart=T6Index.LobbyStatus()
						log("selftest: QOL phase="..phase.." ready="..ready.."/"..total.." zombies="..tostring(CoD.isZombie).." start="..tostring(canStart))
						local body=menu.buttonPane and menu.buttonPane.body
						log("selftest: QOL ready button="..tostring(body and body.uncReadyButton~=nil))
						if CoD.isZombie then
							local toggled=T6Index.ToggleReady()
							local _,r,t,mineAfter,allowed=T6Index.LobbyStatus()
							log("selftest: QOL toggle="..tostring(toggled).." ready="..r.."/"..t.." mine="..tostring(mineAfter).." start="..tostring(allowed))
							if toggled then T6Index.ToggleReady() end
						end
						local members=Engine.GetPlayersInLobby()
						local id=members and members[1] and members[1].xuid
						local found,_,kick=T6Index.Player(id)
						log("selftest: QOL self found="..tostring(found).." kick="..tostring(kick))
						CoD.FriendPopup.SelectedPlayerXuid=id
						CoD.FriendPopup.SelectedPlayerName="Local player"
						local actions=menu:openPopup(playerActionsIdentity,controller)
						log("selftest: QOL player actions="..tostring(actions~=nil))
						if actions then actions:processEvent({name="button_prompt_back",controller=controller}) end
					end
					log("selftest: hosted lobby kind=" .. tostring(uncLobbyKind()) ..
						" serverRunning=" .. tostring(UIExpression.DvarInt(nil, "sv_running")))
					Engine.Exec(controller, "indexstatus\n")
					log("selftest: done")
					return true
				end)
				menu:addElement(LUI.UITimer.new(10000, "unc_host_selftest", true, menu))
				return menu
			end
		end
	end
end
log("SERVER BROWSER installed (" .. (IX.widgetReady and "Wii U browser widget" or "simple list") .. ")")

-- Append inside pc_index_browser.lua's existing scope after its menu wrappers.
-- This uses the stock Zombies globe and mode flyout; no replacement globe or playlist UI.
if CoD.isZombie then
    require("T6.Zombie.SelectMapZombie")
    require("T6.Zombie.SelectStartLocZombie")

    IX.zombieMatchmakingEligible = function(server, choice)
        return server.matchmaking == "zm" and server.map == choice.map
            and server.mode == choice.mode and server.location == choice.location
            and server.group == choice.group and not server.lock
            and (server.mod or "") == "" and not server.modded
            and server.maxplayers > 0 and server.count < server.maxplayers
            and (server.state == "lobby" or server.state == "match")
    end

    IX.openZombieMatchmaking = function(menu, controller)
        if indexer() == "" then log("Find Match: no server indexer is configured."); return end
        local target = IX.onlineLobby or menu or mainMenu
        if not target or not CoD.MainMenu or not CoD.MainMenu.OpenSystemLinkLobby then return end
        IX.zombieMatchmakingSelecting = true
        IX.zombieMatchmakingSelection = nil
        Engine.SetDvar("net_matchmaking_playlist", "")
        Engine.ExecNow(controller, "set net_index_menuhost 0\n")
        -- MainLobby stores its list in the pane; retail's MainMenu handler saves this field.
        if not target.buttonList then target.buttonList = {saveState = function() end} end
        -- NOT RETAIL (2026-12-16): o globo do lobby e' um elemento proprio do MainLobby, entao
        -- sumia junto com ele ao abrir SelectMapZM, enquanto o globo stock (antes com alpha 0)
        -- aparecia no centro. Aqui o globo stock assume o mesmo canto e a mesma rotacao do globo
        -- do lobby e a transicao stock MoveToCenter leva esse globo ate o centro.
        local G = CoD.GameGlobeZombie
        local stock = G and G.gameGlobe
        local custom = target.uncGlobe
        if stock ~= nil and custom ~= nil then
            pcall(function()
                stock:completeAnimation()
                stock:setAlpha(1)
                local cr = G.CornerRadius or 360
                stock:setLeftRight(false, false, -450 - cr, -450 + cr)
                stock:setTopBottom(false, false, 100 - cr, 100 + cr)
                stock:setShaderVector(2, custom.tilt or G.ShaderVector2X or 0.523599,
                    custom.spin or G.ShaderVector2YMin or 0, custom.roll or G.ShaderVector2Z or 0.410152, 0)
            end)
        end
        local ok, problem = pcall(CoD.MainMenu.OpenSystemLinkLobby, target,
            {name = "open_system_link_lobby", controller = controller, t6rCreate = true, t6rUnc = true})
        if not ok then
            IX.zombieMatchmakingSelecting = false
            if custom ~= nil then pcall(function() custom:setAlpha(1) end) end
            if stock ~= nil then pcall(function() stock:setAlpha(0) end) end
            Engine.ExecNow(controller, "set net_index_menuhost 0\nxstopallparties\n")
            log("Find Match globe: " .. tostring(problem))
        else
            if custom ~= nil then pcall(function() custom:setAlpha(0) end) end
            if stock ~= nil and G ~= nil and type(G.MoveToCenter) == "function" then
                local moved, moveErr = pcall(G.MoveToCenter, controller)
                if not moved then log("Find Match globe move: " .. tostring(moveErr)) end
            end
        end
    end

    local stockGlobeBack = CoD.SelectMapZombie.BackButton
    if stockGlobeBack then
        CoD.SelectMapZombie.BackButton = function(menu, event)
            if IX.zombieMatchmakingSelecting then
                local c = (event and event.controller) or (menu and menu.m_ownerController) or 0
                local G = CoD.GameGlobeZombie
                if G ~= nil and G.gameGlobe ~= nil and G.gameGlobe.isAnimating then return true end
                if event ~= nil and menu ~= nil and menu.m_ownerController ~= nil and
                    menu.m_ownerController ~= event.controller then return true end
                if menu ~= nil and menu.m_inputDisabled then return true end
                IX.zombieMatchmakingSelecting = false
                IX.zombieMatchmakingSelection = nil
                Engine.SetDvar("ui_unc_zm_search", 0)
                if menu ~= nil then
                    if menu.newIconLeft then pcall(function() menu.newIconLeft:close() end) end
                    if menu.newIconRight then pcall(function() menu.newIconRight:close() end) end
                    pcall(CoD.SelectMapZombie.HideMapInfo, menu)
                    pcall(CoD.GameMoonZombie.Reset)
                    -- Stock LeavePlayerMatchLobby: volta para o MainLobby em vez de encerrar a
                    -- party e cair no menu principal. O globo stock faz a volta ate o canto.
                    if G ~= nil and G.gameGlobe ~= nil then
                        IX.globeFromSelection = true
                        pcall(function()
                            G.gameGlobe.skipOpenMenuWhenAnimFinishs = nil
                            G.MoveToCorner(c)
                        end)
                    end
                    pcall(CoD.resetGameModes)
                    -- NOT RETAIL (2026-12-16): nao usar SwitchToMainLobby aqui. Ele liga o modo
                    -- online (SessionModeSetOnlineGame) e, com a party ainda ativa, a criacao do
                    -- MainLobby chamava Engine.PartyIsPostGame (nao transcrito) e derrubava a UI.
                    -- enterUncSession devolve o estado de sistema-link que o lobby ONLINE usa.
                    if type(enterUncSession) == "function" then
                        pcall(enterUncSession)
                    end
                    pcall(function() menu:setPreviousMenu("MainLobby") end)
                end
                return true
            end
            IX.zombieMatchmakingSelecting = false
            IX.zombieMatchmakingSelection = nil
            return stockGlobeBack(menu, event)
        end
    end

    local stockGameTypeSelected = CoD.SelectStartLocZombie.GameTypeSelected
    CoD.SelectStartLocZombie.GameTypeSelected = function(menu, event)
        if not IX.zombieMatchmakingSelecting then return stockGameTypeSelected(menu, event) end
        local rules = CoD.Zombie.GameTypeGroups[event.ref]
        local previousMode = UIExpression.DvarString(nil, "ui_gametype")
        if not rules or not event.group or not menu.selectedMapStartLocation then return true end
        -- The stock GameTypeSelected pre-lobby setup. SetUIMapName preserves stock
        -- Transit/Grief/Turned map variants instead of guessing from the globe's label.
        Engine.Exec(event.controller, "resetCustomGametype")
        Engine.SetGametype(event.ref)
        Engine.SetDvar("ui_gametype", event.ref)
        Engine.SetDvar("ui_zm_gamemodegroup", event.group)
        Engine.SetDvar("ui_zm_mapstartlocation", menu.selectedMapStartLocation)
        Engine.Exec(event.controller, "xupdatepartystate")
        Engine.SetProfileVar(event.controller, CoD.profileKey_gametype, event.ref)
        Engine.PartyHostClearUIState()
        Engine.CommitProfileChanges(menu.m_ownerController)
        CoD.SelectStartLocZombie.SetUIMapName(menu, event)
        if previousMode ~= event.ref then Engine.PartyHostReassignTeams() end
        Engine.PartySetMaxPlayerCount(rules.maxPlayers)
        Dvar.party_maxplayers_systemlink:set(rules.maxPlayers)
        Dvar.party_maxlocalplayers_systemlink:set(rules.maxLocalPlayers)
        IX.zombieMatchmakingSelection = {
            menu = menu, map = UIExpression.DvarString(nil, "ui_mapname"),
            mode = event.ref, location = menu.selectedMapStartLocation, group = event.group,
            controller = event.controller
        }
        menu:openPopup("UNCZombieMatchmakingSearch", event.controller)
        return true
    end

    LUI.createMenu.UNCZombieMatchmakingSearch = function(controller)
        local choice = IX.zombieMatchmakingSelection
        local menu = newPopup("UNCZombieMatchmakingSearch", controller, "UNC / FIND MATCH", 0, contentHeight(3, 0))
        local note = popupText(menu, CoD.textSize.Big + 10, false)
        if not choice then note:setText("Choose a map and game mode first."); return menu end
        note:setText("Searching for an available Zombies lobby or match...")
        -- A marca `ui_unc_zm_search` segura o inicio do lobby local so' durante o Find Match. Toda
        -- saida da busca a desliga, para hospedar voltar a funcionar depois de sair de uma partida.
        Engine.SetDvar("ui_unc_zm_search", 1)
        local generation = T6Index.Status()
        local elapsed, finished = 0, false
        local candidates, attempt, attempting, attemptStart = {}, 0, false, 0
        T6Index.ClearJoinText()
        Engine.Exec(controller, "servers quiet")
        menu:registerEventHandler("button_prompt_back", function(m, event)
            finished = true
            Engine.SetDvar("ui_unc_zm_search", 0)
            if attempting then pcall(T6Index.CancelJoin) end
            return closePopup(m, event.controller or controller)
        end)
        -- So' cria o proprio lobby quando nenhum lobby do mapa/modo respondeu. Enquanto a busca
        -- e o join correm, o lobby local fica desarmado (net_index_menuhost 0).
        local function hostNow()
            finished = true
            Engine.SetDvar("ui_unc_zm_search", 0)
            note:setText("No lobby answered. Creating a Zombies lobby...")
            log("Find Match zm: no available session; hosting")
            IX.zombieMatchmakingSelecting = false
            T6Index.MatchmakingConfig("") -- new session; Zombies uses no MP roster revision
            Engine.SetDvar("net_matchmaking_playlist", "zm")
            Engine.SetDvar("net_index_pin", "")
            Engine.ExecNow(controller, "set net_index_menuhost 1\n")
            -- The party is already created by the stock globe path. Open its
            -- selected lobby directly; reopening OpenSystemLinkLobby loses the choice.
            local ok,lobby = pcall(choice.menu.openMenu,choice.menu,"PrivateLocalGameLobby",controller)
            if not ok or not lobby then
                Engine.SetDvar("net_matchmaking_playlist","")
                Engine.SetDvar("net_index_menuhost",0)
                IX.zombieMatchmakingSelecting=true
                log("Zombies matchmaking lobby creation failed: "..tostring(lobby))
                note:setText("Could not open the Zombies lobby. Go back and retry.")
                return
            end
            log("Find Match zm: lobby opened")
            closePopup(menu,controller)
            if lobby then lobby:setPreviousMenu("MainMenu") end
            Engine.Exec(choice.menu.partyHostcontroller or controller, "xsessionupdate")
            choice.menu:close()
        end
        		-- O inverso do hostNow: o join deu certo no lobby de outro host. O motor so' troca para a tela
		-- do lobby (PartyClient_SwitchLobbiesIfNeeded, menu 0x14) quando ela ja' nao esta' aberta; vindo
		-- do globo a pilha ainda tem as telas locais do FIND MATCH e o lobby do host nao aparecia.
		-- Abre o mesmo lobby que o host abriria, agora com o estado que veio do host.
		local function openJoinedLobby()
			local ok,lobby = pcall(choice.menu.openMenu,choice.menu,"PrivateLocalGameLobby",controller)
			if not ok or not lobby then
				log("Find Match zm: entered the host's lobby, but the lobby menu did not open: "..tostring(lobby))
				closePopup(menu,controller)
				return
			end
			log("Find Match zm: joined; lobby opened")
			closePopup(menu,controller)
			if lobby.setPreviousMenu then lobby:setPreviousMenu("MainMenu") end
			choice.menu:close()
		end
		-- The next lobby of the search order: the closest ping first, then the fuller lobby.
		-- A join that does not answer is cancelled and the search moves on.
		local function tryNext()
            while attempt < #candidates do
                attempt = attempt + 1
                local s = candidates[attempt]
                T6Index.ClearJoinText()
                T6Index.MatchmakingConfig("") -- new session; Zombies uses no MP roster revision
                log("Find Match zm: joining "..s.id.." (ping "..tostring(s.ping)..")")
                note:setText("Joining "..string.sub(s.host or "",1,24).." ("..s.count.."/"..s.maxplayers..") ...")
                Engine.ExecNow(controller, "set net_index_menuhost 0\n")
                attempting = true
                attemptStart = elapsed
                joinLobby(choice.menu, controller, s)
                return true
            end
            attempting = false
            return false
        end
        menu:registerEventHandler("unc_zombie_matchmaking_search", function(m)
            if finished then return true end
            elapsed = elapsed + 250
            if attempting then
                local outcome = joinOutcome(T6Index.JoinText() or "")
                				if outcome == "ok" then
					finished = true
					Engine.SetDvar("ui_unc_zm_search", 0)
					IX.zombieMatchmakingSelecting = false
					openJoinedLobby()
					return true
				end
                -- A join still on its way is not a failure until this attempt's time is up.
                local stalled = elapsed - attemptStart >= 30000
                if outcome == "fail" or stalled then
                    local text = T6Index.JoinText() or ""
                    if stalled then pcall(T6Index.CancelJoin) end
                    log("Find Match zm: "..(text ~= "" and text or "no answer").."; trying the next lobby")
                    if tryNext() then return true end
                    hostNow()
                end
                return true
            end
            local gen, busy, message = T6Index.Status()
            if busy or gen == generation then
                if elapsed >= 20000 then
                    finished = true
                    Engine.SetDvar("ui_unc_zm_search", 0)
                    log("Find Match zm: search timed out (busy=" .. tostring(busy) .. ")")
                    note:setText("Search did not complete. Go back and retry.")
                end
                return true
            end
            if message and message ~= "" then
                finished = true
                Engine.SetDvar("ui_unc_zm_search", 0)
                log("Find Match zm: search failed: " .. message)
                note:setText(message)
                return true
            end
            -- Every lobby of this map/mode with room, lowest ping first (an unmeasured ping last).
            candidates = {}
            for _, server in ipairs(snapshot()) do
                if IX.zombieMatchmakingEligible(server, choice) then candidates[#candidates+1] = server end
            end
            table.sort(candidates, function(a,b)
                local pa,pb = a.ping>=0 and a.ping or 100000, b.ping>=0 and b.ping or 100000
                if pa ~= pb then return pa < pb end
                if a.count ~= b.count then return a.count > b.count end
                return (a.token or 0) < (b.token or 0)
            end)
            if tryNext() then return true end
            hostNow()
            return true
        end)
        menu:addElement(LUI.UITimer.new(250, "unc_zombie_matchmaking_search", false, menu))
        return menu
    end
end

-- NOT RETAIL (2026-12-14): preco e compra dos itens de classe com unlock token.
-- O icone de token do quadrado e' desenhado por CoD.CAC.SetTokenIcon(tile, material): o numero do
-- preco entra no mesmo tile, na mesma linha do icone (icone em left 5..37 e bottom -60..-28, entao
-- o numero vai de left 40 a 140). O aviso de compra ja' tem a linha "N Unlock Tokens" do stock;
-- essa linha passa a mostrar o preco, no mesmo lugar e com o icone alinhado pelo mesmo codigo.
-- A compra continua sendo conferida em Engine.PurchaseItem (pool >= preco, nunca saldo negativo).
do
    local patched = false
    local priceLogs = 0
    local lastItem = nil      -- ultimo item citado por uma expressao do jogo (custo, imagem, nome)
    local popupWidget = nil   -- aviso de compra aberto
    local install = nil       -- IX.cacPatch, chamado pelas expressoes do item
    local priced = {}         -- quadrados que ja' tem numero, para tirar o preco depois da compra
    local green = {0.35, 0.95, 0.35}
    local tileFields = {"itemIndex", "weaponItemIndex", "unlockItemIndex", "itemIdx", "itemId", "item"}

    -- O quadrado guarda o indice do item num campo que muda de tela para tela (grade, carrossel).
    -- Procura no elemento e nos pais; se nao achar, vale o ultimo item que o desenho citou.
    -- Devolve o item e a origem (para o log).
    local function findItem(element)
        local node = element
        for _ = 1, 6 do
            if node == nil or type(node) ~= "table" then break end
            for i = 1, #tileFields do
                local ok, value = pcall(function() return node[tileFields[i]] end)
                if ok and type(value) == "number" and value >= 0 and value < 256 then
                    return value, "tile"
                end
            end
            local ok, parent = pcall(function() return node:getParent() end)
            node = ok and parent or nil
        end
        if lastItem ~= nil then return lastItem, "last" end
        return nil, nil
    end

    -- Preco do item, ou nil quando o item nao custa token ou ja' foi comprado.
    local function priceOf(item)
        if type(item) ~= "number" then return nil end
        local ok, price = pcall(T6Index.ItemPrice, item)
        if not ok or type(price) ~= "number" or price <= 0 then return nil end
        if type(UIExpression.IsItemPurchased) == "function" then
            local okBought, bought = pcall(UIExpression.IsItemPurchased, nil, item)
            if okBought and bought ~= 0 and bought ~= false then return nil end
        end
        return price
    end

    -- Poe ou tira o numero do quadrado; devolve o preco quando desenhou.
    local function putPrice(element, item)
        if element == nil then return nil end
        local price = priceOf(item)
        local label = element.uncTokenPrice
        if price == nil then
            if label ~= nil then
                label:close()
                element.uncTokenPrice = nil
                element.uncTokenPriceText = nil
            end
            return nil
        end
        local text = tostring(price)
        if label == nil then
            label = LUI.UIText.new({left = 40, right = 140, top = -60, bottom = -28,
                leftAnchor = true, topAnchor = false, rightAnchor = false, bottomAnchor = true,
                font = CoD.fonts.Default})
            label:setRGB(green[1], green[2], green[3])
            label:setText(text)
            element:addElement(label)
            element.uncTokenPrice = label
            if #priced < 128 then priced[#priced + 1] = element end
        elseif element.uncTokenPriceText ~= text then
            label:setText(text)
        end
        element.uncTokenPriceText = text
        element.uncTokenItem = item
        return price
    end

    -- O menu nao redesenha o icone de um item comprado, entao o numero ficaria no quadrado. Depois
    -- da compra (e em cada leitura do rodape) os quadrados com numero sao conferidos de novo.
    IX.cacRefreshPrices = function()
        local keep = {}
        for i = 1, #priced do
            local element = priced[i]
            local ok, price = pcall(putPrice, element, element.uncTokenItem)
            if ok and price ~= nil then keep[#keep + 1] = element end
        end
        priced = keep
    end

    -- Texto da linha de tokens do aviso, no mesmo formato do stock ("13 Unlock Tokens").
    local function popupPriceText(price)
        if price == 1 then return Engine.Localize("MPUI_UNLOCK_TOKEN_AVAILABLE", price) end
        return Engine.Localize("MPUI_UNLOCK_TOKENS_AVAILABLE", price)
    end

    -- Troca o texto da linha de tokens do aviso pelo preco e reposiciona o icone do mesmo jeito
    -- que CoD.CAC.SetUnlockItemText faz no stock.
    local function setPopupPrice(widget, item)
        if widget == nil or widget.unlockTokenText == nil then return nil end
        local price = priceOf(item)
        if price == nil then return nil end
        if widget.uncTokenPriceItem ~= item then
            local text = popupPriceText(price)
            widget.unlockTokenText:setText(text)
            widget.unlockTokenText:setRGB(green[1], green[2], green[3])
            if widget.tokenImage ~= nil then
                local ok, _, _, width = pcall(GetTextDimensions, text, CoD.fonts.Default, CoD.textSize.Default)
                if ok and type(width) == "number" then
                    widget.tokenImage:setLeftRight(false, true, -width - 2 - 32, -width - 2)
                    widget:addElement(widget.tokenImage)
                end
            end
            widget.uncTokenPriceItem = item
        end
        return price
    end

    install = function()
        local cac = CoD ~= nil and CoD.CAC or nil
        if patched or type(cac) ~= "table" then return end
        if type(cac.CanAffordUnlocksForItemIndex) ~= "function" or
            type(cac.PurchaseItemIfPossible) ~= "function" then
            return
        end
        patched = true
        -- Numero ao lado do icone: o mesmo ponto que cria o icone de token do quadrado.
        if type(cac.SetTokenIcon) == "function" then
            local stockTokenIcon = cac.SetTokenIcon
            cac.SetTokenIcon = function(element, material)
                local icon = stockTokenIcon(element, material)
                local item, from = findItem(element)
                local price = putPrice(element, item)
                if price ~= nil and priceLogs < 4 then
                    priceLogs = priceLogs + 1
                    log("CAC BUY: price " .. tostring(price) .. " on item " .. tostring(item) ..
                        " (" .. tostring(from) .. ")")
                end
                return icon
            end
        end
        -- O aviso de compra e' aberto pelo proprio painel: guarda o widget do aviso.
        if CoD.Menu ~= nil and type(CoD.Menu.openPopup) == "function" and not IX.cacPopupHook then
            IX.cacPopupHook = true
            local stockOpenPopup = CoD.Menu.openPopup
            CoD.Menu.openPopup = function(self, name, ...)
                local popup = stockOpenPopup(self, name, ...)
                if type(name) == "string" and string.find(name, "Purchase") ~= nil then
                    popupWidget = popup
                end
                return popup
            end
        end
        -- O aviso escreve a linha de tokens depois de abrir; o preco entra depois do stock.
        if type(cac.SetUnlockItemText) == "function" and not IX.cacUnlockTextHook then
            IX.cacUnlockTextHook = true
            local stockUnlockText = cac.SetUnlockItemText
            cac.SetUnlockItemText = function(widget, controller, ...)
                stockUnlockText(widget, controller, ...)
                if widget ~= nil and widget == popupWidget then
                    local price = setPopupPrice(widget, IX.cacLastItem)
                    if price ~= nil then
                        log("CAC BUY: popup price " .. tostring(price) .. " item " ..
                            tostring(IX.cacLastItem))
                    end
                end
            end
        end
        -- O aviso passa o item de forma explicita aqui, depois de escrever o texto.
        if type(cac.SetItemMaterialForItemIndex) == "function" and not IX.cacPopupMaterialHook then
            IX.cacPopupMaterialHook = true
            local stockMaterial = cac.SetItemMaterialForItemIndex
            cac.SetItemMaterialForItemIndex = function(widget, item)
                stockMaterial(widget, item)
                if widget ~= nil and widget == popupWidget then setPopupPrice(widget, item) end
            end
        end
        local stockAfford = cac.CanAffordUnlocksForItemIndex
        cac.CanAffordUnlocksForItemIndex = function(controller, item)
            IX.cacLastItem = item
            local priceOk, price = pcall(T6Index.ItemPrice, item)
            local totalOk, total = pcall(T6Index.UnlockTokens)
            if not priceOk or not totalOk or type(price) ~= "number" or type(total) ~= "number" then
                return stockAfford(controller, item)
            end
            local ok = price > 0 and total >= price
            log("CAC BUY: item " .. tostring(item) .. " price " .. tostring(price) ..
                " pool " .. tostring(total) .. " -> " .. tostring(ok))
            return ok
        end
        -- Depois de comprar, o quadrado some com o preco; a grade e' montada de novo pelo menu.
        local stockPurchase = cac.PurchaseItemIfPossible
        cac.PurchaseItemIfPossible = function(self, controller, button)
            stockPurchase(self, controller, button)
            if IX.cacRefreshPrices ~= nil then IX.cacRefreshPrices() end
        end
        -- "Unlock" e "Unlock and Equip" chegam ao motor por aqui: confere os numeros depois.
        if type(Engine.PurchaseItem) == "function" and not IX.cacPurchaseHook then
            IX.cacPurchaseHook = true
            local stockPurchaseItem = Engine.PurchaseItem
            Engine.PurchaseItem = function(controller, item)
                local result = stockPurchaseItem(controller, item)
                if IX.cacRefreshPrices ~= nil then IX.cacRefreshPrices() end
                return result
            end
        end
        log("CAC BUY: patch installed")
    end
    IX.cacPatch = install

    -- O quadrado le' o custo, a imagem e o nome do item antes de pedir o icone de token: guarda o
    -- ultimo item citado e instala o patch na primeira leitura, que ja' acontece com CoD.CAC no ar.
    local exprNames = {"GetItemCost", "GetItemImage", "GetItemName", "GetItemGroup", "IsItemPurchased"}
    for i = 1, #exprNames do
        local name = exprNames[i]
        local stock = UIExpression[name]
        if type(stock) == "function" then
            UIExpression[name] = function(a, item, ...)
                local value = stock(a, item, ...)
                if type(item) == "number" and item >= 0 and item < 256 then lastItem = item end
                install()
                return value
            end
        end
    end
end

-- NOT RETAIL (2026-12-13): o "N Unlock Tokens" do rodape do Create a Class e de Scorestreaks.
-- O rodape le UIExpression.GetDStat(controller, "unlocks", 0) e recebe 0: `unlocks` e' a tabela dos
-- 20 contadores, e o indice escolhe um tipo, nao o total. Stock nao muda; este wrapper troca so' esse
-- stat pela soma (T6Index.UnlockTokens) e registra a troca no log.
do
    local stockGetDStat = UIExpression and UIExpression.GetDStat
    if type(stockGetDStat) == "function" then
        UIExpression.GetDStat = function(controller, stat, ...)
            local result = stockGetDStat(controller, stat, ...)
            local name = tostring(stat)
            if name == "unlocks" or name == "unlockTokens" then
                -- O rodape do Create a Class e de Scorestreaks le este stat. `unlocks` e' a tabela
                -- dos 20 contadores, nao um campo escalar, entao o GetDStat stock volta 0. A soma
                -- real vem de T6Index.UnlockTokens() (os mesmos 20 contadores do perfil earned).
                if T6Index ~= nil and T6Index.UnlockTokens ~= nil then
                    local ok, total = pcall(T6Index.UnlockTokens)
                    if ok and type(total) == "number" and total >= 0 then
                        log("TOKENS: footer stat '" .. name .. "': stock " .. tostring(result) ..
                            " -> " .. tostring(math.floor(total)))
                        if IX.cacPatch ~= nil then IX.cacPatch() end
                        if IX.cacRefreshPrices ~= nil then IX.cacRefreshPrices() end
                        return math.floor(total)
                    end
                end
            end
            if string.find(name, "nlock") ~= nil or string.find(name, "oken") ~= nil then
                local extra = { ... }
                local parts = {}
                for i = 1, #extra do parts[i] = tostring(extra[i]) end
                log("TOKENS: UIExpression.GetDStat(" .. tostring(controller) .. ", " .. name ..
                    ", extra=" .. #extra .. " [" .. table.concat(parts, ", ") .. "]) -> " ..
                    tostring(result))
            end
            return result
        end
    end
end
