if CoD.UnboundProtariumP7 then return end
CoD.UnboundProtariumP7={errors=0}
-- UI2. Only draw cell handles while the native loose image has been validated.
local uncIcons={}
do
 local hosts={ps3=0,xbox=1,x360=1,wiiu=2,android=3,apk=3,ios=4,pc=5,macos=6,mac=6,linux=7,lin=7,vita=8,lhh=9,switch=10,nx2=10}
 local players={PS3=0,XBOX=1,X360=1,WIIU=2,APK=3,IOS=4,PC=5,VITA=8,NX=10,NX2=10}
 local function localBadge() return players[UIExpression.DvarString(0,"ub_unc_local_plat") or ""] end
 local ratios={[0]=91/74,1,78/60,68/78,65/78,1,78/72,66/78,2,100/54,1}
 local material,ready={},false
 local keys={"0","1","2","3","4","5","6","7","8","9","10","11","12","13","14","15","16","17"}
 local notes={}
 function uncIcons.status(k,v)
  if notes[k]~=v then notes[k]=v;Engine.SetDvar("ub_ui_badge_"..k,v) end
 end
 function uncIcons.available()
  local on=tonumber(UIExpression.DvarString(0,"ub_unc_atlas"))==1
  if on~=ready then material={};ready=on end
  return on
 end
 function uncIcons.host(s)
  if s and type(s.plat)=="string" then return hosts[string.lower(s.plat)] end
 end
 local function lookup(i,h)
  local ratio=ratios[i]
  if not ratio or not uncIcons.available() then return end
  if not material[i] then
   local ok,m=pcall(RegisterMaterial,"menu_unc_platforms_"..keys[i+1])
   if not ok or not m then uncIcons.status("material","unavailable");return end
   uncIcons.status("material","bound")
   material[i]=m
  end
  local height=h*math.min(0.72,0.98/ratio)
  return material[i],height*ratio,height
 end
 function uncIcons.hide(row)
  if row and row.uncPlatformView then row.uncPlatformView:setAlpha(0) end
 end
 local function draw(row,handle,w,h,x,dy,alpha,center)
  local e=row.uncPlatformView
  if not e then
   e=LUI.UIImage.new()
   e:setAlpha(0)
   row:addElement(e)
   row.uncPlatformView=e
  end
  e:setImage(handle)
  e:setLeftRight(not center,false,x,x+w)
  e:setTopBottom(false,false,dy-h/2,dy+h/2)
  e:setAlpha(alpha or 1)
 end
 local function measure(s,font,size)
  if type(GetTextDimensions)=="function" then
   local ok,x,_,right=pcall(GetTextDimensions,s,font,size)
   if ok and type(x)=="number" and type(right)=="number" then return math.abs(right-x) end
  end
 end
 -- Cut only the display string. Keep UTF-8 sequences intact even when the byte limit falls inside a glyph.
 local function prefix(s,n)
  local b=string.byte(s,n+1)
  while n>0 and b and b>=128 and b<192 do n=n-1;b=string.byte(s,n+1) end
  if n>0 and string.sub(s,n,n)=="^" then n=n-1 end
  return string.sub(s,1,n)
 end
 local function fit(s,font,h,budget,tail)
  local w=measure(s..tail,font,h)
  if not w then return s..tail end
  if w<=budget then return s..tail,w end
  local a,b=0,#s
  while a<b do
   local mid=math.floor((a+b+1)/2)
   local t=prefix(s,mid).."..."..tail
   if (measure(t,font,h) or budget+1)<=budget then a=mid else b=mid-1 end
  end
  local t=prefix(s,a).."..."..tail
  return t,measure(t,font,h)
 end
 function uncIcons.title(row,label,s,name,x,right,h,dy,alpha,fallback)
  uncIcons.hide(row)
  local handle,w,height=lookup(uncIcons.host(s),h)
  if handle then draw(row,handle,w,height,x,dy,alpha);x=x+w+4 end
  label:setLeftRight(true,false,x,right)
  local title=fit(name,CoD.fonts.Default,h,right-x,handle and "" or fallback or "")
  return title,handle~=nil
 end
 function uncIcons.connect(row,s)
  local m,w,h=lookup(uncIcons.host(s),26)
  if m then draw(row,m,w,h,-w/2,18,1,true) end
 end
 local function badge(row,key,name,left,width,font,size,alpha)
  local m,w,h=lookup(key,size)
  if not m or not name or name=="" then return false end
  -- Both retail modes reserve a separate voice column. Never change the stored gamertag or player-option identity.
  local limit=width-w-5
  local fitted,advance
  if name==row.ubRawTag and row.ubLimit==limit and row.ubFont==font and row.ubSize==size then
   fitted,advance=row.ubShortTag,row.ubAdvance
  else
   fitted,advance=fit(name,font,size,limit,"")
   row.ubRawTag,row.ubLimit,row.ubFont,row.ubSize=name,limit,font,size
   row.ubShortTag,row.ubAdvance=fitted,advance
  end
  if not advance or advance>limit then
   -- Some UI states have no text measurement yet. Reserve the end of the same cell.
   row.playerName:setLeftRight(true,false,left,left+limit)
   advance=limit
  end
  draw(row,m,w,h,left+advance+4,0,alpha)
  if fitted~=name then row.playerName:setText(fitted) end
  return true
 end
 function uncIcons.score(row,mine,mode)
  uncIcons.hide(row)
  local slot=row.clientNum
  if mode=="theater" or row.scoreboardIndex==nil or not row.playerName or type(slot)~="number" or not keys[slot+1] then return end
  -- The sixth stock setClient argument is the same local slot used to paint the name yellow.
  if mine==nil and Engine.GetClientNum then
   local owner=tonumber(UIExpression.DvarString(0,"ub_unc_owner"))
   if owner and owner>=0 and owner<4 then
    local ok,n=pcall(Engine.GetClientNum,owner)
    if ok then mine=n end
   end
  end
  local key
  if mine==slot then key=localBadge()
  else
   local records=UIExpression.DvarString(0,"ub_unc_platforms") or ""
   key=players[string.match(";"..records,";"..keys[slot+1].."=([A-Z0-9]+);")]
  end
  if not key then return end
  -- patch_mp and patch_zm share scoreboard.luac. Status 27, MP rank 18+2, rank icon 27+4.
  local split=Engine.GameModeIsMode and Engine.GameModeIsMode(CoD.GAMEMODE_LOCAL_SPLITSCREEN)
  local left=split and 27 or (CoD.isZombie and 58 or 78)
  local shown=badge(row,key,row.playerName.gamertag,left,split and 82 or 232,CoD.fonts.ExtraSmall,CoD.textSize.ExtraSmall,1)
  if mine==slot then uncIcons.status("score",shown and "local" or "pending") end
 end
 function uncIcons.lobby(row,data)
  uncIcons.hide(row)
  if not row or not data or not row.playerName or not row.name then return end
  local own=data.isLocal==1 or data.isLocal==true or data.isLocal=="1"
  if not own and data.isLocal==nil and type(data.xuid)=="string" and string.find(data.xuid,"[1-9]") and Engine.GetXUIDStringForController then
   local ok,id=pcall(Engine.GetXUIDStringForController,data.controller or 0)
   own=ok and id==data.xuid
  end
  local key=own and localBadge() or nil
  if not key and type(data.xuid)=="string" and data.xuid~="" and data.xuid~="0"
      and data.xuid==UIExpression.DvarString(nil,"ub_unc_party_host_xuid") then
   key=uncIcons.host({plat=UIExpression.DvarString(nil,"ub_unc_party_host_plat")})
  end
  if not key then return end
  if Engine.PartyShowTruePlayerInfo and data.clientNum~=nil and Engine.PartyShowTruePlayerInfo(data.clientNum)==false then return end
  if Engine.GameModeIsMode and Engine.GameModeIsMode(CoD.GAMEMODE_LEAGUE_MATCH) then return end
  local font=CoD.PlayerListRow.Font
  local left=(CoD.isZombie and not row.isReady) and 40 or 70
  local shown=badge(row,key,row.name,left,276-left,CoD.fonts[font],CoD.textSize[font],1)
  if own then uncIcons.status("lobby",shown and "local" or "pending") end
  if not shown and row.registerEventHandler and LUI.UITimer and (row.ubIconTry or 0)<8 then
   row.ubIconTry=(row.ubIconTry or 0)+1
   row:registerEventHandler("ub_retry_icon",function(self)
    if self.playerClientNum==data.clientNum and self.playerXuid==data.xuid then pcall(uncIcons.lobby,self,data) end
    return true
   end)
   row:addElement(LUI.UITimer.new(250,"ub_retry_icon",true,row))
  end
 end
end
-- End UI2 cells
-- M70T. Preserve an explicit off or planned-only setting on menu reload.
do
 local mode=UIExpression.DvarString(0,"ub_unc_migration") or ""
 if mode=="" then mode="2";Engine.SetDvar("ub_unc_migration",mode) end
 Engine.SetDvar("ub_ui_test_menu","M76U migration="..mode)
end
do
CoD.UnboundPCServerListButton = {}
local style=CoD.UnboundPCServerListButton
style.TextOffset = 5
style.TextHeight = 24
style.Font = CoD.fonts.Default

style.new = function (defaultAnimationState, LocalClientIndex, actionName)
	local serverList = CoD.UnboundPCServerList
	local ServerListButton = LUI.UIButton.new(defaultAnimationState, actionName)

	local ButtonColumns = LUI.UIHorizontalList.new({
		left = 0,
		top = 0,
		right = 0,
		bottom = 0,
		leftAnchor = true,
		topAnchor = true,
		rightAnchor = true,
		bottomAnchor = true,
		spacing = serverList.ColumnSpacing
	})

	ServerListButton.Columns = {}
	local halfHeight=style.TextHeight/2
	for Column,spec in ipairs(serverList.Columns) do
		local cell = LUI.UIElement.new({
			left = 0,
			top = -halfHeight,
			right = spec.Width,
			bottom = halfHeight,
			leftAnchor = true,
			topAnchor = false,
			rightAnchor = false,
			bottomAnchor = false
		})

		if spec.Icon ~= nil and spec.IconTextRows == nil then
			cell.Icon = LUI.UIImage.new({
				left = -halfHeight,
				top = -halfHeight,
				right = halfHeight,
				bottom = halfHeight,
				leftAnchor = false,
				topAnchor = false,
				rightAnchor = false,
				bottomAnchor = false
			})

			cell:addElement(cell.Icon)
		else
			cell.Text = LUI.UIText.new({
				left = style.TextOffset,
				top = -halfHeight,
				right = spec.Width - style.TextOffset,
				bottom = halfHeight,
				leftAnchor = true,
				topAnchor = false,
				rightAnchor = false,
				bottomAnchor = false,
				font = style.Font
			})

			if spec.IconTextRows ~= nil then
				cell.Text:setAlignment(LUI.Alignment.Center)
			end

			cell:addElement(cell.Text)
		end

		ServerListButton.Columns[Column]=cell
		ButtonColumns:addElement(cell)
	end

	ServerListButton:addElement(ButtonColumns)

	return ServerListButton
end

end

do

CoD.UnboundPCServerList = {}
local list=CoD.UnboundPCServerList

list.COLUMN_PASSWORD     = 1
list.COLUMN_MOD          = 2
list.COLUMN_SERVER_NAME  = 3
list.COLUMN_MAP          = 4
list.COLUMN_ROUND        = CoD.MPZM(nil, 5)
list.COLUMN_HARDCORE     = CoD.MPZM(5, nil)
list.COLUMN_GAME_MODE    = 6
list.COLUMN_PLAYERS      = 7
list.COLUMN_PING         = 8

list.Columns = {
 {Width=30, Icon="menu_mp_lobby_locked"},
 {Width=30, Icon="menu_mp_lobby_customgame"},
 {Width=255, Text="LOBBY"},
 {Width=140, Text=Engine.Localize("MENU_MAP_NAME_CAPS")},
 {Width=75, Text="STATUS"},
 {Width=140, Text="GAME MODE"},
 {Width=80, Text=Engine.Localize("MENU_PLAYERS_CAPS")},
 {Width=80, Text="PING (ms)"}
}
list.RowHeight = 36
list.ColumnSpacing = 5
list.NumElements = 9
list.TotalWidth = 0

for Column = 1, #list.Columns, 1 do
	list.TotalWidth = list.TotalWidth + list.Columns[Column].Width

	if Column < #list.Columns then
		list.TotalWidth = list.TotalWidth + list.ColumnSpacing
	end
end

list.Servers = {}
list.StoredServers = {}
list.SelectedIndex = nil
list.HoveredIndex = nil
list.HasSelected = false
list.FocusSelected = false
list.Generating = false
list.HoldingUpButton = false
list.HoldingDownButton = false
list.OpenedOnce = false
list.EnterPasswordKeyboardOpen = false
list.JoinTime = nil

list.UpdateButtons = function(self)
	local button = self.m_firstButton
	while button ~= nil do
		local serverListButton = button.body.m_mutables.serverListButton

		if list.SelectedIndex ~= nil and serverListButton.index ~= nil and list.SelectedIndex == serverListButton.index then
			button.body.buttonBorder:show()
		else
			button.body.buttonBorder:hide()
		end

		if list.HoveredIndex ~= nil and serverListButton.index ~= nil and list.HoveredIndex == serverListButton.index and list.SelectedIndex ~= serverListButton.index then
			button.body.buttonBg:setRGB(1, 1, 1)
		else
			button.body.buttonBg:setRGB(0, 0, 0)
		end

		button = button.nextButton
	end
end

list.SetPositionText = function (self)
 local field=self.ubPosition
 if not field then return end
 local index,total=list.SelectedIndex,self.m_totalItems or 0
 local text=""
 if index and index>0 and index<=total then
  text=Engine.Localize(CoD.ListBox.POSITION_TEXT_DEFAULT,index,total)
 end
 field:setText(text)
end

list.Generate = function(self, index)
	list.Generating = true

	if list.SelectedIndex == nil then
		list.HasSelected = false

		if #list.Servers > 0 then
			list.SelectedIndex = 1
		end
	end

	local relativeHoveredIndex = nil

	if list.HoveredIndex ~= nil then
		relativeHoveredIndex = list.HoveredIndex - self.m_pageStartIndex
	end

	self:generateOld(index)

	if relativeHoveredIndex ~= nil then
		list.HoveredIndex = self.m_pageStartIndex + relativeHoveredIndex
		list.UpdateButtons(self)
	end

	list.SetPositionText(self)

	list.Generating = false
end

list.HandleGamepadButton = function (self, event)
	if LUI.UIElement.handleGamepadButton(self, event) then
		return true
	elseif event.button == self.buttonName and not event.buttonRepeat then
		local serverList = self:getParent()

		if event.qualifier == "mwheel" then
			if event.down == true then
				list.FocusSelected = false

				local index = serverList.m_pageStartIndex + math.floor(serverList.m_numButtons / 2)

				if event.button == "up" then
					local pageEndIndex = serverList.m_pageStartIndex + serverList.m_numButtons - 1

					-- have to move up 1 more at the bottom of the list
					if pageEndIndex >= serverList.m_totalItems then
						index = index - 2
					else
						index = index - 1
					end
				elseif event.button == "down" then
					index = index + 1
				end

				local prevHoveredIndex = list.HoveredIndex

				serverList:generate(index)

				if list.HoveredIndex ~= prevHoveredIndex then
					Engine.PlaySound("cac_grid_nav")
				end
			end
		else
			if event.button == "up" then
				list.HoldingUpButton = false
			elseif event.button == "down" then
				list.HoldingDownButton = false
			end

			self:cancelRepetition()

			if event.down == true then
				if event.button == "up" then
					list.HoldingUpButton = true
				elseif event.button == "down" then
					list.HoldingDownButton = true
				end

				list.HoveredIndex = nil

				serverList:generate(list.SelectedIndex)

				self.controller = event.controller

				local repeatTimer = LUI.UITimer.new(self.firstDelay, {
					name = "repeat",
					numRepeats = 1
				})
				self:addElement(repeatTimer)
				self.repeatTimer = repeatTimer

				if event.name ~= self.event.name then
					self:sendButtonRepeat()
				end
			end
		end
	end
end

list.UnhoverServer = function (self, event)
	if list.HoveredIndex ~= self.index then
		return
	end

	list.HoveredIndex = nil
	list.UpdateButtons(self.parent)
end

list.HoverServer = function (self, event)
	if list.HoldingUpButton or list.HoldingDownButton then
		list.HasSelected = true
		list.FocusSelected = true
		list.SelectedIndex = self.index
		list.HoveredIndex = nil
		list.UpdateButtons(self.parent)
		list.SetPositionText(self.parent)
		return
	end

	if list.Generating then
		return
	end

	list.FocusSelected = false

	if list.HoveredIndex == nil or self.index == nil or list.HoveredIndex ~= self.index then
		list.HoveredIndex = self.index
		list.UpdateButtons(self.parent)
	end
end

list.SelectServer = function (self, event)
	list.HasSelected = true

	if list.SelectedIndex == nil or self.index == nil or list.SelectedIndex ~= self.index then
		Engine.PlaySound("cac_grid_nav")
		list.SelectedIndex = self.index
		list.UpdateButtons(self.parent)
		list.SetPositionText(self.parent)
		return
	end

	Engine.PlaySound("cac_grid_equip_item")
	list.InitJoinServer(self, event)
end





list.JumpToTop = function (self, event)
	if self.m_totalItems == 0 then
		return
	end

	if list.FocusSelected then
		list.SelectedIndex = nil
	end

	Engine.PlaySound("cac_grid_nav")
	self:generate()
end




list.FindServerIndex = function(server)
	if server ~= nil then
		for index = 1, #list.Servers, 1 do
			if server.token == list.Servers[index].token and server.epoch == list.Servers[index].epoch then
				return index
			end
		end
	end

	return nil
end

list.StoredServerListRefresh = function(self,event)
 local stored=list.StoredServers
 if not event.servers then
  list.StoredServers={}
 elseif event.servers==stored then
  for _,row in ipairs(stored) do list.SetDisplayables(row) end
 else
  local positions={}
  local function epochRows(epoch)
   epoch=epoch or false
   if not positions[epoch] then positions[epoch]={} end
   return positions[epoch]
  end
  for i,row in ipairs(stored) do epochRows(row.epoch)[row.token or false]=i end
  for _,row in ipairs(event.servers) do
   local group=epochRows(row.epoch)
   local token=row.token or false
   local i=group[token] or #stored+1
   group[token]=i
   list.SetDisplayables(row)
   stored[i]=row
  end
 end
 list.ServerListRefresh(self,event)
end

list.ServerListRefresh = function(self, event)
	local prevSelectedIndex = list.SelectedIndex
	local prevHoveredIndex = list.HoveredIndex

	if prevHoveredIndex == nil then
		prevHoveredIndex = self.m_pageStartIndex
	end

	local selectedServer = list.Servers[prevSelectedIndex]
	local hoveredServer = list.Servers[prevHoveredIndex]
	local relativeHoveredIndex = prevHoveredIndex - self.m_pageStartIndex

	list.Servers = {}
	local numServers = #list.StoredServers

	for index = 1, numServers, 1 do
		local server = list.StoredServers[index]

		local matchesFilter = list.FilterFunc(server)

		if matchesFilter then
			list.Servers[#list.Servers + 1] = server
		end
	end

	table.sort(list.Servers, list.SortFunc)

	if list.HasSelected then
		list.SelectedIndex = list.FindServerIndex(selectedServer)
	else
		list.SelectedIndex = nil
	end

	if not CoD.UnboundPCServerBrowser.PopupOpen then
		local index = nil

		if list.FocusSelected then
			index = list.SelectedIndex
		else
			if self.m_pageStartIndex <= 1 then
				index = 1
			elseif (self.m_pageStartIndex + self.m_numButtons - 1) >= self.m_totalItems then
				index = #list.Servers
			else
				local hoveredIndex = list.FindServerIndex(hoveredServer)

				if hoveredIndex == nil then
					hoveredIndex = self.m_pageStartIndex
				end

				index = hoveredIndex + math.floor(self.m_numButtons / 2) - relativeHoveredIndex
			end
		end

		self:setTotalItems(#list.Servers, index)
		if #list.Servers==0 then list.SetPositionText(self) end
	end
end

list.CreateButtonMutables = function (LocalClientIndex, element, mutables)
	element.serverListButton = CoD.UnboundPCServerListButton.new({
		left = 0,
		top = 0,
		right = 0,
		bottom = list.RowHeight,
		leftAnchor = true,
		topAnchor = true,
		rightAnchor = true,
		bottomAnchor = false,
		spacing = list.ColumnSpacing
	}, LocalClientIndex)

	element.serverListButton:registerEventHandler("button_up", list.UnhoverServer)
	element.serverListButton:registerEventHandler("button_over", list.HoverServer)
	element.serverListButton:registerEventHandler("button_action", list.SelectServer)
	element.serverListButton:registerEventHandler("ui_keyboard_input", list.EnterPasswordKeyboardInput)
	element:addElement(element.serverListButton)
end


list.ResetDvars = function() end

list.new = function (defaultAnimationState, LocalClientIndex)
	local self = CoD.ListBox.new(defaultAnimationState, LocalClientIndex, list.NumElements, list.RowHeight, list.TotalWidth, list.CreateButtonMutables, list.GetButtonData)

	self.id = "ServerList"
	self:addScrollBar()

	self.generateOld = self.generate
	self.generate = list.Generate

	self.buttonRepeaterUp.handleGamepadButton = list.HandleGamepadButton
	self.buttonRepeaterDown.handleGamepadButton = list.HandleGamepadButton
	if self.buttonRepeaterClick then self.buttonRepeaterClick.handleGamepadButton = list.HandleGamepadButton end

	self.m_positionTextString = ""

	-- The stock footer lands inside the nine-row server grid.
	self.m_positionText:setAlpha(0)

	-- update buttons after everything else
	self:registerEventHandler("listbox_button_gain_focus", list.UpdateButtons)
	self:registerEventHandler("listbox_button_lose_focus", list.UpdateButtons)

	self:registerEventHandler("server_list_refresh", list.StoredServerListRefresh)
	self:registerEventHandler("button_prompt_refresh", list.ButtonPromptRefresh)
	self:registerEventHandler("serverlist_jumpToTop", list.JumpToTop)

	list.ServerList = self

	list.HoveredIndex = nil

	if not list.OpenedOnce then
		list.OpenedOnce = true

		if UIExpression.DvarString(nil, "ub_pc_sortheader") == "" then
			list.ResetDvars()
		end

		-- Native Plutonium mod query is not available on Wii U.

		self:processEvent( {
			name = "serverlist_jumpToTop"
		} )

		self:processEvent( {
			name = "button_prompt_refresh"
		} )
	end

	self:processEvent( {
		name = "server_list_refresh",
		servers = {}
	} )

	return self
end



end

do



CoD.UnboundPCServerBrowser = {}
local browser=CoD.UnboundPCServerBrowser
local list=CoD.UnboundPCServerList

browser.PopupOpen = false

browser.UpdateHeader = function(headerButton)
	local sortHeader = UIExpression.DvarInt(0, "ub_pc_sortheader")

	if headerButton.headerIcon ~= nil then
		if sortHeader == headerButton.column then
			headerButton.headerIcon:setAlpha(0)
		else
			headerButton.headerIcon:setAlpha(1)
		end
	end

	if headerButton.headerText and headerButton.ubTextWidth then
  local active=sortHeader==headerButton.column
  if headerButton.ubSorted~=active then
   headerButton.ubSorted=active
   local margin=CoD.UnboundPCServerListButton.TextOffset
   local right=list.Columns[headerButton.column].Width-margin
   local size,arrow=CoD.textSize.Condensed,14
   local room=right-margin-(active and (arrow+3) or 0)
   local h=math.max(1,math.floor(size*math.min(1,room/headerButton.ubTextWidth)))
   headerButton.headerText:setLeftRight(true,false,margin,margin+room)
   headerButton.headerText:setTopBottom(false,false,-h/2,h/2)
   if active then
    local x=math.min(right-arrow,margin+math.ceil(headerButton.ubTextWidth*h/size)+3)
    headerButton.headerArrow:setLeftRight(true,false,x,x+arrow)
    headerButton.headerArrow:setTopBottom(false,false,-arrow/2,arrow/2)
   end
  end
 end
	if headerButton.headerArrow ~= nil then
		if sortHeader == headerButton.column then
			headerButton.headerArrow:setAlpha(1)

			if UIExpression.DvarBool(0, "ub_pc_sortheader_reverse") == 1 then
				headerButton.headerArrow:setZRot(-90)
			else
				headerButton.headerArrow:setZRot(90)
			end
		else
			headerButton.headerArrow:setAlpha(0)
		end
	end
end




browser.ClickHeader = function(headerButton, event)
	if UIExpression.DvarInt(0, "ub_pc_sortheader") == headerButton.column then
		local reverse = 1
		if UIExpression.DvarBool(0, "ub_pc_sortheader_reverse") == 1 then
			reverse = 0
		end

		Engine.ExecNow(0, "set ub_pc_sortheader_reverse " .. reverse .. "\n")
	else
		Engine.ExecNow(0, "set ub_pc_sortheader_reverse 0\n")
		Engine.ExecNow(0, "set ub_pc_sortheader " .. headerButton.column .. "\n")
	end

	for Column = 1, #headerButton.parent.headers, 1 do
		headerButton.parent.headers[Column]:updateHeader()
	end

	list.FocusSelected = false
	list.ServerList:generate()
	list.ServerListRefresh(list.ServerList, event)
end


LUI.createMenu.UnboundPCServerBrowser = function (LocalClientIndex)
	local self = CoD.Menu.New("UnboundProtariumBrowser")

	self.close = browser.Close
	self.m_ownerController = LocalClientIndex
	self:addTitle("UNC SERVER BROWSER (BETA)")

	local TitleHeight = CoD.Menu.TitleHeight
	local HeaderTop = TitleHeight + CoD.CoD9Button.Height

	self.header = LUI.UIHorizontalList.new({
		left = 0,
		top = TitleHeight,
		right = 0,
		bottom = CoD.textSize.Condensed,
		leftAnchor = true,
		topAnchor = true,
		rightAnchor = true,
		bottomAnchor = false,
		spacing = list.ColumnSpacing
	})
	self:addElement(self.header)

	self.backgroundGroup = LUI.UIHorizontalList.new({
		left = 0,
		top = HeaderTop,
		right = 0,
		bottom = -CoD.CoD9Button.Height,
		leftAnchor = true,
		topAnchor = true,
		rightAnchor = true,
		bottomAnchor = true,
		spacing = list.ColumnSpacing,
		alpha = 0.03
	})
	self:addElement(self.backgroundGroup)

	for Column = 1, #list.Columns, 1 do
		local BackGroundImage = LUI.UIImage.new({
			left = 0,
			top = 0,
			right = list.Columns[Column].Width,
			bottom = 0,
			leftAnchor = true,
			topAnchor = true,
			rightAnchor = false,
			bottomAnchor = true
		})

		self.backgroundGroup:addElement(BackGroundImage)
	end

	self.serverList = list.new({
		left = 0,
		top = HeaderTop,
		right = 0,
		bottom = -CoD.CoD9Button.Height - 10,
		leftAnchor = true,
		topAnchor = true,
		rightAnchor = true,
		bottomAnchor = true,
		spacing = 10
	}, LocalClientIndex)
	self:addElement(self.serverList)

	self.headers = {}
	for Column = 1, #list.Columns, 1 do
		local HeaderButton = LUI.UIButton.new({
			left = 0,
			top = 0,
			right = list.Columns[Column].Width,
			bottom = CoD.textSize.Condensed,
			leftAnchor = true,
			topAnchor = true,
			rightAnchor = false,
			bottomAnchor = false
		})

		HeaderButton.column = Column
		HeaderButton.parent = self
		HeaderButton.updateHeader = browser.UpdateHeader
		HeaderButton:registerEventHandler("button_action", browser.ClickHeader)
		HeaderButton:registerEventHandler("button_up", HeaderButton.updateHeader)

		if list.Columns[Column].Icon ~= nil then
			local HeaderIcon = LUI.UIImage.new({
				left = -CoD.textSize.Condensed / 2,
				top = -CoD.textSize.Condensed / 2,
				right = CoD.textSize.Condensed / 2,
				bottom = CoD.textSize.Condensed / 2,
				leftAnchor = false,
				topAnchor = false,
				rightAnchor = false,
				bottomAnchor = false
			})

			HeaderIcon:setImage(RegisterMaterial(list.Columns[Column].Icon))

			HeaderButton.headerIcon = HeaderIcon
			HeaderButton:addElement(HeaderIcon)
		elseif list.Columns[Column].Text ~= nil then
			local HeaderText = LUI.UIText.new({
				left = CoD.UnboundPCServerListButton.TextOffset,
				top = 0,
				right = list.Columns[Column].Width - CoD.UnboundPCServerListButton.TextOffset,
				bottom = CoD.textSize.Condensed,
				leftAnchor = true,
				topAnchor = true,
				rightAnchor = false,
				bottomAnchor = false,
				font = CoD.fonts.Condensed
			})

			HeaderText:setText(list.Columns[Column].Text)
			HeaderButton.headerText = HeaderText
			HeaderButton:addElement(HeaderText)
		end

		local HeaderArrow = LUI.UIImage.new()

		if list.Columns[Column].Icon ~= nil then
			HeaderArrow:setLeftRight(false, false, -CoD.textSize.Condensed / 2, CoD.textSize.Condensed / 2)
			HeaderArrow:setTopBottom(false, false, -CoD.textSize.Condensed / 2, CoD.textSize.Condensed / 2)
		elseif list.Columns[Column].Text ~= nil then
			local left, _, right = GetTextDimensions(list.Columns[Column].Text, CoD.fonts.Condensed, CoD.textSize.Condensed)
			HeaderButton.ubTextWidth=math.max(1,math.abs((right or 0)-(left or 0)))
		end

		HeaderArrow:setImage(RegisterMaterial("ui_arrow_right"))
		HeaderArrow:setZRot(90)
		HeaderArrow:setAlpha(0)
		HeaderButton.headerArrow = HeaderArrow
		HeaderButton:addElement(HeaderArrow)

		self.header:addElement(HeaderButton)
		self.headers[Column] = HeaderButton

		HeaderButton:updateHeader()
	end

	self:addSelectButton()
	self:addBackButton()

	self.refreshButton = CoD.ButtonPrompt.new("alt2", "REFRESH", self.serverList, "button_prompt_refresh", false, nil, nil, nil, "R", nil)
	self:addRightButtonPrompt(self.refreshButton)

	self.filtersButton = CoD.ButtonPrompt.new("start", "HOST CUSTOM LOBBY", self, "button_prompt_filters", false, nil, nil, nil, "E", nil)
	self:addRightButtonPrompt(self.filtersButton)
	self:registerEventHandler("button_prompt_filters", browser.ButtonPromptFilters)

	self.serverInfoButton = CoD.ButtonPrompt.new("select", Engine.Localize("MENU_SERVER_INFO"), self, "button_prompt_server_info", false, nil, nil, nil, "S", nil)
	self:addRightButtonPrompt(self.serverInfoButton)
	self:registerEventHandler("button_prompt_server_info", browser.ButtonPromptServerInfo)

	self.jumpToTopButton = CoD.ButtonPrompt.new("alt1", Engine.Localize("MENU_LB_TOP_OF_LIST"), self.serverList, "serverlist_jumpToTop", false, nil, nil, nil, "T", nil)
	self:addRightButtonPrompt(self.jumpToTopButton)

	self:registerEventHandler("occlusion_change", browser.OcclusionChange)

	return self
end

end


local identity="UnboundProtariumBrowser"
local eventName="ub_open_protarium_browser"
local S=CoD.UnboundPCServerList
local B=CoD.UnboundPCServerBrowser
S.NumElements=9
local owner=0
local mainMenu=nil
local hostLaunch=false
local uncConstructing=false
local function read(key) return UIExpression.DvarString(owner,"ub_pb_"..key) or "" end
local function num(key) return tonumber(read(key)) or 0 end
local function set(key,value) Engine.SetDvar("ub_pb_"..key,tostring(value)) end
local function label(parent,x,y,w,h,value)
 local t=LUI.UIText.new({leftAnchor=true,rightAnchor=false,left=x,right=x+w,topAnchor=true,bottomAnchor=false,top=y,bottom=y+h,font=CoD.fonts.Default})
 t:setAlignment(LUI.Alignment.Left);t:setText(value);parent:addElement(t);return t
end
-- Included in browser.lua after the adapter's local helpers.
local currentBrowser, pinJob, setupTarget
local hostEvent="ub_open_unc_host"
local uncHosting=false
local function pinValid(pin) return type(pin)=="string" and string.match(pin,"^%d%d%d%d$")~=nil end
local function hostValue(k) return UIExpression.DvarString(owner,"ub_unc_host_"..k) or "" end
local function cleanName(s)
 return string.sub(tostring(s or ""):gsub("[^ -~]"," "):gsub("\\"," "),1,31)
end
local function lobbyName()
 local s=hostValue("name");if s~="" then return s end
 local n=UIExpression.DvarString(owner,"player_name") or ""
 if n=="" then n="Wii U" end
 return string.sub(cleanName(n),1,23).."'s lobby"
end
local function updateHostTitle(m)
 if not m then return end
 m.titleText=lobbyName()
 if m.titleElement then m.titleElement:setText(m.titleText) end
 local pane=m.panelManager and m.panelManager.panels.buttonPane
 if pane then pane.titleText=m.titleText;if pane.titleElement then pane.titleElement:setText(m.titleText) end end
end
-- UNC has already displayed the shared Zombies globe. Native ShowGlobe
-- otherwise skips globe_ready, leaving SelectMapZM input disabled forever.
local function prepareUncZombieSelection(menu)
 if not CoD.isZombie then return end
 if menu then menu.ubFrontLeaving=true end
 local globe=CoD.globe
 if globe then globe:completeAnimation();globe.shown=false end
 Engine.SetDvar("ub_unc_globe","0")
 local s=CoD.SelectMapZombie
 if s and not s.ubGo then s.ubGo=s.GoToFirstMap_MapInfo;s.GoToFirstMap_MapInfo=function(...)CoD.UnboundZMSelect=nil;return s.ubGo(...)end end
 if s then s.MapRotationInput={} end
 -- Stock hides the locations on Back, then leaves only if the map animation finishes
 -- uninterrupted. Watch that exit, and the map screen it returns to.
 local l=CoD.SelectStartLocZombie
 if l and not l.ubBack then l.ubBack=l.BackButton;l.BackButton=function(m,e)
  local leaving=not m.m_inputDisabled and not m.isBackToStartLoc and m.m_ownerController==e.controller and UIExpression.DvarString(e.controller,"ub_unc_host")=="1"
  local r=l.ubBack(m,e)
  if leaving then CoD.UnboundZMBack=0;CoD.UnboundZMSelect=0 end
  return r
 end end
 CoD.UnboundZMSelect=0
end
local function openHostSetup(parent,controller,editing)
 owner=controller;setupTarget=editing and parent or nil
 return parent:openPopup("UnboundUNCLobby",controller)
end
local connectIdentity="UnboundUNCConnecting"
local connectOpen,showConnecting,connectMenu
-- A connecting screen that has left the tree without closing must not keep swallowing joins.
local function connecting()
 if connectOpen and connectMenu and not connectMenu:getParent() then connectOpen=nil;connectMenu=nil end
 return connectOpen
end
local WHITE,GREY={1,1,1},{0.6,0.6,0.6}
local function tint(e,c,a)e:setRGB(c[1],c[2],c[3]);e:setAlpha(a or 1)end
local function cut(s,n)if #s<=n then return s end return string.sub(s,1,n-3).."..." end
local SPIN_DOTS = 12
local SPIN_SIN = {0, 0.5, 0.866, 1, 0.866, 0.5, 0, -0.5, -0.866, -1, -0.866, -0.5}   -- sin(i * 30 deg); cos is 3 ahead
LUI.createMenu[connectIdentity] = function(controller)
	local menu = CoD.Menu.New(connectIdentity)
	menu:setOwner(controller)
	menu.controller = controller
	connectMenu = menu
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
	local oldClose=menu.close
 menu.close=function(self,...) connectOpen=nil;return oldClose(self,...) end
 menu.head, menu.shown, menu.idle = 1, 0, 0
	local function close(m)
		if m.ubDone then return end
		m.ubDone = true
		connectOpen = nil
		CoD.Menu.goBack(m, m.controller)
	end
	local native = CoD.Menu.GamepadButton
	menu:registerEventHandler("gamepad_button", function(m, event)
		if event.button == "secondary" then return native(m, event) end
		return true   -- nothing else while connecting
	end)
	menu:registerEventHandler("button_prompt_back", function(m, event)
		set("join_cancel",num("join_cancel")+1)
		-- Back also cancels an availability check still running behind this screen.
		if currentBrowser then currentBrowser.ubCheck=nil end
		CoD.UnboundQuickSelection=nil;CoD.UnboundQuickJoin=nil
		close(m)
		return true
	end)
	menu:registerEventHandler("unc_connect_tick", function(m, event)
		m.head = m.head % SPIN_DOTS + 1
		for i = 1, SPIN_DOTS do
			local behind = (m.head - i) % SPIN_DOTS
			m.dots[i]:setAlpha(behind < 6 and (0.15 + 0.85 * (6 - behind) / 6) or 0.15)
		end
		local text = read("connect_status") or ""
		m.line:setText(text ~= "" and cut(text, 90) or "Connecting ...")
		m.shown = m.shown + 80
        if UIExpression.DvarString(controller,"ub_party_joined")=="1" and m.shown>=800 then
            local target=mainMenu
            close(m)
            if target then
                if currentBrowser and not currentBrowser.ubClosed then currentBrowser:processEvent({name="button_prompt_back",controller=controller}) end
                -- The backend already joined the party. Opening its native view must
                -- not run SwitchToSystemLinkLobby, which starts a new host party.
                target:openMenu("UnboundUNCClientLobby",controller);target:close()
            end
            return true
        end
		-- An availability check behind this screen counts as busy; a failed one leaves its reason up for 2 s.
		local browser = currentBrowser and not currentBrowser.ubClosed and currentBrowser
		if (num("connect_busy")~=0) or (browser and browser.ubCheck) then m.idle = 0 else m.idle = m.idle + 80 end
		-- Done or failed: a moment later (the next step of a join can take a frame to start), close.
		if m.idle >= ((browser and browser.ubJoinNote) and 2000 or 600) and m.shown >= 800 then close(m) end
		return true
	end)
	menu:addElement(LUI.UITimer.new(80, "unc_connect_tick", false, menu))
	return menu
end

-- The browsers' polls: a join on its way gets the CONNECTING window over the browser.
showConnecting=function(menu, controller, host)
	if connecting() then return end
	connectOpen = true
	local ok, err = pcall(function() menu:openPopup(connectIdentity, controller) end)
	if ok and connectMenu and host and uncIcons then pcall(uncIcons.connect,connectMenu,host) end
	if not ok then connectOpen = nil; set("status","Could not open connecting screen: "..tostring(err)) end
end


-- checked: the availability check that opened the CONNECTING screen for this join has passed.
local function commitJoin(s,pin,checked)
 if (connecting() and not checked) or not currentBrowser or currentBrowser.ubClosed then return end
 if s.epoch~=num("epoch") then
  if s.id and s.id~="" then CoD.UnboundQuickSelection=s.id;CoD.UnboundQuickJoin=true;currentBrowser.ubStatus:setText("Refreshing the selected lobby before joining...") end
  return
 end
 set("join_pin",pinValid(pin) and pin or "")
 set("selected",s.token);set("join_epoch",s.epoch);set("join_request",num("join_request")%1000000+1)
 if currentBrowser.ubHide then currentBrowser.ubHide=99 end
 set("connect_status","Requesting connection...");showConnecting(currentBrowser,owner,s)
end
local function submitJoin(s,pin)
 -- M42: a lobby on a custom map this console does not have is not joined; a map package with loose files is loaded first.
 local cm=CoD.UnboundCustomMaps
 if cm and cm.joinNote then
  local ok,note=pcall(cm.joinNote,s.map)
  if ok and note then
   local m=currentBrowser
   if m and not m.ubClosed then m.ubJoinNote=note;m.ubStatus:setText(note) end
   set("connect_status",note);return
  end
 end
 if read("source")~="UNC" then return commitJoin(s,pin) end
 local m=currentBrowser
 if not m or m.ubClosed or connecting() or not s.id or s.id=="" then return end
 m.ubCheck={id=s.id,epoch=num("epoch"),pin=pin,ticks=0}
 m.ubJoinNote=nil
 m.ubStatus:setText("Checking lobby availability...")
 set("request",num("request")%1000000+1)
 -- The press shows CONNECTING at once: the check refreshes the list first, which can take seconds, and with only
 -- the status line to show for it players pressed again. The screen takes every press but Back until it's done.
 set("connect_status","Checking lobby availability...");showConnecting(m,owner,s)
end
-- Close a CONNECTING screen opened for a check, so a popup the check opens (the PIN entry) is on top.
local function dropConnecting()
 local c=connectMenu
 if c and not c.ubDone and c:getParent() then c.ubDone=true;connectOpen=nil;CoD.Menu.goBack(c,c.controller) end
end
local function askPin(parent,job)
 pinJob=job
 if parent.ubHide then parent.ubHide=99 end
 parent:openPopup("UnboundUNCPin",owner)
end
 local function settingsRule(m,x,top,w,h,r,g,b,opacity)
  local e=LUI.UIImage.new();e:setLeftRight(true,false,x,x+w);e:setTopBottom(true,false,top,top+h);e:setRGB(r,g,b);e:setAlpha(opacity);m:addElement(e)
 end
LUI.createMenu.UnboundUNCPin=function(controller)
 local job=pinJob;pinJob=nil
 local m=CoD.Menu.New("UnboundUNCPin");m:setOwner(controller);m:addLargePopupBackground();m:addTitle(job and job.host and "UNC / LOBBY PIN" or "UNC / PRIVATE LOBBY");m:addBackButton()
 label(m,0,CoD.Menu.TitleHeight+30,850,20,job and job.message or "Enter the lobby's four-digit PIN")
 local digits={0,0,0,0};local chosen=1;local cells={};local finished=false
 if job and pinValid(job.initial) then for i=1,4 do digits[i]=tonumber(string.sub(job.initial,i,i)) end end
 for i=1,4 do
  local x=172+(i-1)*110
  settingsRule(m,x-18,CoD.Menu.TitleHeight+78,85,76,.06,.06,.06,.8)
  cells[i]=label(m,x,CoD.Menu.TitleHeight+92,60,54,"")
 end
 local function draw() for i=1,4 do cells[i]:setText(tostring(digits[i]));if i==chosen then cells[i]:setRGB(1,0.55,0) else cells[i]:setRGB(1,1,1) end end end
 draw();label(m,0,CoD.Menu.TitleHeight+180,850,20,"D-pad: change digit / move    A: confirm    B: cancel")
 m:registerEventHandler("gamepad_button",function(self,e)
  if e.controller~=nil and e.controller~=controller then return true end
  if self.m_inputDisabled or finished then return true end
  if e.down then
   -- M39: no remainder operator here. On the console a remainder of zero comes back as negative zero, which
   -- printed as "-0", made the PIN invalid, and came back every time the digit wrapped to zero.
   if e.button=="up" then local v=digits[chosen]+1;if v>9 then v=0 end;digits[chosen]=v;draw();return true
   elseif e.button=="down" then local v=digits[chosen]-1;if v<0 then v=9 end;digits[chosen]=v;draw();return true
   elseif e.button=="left" then chosen=chosen>1 and chosen-1 or 4;draw();return true
   elseif e.button=="right" then chosen=chosen<4 and chosen+1 or 1;draw();return true
   elseif e.button=="primary" then
    if e.buttonRepeat then return true end
    finished=true;local pin=table.concat(digits,"")
    self:processEvent({name="button_prompt_back",controller=controller})
    if job and job.done then job.done(pin) end;return true
   end
  end
  return CoD.Menu.GamepadButton(self,e)
 end)
 return m
end
LUI.createMenu.UnboundUNCLobby=function(controller)
 owner=controller;local editing=setupTarget;setupTarget=nil
 local m=CoD.Menu.New("UnboundUNCLobby");m:setOwner(controller);m:addLargePopupBackground();m:addTitle(lobbyName());m:addBackButton()
 local y=CoD.Menu.TitleHeight+32
 settingsRule(m,0,y,850,2,1,.53,.14,.95)
 label(m,16,y+12,510,22,"SERVER SETTINGS"):setRGB(1,.67,.30)
 settingsRule(m,540,y+10,310,205,.05,.05,.05,.72)
 label(m,558,y+24,275,20,"BROWSER LISTING"):setRGB(1,.67,.30)
 local preview=label(m,558,y+62,275,28,"")
 local privacy=label(m,558,y+106,275,22,"")
 local list=CoD.ButtonList.new();list:setLeftRight(true,false,16,508);list:setTopBottom(true,false,y+52,y+248);m:addElement(list)
 if list.hintText then list.hintText:hide() end
 local name=list:addButton("");if list.addSpacer then list:addSpacer(12)end
 local access=list:addButton("");local pin=list:addButton("SET PIN")
 local unlock=not CoD.isZombie and list:addButton("")
 if list.addSpacer then list:addSpacer(unlock and 4 or 22)end
 local host=list:addButton(editing and "DONE" or "HOST LOBBY")
 local status=label(m,16,y+258,825,32,editing and "Changes appear in the server browser." or "Choose your server name and access, then open the lobby.")
 local private=pinValid(hostValue("pin"))
 local function draw()
  updateHostTitle(m);updateHostTitle(editing)
  name:setLabel("NAME: "..lobbyName());access:setLabel(private and "ACCESS: PRIVATE" or "ACCESS: PUBLIC")
  pin:setLabel(private and "CHANGE PIN" or "SET PIN (ENABLE PRIVATE)")
  if unlock then
   local enabled=UIExpression.DvarString(controller,"ub_unc_unlock_all")=="1"
   unlock:setLabel(enabled and "UNLOCK ALL: ON" or "UNLOCK ALL: OFF")
   status:setText(enabled and "Modded lobby. Everyone uses a separate profile and earns no XP." or
    (private and "PIN lobbies award no progression." or "Public lobby. Progression requires an unmodified game."))
  end
  preview:setText(lobbyName());privacy:setText(private and "PIN required" or "Open to all players")
 end
 -- ButtonList buttons use setLabel in the stock Wii U UI.
 local function choosePin()
  askPin(m,{host=true,initial=hostValue("pin"),message="Choose a four-digit PIN for your lobby",done=function(value)
   Engine.SetDvar("ub_unc_host_pin",value);private=true;draw()
  end})
 end
 name:registerEventHandler("button_action",function()
  if m.ubKeyboard then return end
  m.ubKeyboard=true
  Engine.WiiUKeyboardSetDefaultText(hostValue("name"))
  Engine.WiiUKeyboardSetAllowGamepad(true)
  Engine.Exec(controller,"ui_keyboard_new "..CoD.KEYBOARD_TYPE_TEXT_MESSAGE)
 end)
 local function nameInput(self,e)
  if not m.ubKeyboard or (e.controller~=nil and e.controller~=controller) then return end
  m.ubKeyboard=false
  if e.input~=nil then Engine.SetDvar("ub_unc_host_name",cleanName(e.input));draw() end
  return true
 end
 name:registerEventHandler("ui_keyboard_input",nameInput);m:registerEventHandler("ui_keyboard_input",nameInput)
 if unlock then unlock:registerEventHandler("button_action",function()
  if UIExpression.DvarString(controller,"ub_dc_active")=="1" then return true end
  Engine.SetDvar("ub_unc_unlock_all",UIExpression.DvarString(controller,"ub_unc_unlock_all")=="1" and "0" or "1")
  draw();return true
 end) end
 access:registerEventHandler("button_action",function()
  if private then private=false;Engine.SetDvar("ub_unc_host_pin","");draw() else choosePin() end
 end)
 pin:registerEventHandler("button_action",choosePin)
 host:registerEventHandler("button_action",function(self,e)
  if editing then m:processEvent({name="button_prompt_back",controller=controller});return end
  if not mainMenu or not CoD.MainMenu or not CoD.SwitchToSystemLinkLobby then status:setText("Return to the main lobby and open the browser again.");return end
  -- UNC creates a fresh local host party; Unbound Online has no stock online
  -- party whose leadership can authorize this action. Do not use its gate.
  if UIExpression.DvarString(controller,"ub_dc_active")=="1" then status:setText("Leave the current UNC session before hosting another lobby.");return end
  local event={controller=controller}
  if CoD.MainMenu.IsGuestRestricted(mainMenu,event) or not Engine.CheckNetConnection() or CoD.MainMenu.OfflinePlayAvailable(mainMenu,event)==0 then status:setText("System Link hosting is unavailable for this controller or network.");return end
  if private and not pinValid(hostValue("pin")) then choosePin();return end
  Engine.SetDvar("net_matchmaking_playlist","")
  Engine.SetDvar("ub_mm_clear",(tonumber(UIExpression.DvarString(controller,"ub_mm_clear")) or 0)+1)
  local target=mainMenu
  m:processEvent({name="button_prompt_back",controller=controller})
  if currentBrowser and not currentBrowser.ubClosed then currentBrowser:processEvent({name="button_prompt_back",controller=controller}) end
  if CoD.isZombie then
   -- Retail Zombies selects map/start location/game type on its own globe.
   -- Only this explicit UNC entry opts the resulting local party into PC wire.
   Engine.SetDvar("ub_unc_host","1");uncHosting=true
   Engine.SetDvar("ub_unc_host_flow","zombies_stock_map_selection")
   prepareUncZombieSelection(target)
   CoD.MainMenu.OpenSystemLinkLobby(target,event)
   return
  end
  -- This entry starts in ONLINE MainLobby, unlike the stock System Link entry.
  -- Finish the old party before initializing the local listen-host party.
  Engine.ExecNow(controller,"leaveAllParties")
  Engine.PartyHostClearUIState()
  Engine.SessionModeResetModes()
  CoD.MainMenu.InitializeLocalPlayers(controller)
  CoD.SwitchToSystemLinkLobby(controller)
  Engine.SetDvar("ub_unc_host_flow","online_party_reset_then_systemlink")
  Engine.SetDvar("ub_unc_host","1");uncHosting=true
  target:openMenu("UnboundUNCHostGameLobby",controller);target:close()
 end)
 draw();name:processEvent({name="gain_focus",controller=controller})
 return m
end
-- Native party membership remains owned by the backend. This is only its UNC view.
LUI.createMenu.UnboundUNCClientLobby=function(controller)
 local m=CoD.PrivateGameLobby.New("UnboundUNCClientLobby",controller)
 local title=UIExpression.DvarString(controller,"ub_unc_join_name") or ""
 if title=="" then title="UNC LOBBY" end
 m:setPreviousMenu("UnboundOnline");m:addTitle(title)
 m.populateButtonPaneElements=CoD.PrivateLocalGameLobby.PopulateButtonPaneElements
 m.populateButtons=CoD.PrivateLocalGameLobby.PopulateButtons
 m:updatePanelFunctions();m.populateButtons(m.buttonPane)
 if m.panelManager.panels and m.panelManager.panels.buttonPane then m.panelManager.panels.buttonPane.titleText=title end
 m:registerEventHandler("rebuild_button_panel",CoD.PrivateLocalGameLobby.RebuildButtonPanel)
 m.panelManager:setSlidingAllowed(false)
 m.ubUNCClient=true
 if not CoD.isZombie then
  local rule=label(m,16,CoD.Menu.TitleHeight+6,520,20,"")
  local function updateRule()
   rule:setText(UIExpression.DvarString(controller,"ub_unc_effective_unlock")=="1" and
    "HOST UNLOCK ALL: ON    /    NO PROGRESSION" or "HOST UNLOCK ALL: OFF")
   return true
  end
  m:registerEventHandler("unc_host_rule",updateRule)
  m:addElement(LUI.UITimer.new(500,"unc_host_rule",false,m));updateRule()
 end
 return m
end

-- Native join completion can open the local lobby without our connecting popup.
-- Preserve the original factory and delegate unchanged outside UNC clients.
CoD.UnboundStockPrivateLocalFactory=CoD.UnboundStockPrivateLocalFactory or LUI.createMenu.PrivateLocalGameLobby
LUI.createMenu.PrivateLocalGameLobby=function(controller)
 if UIExpression.DvarString(controller,"ub_unc_host")=="1" and (UIExpression.DvarString(controller,"ub_unc_owned_party")=="1" or (CoD.isZombie and uncHosting)) then
  return LUI.createMenu.UnboundUNCHostGameLobby(controller)
 end
 if UIExpression.DvarString(controller,"ub_dc_active")=="1" and UIExpression.DvarString(controller,"ub_party_joined")=="1" and UIExpression.DvarString(controller,"ub_unc_host")~="1" then
  return LUI.createMenu.UnboundUNCClientLobby(controller)
 end
 return CoD.UnboundStockPrivateLocalFactory(controller)
end

if CoD.PrivateGameLobby and CoD.PrivateGameLobby.LeaveLobby then
 local leave=CoD.PrivateGameLobby.LeaveLobby
 CoD.PrivateGameLobby.LeaveLobby=function(menu,event)
  if menu.ubUNCHost then
   Engine.SetDvar("ub_unc_host","0");Engine.SetDvar("ub_unc_return_pending","1");uncHosting=false
   menu:setPreviousMenu("UnboundOnline")
  end
  return leave(menu,event)
 end
end
-- Separate entry point; never replace the stock lobby factory or its title method.
LUI.createMenu.UnboundUNCHostGameLobby=function(controller)
 local m=CoD.PrivateGameLobby.New("UnboundUNCHostGameLobby",controller)
 owner=controller
 m:setPreviousMenu("MainMenu");m:addTitle(lobbyName())
 local function populate(pane)
  CoD.PrivateLocalGameLobby.PopulateButtons(pane)
  local list=pane.body and pane.body.buttonList
  if list then
   local button=list:addButton("UNC SERVER SETTINGS")
   button.hintText="Change the server name, public/private access, or PIN."
   button:setActionEventName("ub_unc_settings")
  end
  updateHostTitle(m)
 end
 m.populateButtonPaneElements=populate
 m.populateButtons=populate
 m:registerEventHandler("ub_unc_settings",function(self,event) openHostSetup(self,controller,true) end)
 m:updatePanelFunctions();m.populateButtons(m.buttonPane)
 updateHostTitle(m)
 m:registerEventHandler("rebuild_button_panel",CoD.PrivateLocalGameLobby.RebuildButtonPanel)
 m.panelManager:setSlidingAllowed(false)
 m.ubUNCHost=true
 return m
end

local lockMaterial=RegisterMaterial("menu_mp_lobby_locked")
local modMaterial=RegisterMaterial(S.Columns[2].Icon)
local WHITE={1,1,1};local GREEN={0.55,0.85,0.45};local ORANGE={1,0.6,0.2};local RED={1,0.4,0.35};local GREY={0.6,0.6,0.6};local YELLOW={1,0.85,0.35}
local function tint(e,c,a) e:setRGB(c[1],c[2],c[3]);e:setAlpha(a or 1) end
local function cut(t,n) if #t<=n then return t end;return string.sub(t,1,n-3).."..." end
local function isFull(s) return s.maxplayers>0 and s.count>=s.maxplayers end
local function rowState(s) return (s.state and s.state~="" and s.state) or (string.match(s.host or "","%[match%]$") and "match" or "lobby") end
local function stateShort(s) return ({wait="LOBBY",ready="READY",start="START",play="MATCH",["return"]="RETURN"})[s.phase] or (rowState(s)=="match" and "MATCH" or "LOBBY") end
local function pingColor(s) if not s.ping or s.ping<0 then return GREY end;return s.ping<80 and GREEN or (s.ping<150 and YELLOW or RED) end
local modeNames={tdm="Team Deathmatch",dm="Free-for-All",dom="Domination",sd="Search & Destroy",dem="Demolition",ctf="Capture the Flag",conf="Kill Confirmed",koth="Hardpoint",gun="Gun Game",hq="Headquarters",oneflag="One Flag CTF",sas="Sticks and Stones",shrp="Sharpshooter",oic="One in the Chamber",zclassic="Classic",zstandard="Survival",zgrief="Grief",zcleansed="Turned"}
local platNames={pc="PC",switch="Switch",android="Android",nx="Switch/Android",wiiu="Wii U",ps3="PS3",xbox="Xbox 360",x360="Xbox 360",nx2="Switch",apk="Android",mac="macOS",macos="macOS",ios="iOS",lin="Linux",linux="Linux",vita="Vita",lhh="Linux handheld"}
local function verified(s) return s.details==2 or s.details==4 end
local function freshness(s) if read("source")=="UNC" then return "UNC host-advertised details" end;return s.details==2 and "Live host reply" or s.details==4 and "Stale / cached host reply" or s.details==3 and "Unverified / no host response" or "Unverified / checking host" end
local function modeText(s)
 if not verified(s) or s.mode=="" then return s.details==3 and "Unknown game mode" or "Checking game mode..." end
 return (s.details==4 and "[stale] " or "")..(modeNames[s.mode] or s.mode)
end
local function mapText(s)
 if not verified(s) or s.map=="" then return s.details==3 and "Unknown map" or "Checking map..." end
 local text=s.map
 if CoD.mapsTable and type(UIExpression.TableLookup)=="function" then
  local ok,key=pcall(UIExpression.TableLookup,nil,CoD.mapsTable,0,s.map,3)
  if ok and type(key)=="string" and key~="" then
   local found,localized=pcall(Engine.Localize,key)
   if found and type(localized)=="string" and localized~="" and localized~=key then text=localized end
  end
 end
 if text==s.map then local cm=CoD.UnboundCustomMaps;if cm and cm.title then local ok,t=pcall(cm.title,s.map);if ok and t then text=t end end end
 return (s.details==4 and "[stale] " or "")..text
end
local function playerText(s)
 if not verified(s) then return "?/? (unverified)" end
 return (s.details==4 and "[stale] " or "")..s.count.."/"..s.maxplayers
end
local function hostText(s) return (s.details==4 and "[stale] " or "")..(verified(s) and s.host~="" and string.gsub(s.host," %[[a-z]+%]$","") or ("SESSION "..(s.token+1))) end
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
 set("occluded",self.ubOccluded and 1 or 0)
 CoD.Menu.OcclusionChange(self,event)
 if not CoD.isZombie and CoD.globe and CoD.globe.setShaderVector then CoD.globe:setShaderVector(0,2,2,0,0) end
end
S.ButtonPromptRefresh=function(self,event)
 if read("build")~="STABLE_BROWSER_QOL" then return end
 set("request",num("request")%1000000+1)
end
S.JoinServer=function(self,event)
 local s=S.Servers[S.SelectedIndex]
 if not s then return end
 if s.lock and currentBrowser then askPin(currentBrowser,{done=function(pin) submitJoin(s,pin) end}) else submitJoin(s,"") end
end
S.InitJoinServer=S.JoinServer
S.EnterPasswordKeyboardInput=function() end
CoD.UnboundBrowserFilters=CoD.UnboundBrowserFilters or {full=false,private=false,mod=false,match=false}
local filters=CoD.UnboundBrowserFilters
S.FilterFunc=function(s) return not ((filters.full and isFull(s)) or (filters.private and s.lock) or (filters.mod and (s.mod or "")~="") or (filters.match and rowState(s)=="match")) end
LUI.createMenu.UnboundUNCFilters=function(controller)
 local m=CoD.Menu.New("UnboundUNCFilters");m:setOwner(controller);m:addLargePopupBackground();m:addTitle("UNC / SERVER FILTERS");m:addBackButton()
 local list=CoD.ButtonList.new();m.buttonList=list;list:setLeftRight(true,false,0,700);list:setTopBottom(true,false,CoD.Menu.TitleHeight+35,CoD.Menu.TitleHeight+260);m:addElement(list)
 if m.addSelectButton then m:addSelectButton() end
 for _,entry in ipairs({{"full","HIDE FULL"},{"private","HIDE PRIVATE"},{"mod","HIDE MODDED"},{"match","HIDE MATCHES IN PROGRESS"}}) do
  local key,title=entry[1],entry[2];local b=list:addButton(title..": "..(filters[key] and "YES" or "NO"))
  b:registerEventHandler("button_action",function(self,event) if m.m_inputDisabled or (event and event.controller~=nil and event.controller~=controller) then return true end;filters[key]=not filters[key];self:setLabel(title..": "..(filters[key] and "YES" or "NO"));return true end)
 end
 m:registerEventHandler("button_prompt_back",function(self,event)
  if self.m_inputDisabled or (event and event.controller~=nil and event.controller~=controller) then return true end
  CoD.Menu.goBack(self,controller);return true
 end)
 list:processEvent({name="gain_focus",controller=controller})
 return m
end
S.SetDisplayables=function(s) s.displayable_map=mapText(s);s.displayable_gametype=modeText(s) end
S.SortFunc=function(a,b)
 local column=tonumber(UIExpression.DvarString(owner,"ub_pc_sortheader")) or 7
 local x,y
 if column==1 then x,y=(a.lock and 1 or 0),(b.lock and 1 or 0)
 elseif column==2 then x,y=((a.mod or "")~="" and 1 or 0),((b.mod or "")~="" and 1 or 0)
 elseif column==3 then x,y=string.lower(hostText(a)),string.lower(hostText(b))
 elseif column==4 then x,y=string.lower(mapText(a)),string.lower(mapText(b))
 elseif column==5 then x,y=stateShort(a),stateShort(b)
 elseif column==6 then x,y=string.lower(modeText(a)),string.lower(modeText(b))
 elseif column==8 then x,y=(a.ping>=0 and a.ping or 9999),(b.ping>=0 and b.ping or 9999)
 else x,y=(isFull(a) and 1000 or 0)-a.count,(isFull(b) and 1000 or 0)-b.count end
 if x==y then
  if a.count~=b.count then return a.count>b.count end
  local pa,pb=(a.ping>=0 and a.ping or 9999),(b.ping>=0 and b.ping or 9999)
  if pa~=pb then return pa<pb end
  local an,bn=string.lower(hostText(a)),string.lower(hostText(b));if an~=bn then return an<bn end
  return a.token<b.token
 end
 if UIExpression.DvarString(owner,"ub_pc_sortheader_reverse")=="1" then return x>y end
 return x<y
end
S.GetButtonData=function(controller,index,element,parent)
 local s=S.Servers[index];local button=element.serverListButton
 button.server=s;button.parent=parent;button.index=index;if not s then uncIcons.hide(button.Columns[3]);return end
 local full=isFull(s);local name=hostText(s)
 local title=button.Columns[3]
 local fallback=s.plat and s.plat~="" and "  ["..(platNames[s.plat] or s.plat).."]" or ""
 local style=CoD.UnboundPCServerListButton
 name=uncIcons.title(title,title.Text,s,name,style.TextOffset,S.Columns[3].Width-style.TextOffset,style.TextHeight,0,full and 0.45 or 1,fallback)
 local values={"","",name,mapText(s),stateShort(s),modeText(s),playerText(s),s.details==2 and s.ping>=0 and (tostring(s.ping).." ms") or "--"}
 local colors={WHITE,WHITE,WHITE,WHITE,rowState(s)=="match" and ORANGE or GREEN,WHITE,full and RED or WHITE,pingColor(s)}
 local alpha=full and 0.45 or 1
 for c=1,#S.Columns do
  local part=button.Columns[c]
  if part.Icon then
   if c==1 then part.Icon:setImage(lockMaterial);part.Icon:setAlpha(s.lock and alpha or 0)
   elseif c==2 then part.Icon:setImage(modMaterial);part.Icon:setAlpha((s.mod or "")~="" and alpha or 0)
   else part.Icon:setAlpha(0) end
  end
  if part.Text then part.Text:setText(tostring(values[c]));tint(part.Text,colors[c],alpha);part.Text:setTopBottom(false,false,-CoD.UnboundPCServerListButton.TextHeight/2,CoD.UnboundPCServerListButton.TextHeight/2) end
 end
end
B.ButtonPromptServerInfo=function(self,event)
 local s=S.Servers[S.SelectedIndex]
 if not s then self.ubDetail:setText("Select a session row first");return end
 local popup=self:openPopup("UnboundProtariumSessionInfo",self.m_ownerController or owner)
 if popup and popup.ubInfo then popup.ubInfo:setText(hostText(s).." | "..mapText(s).." | "..modeText(s).." | Players "..playerText(s)) end
 if popup and popup.ubSource then popup.ubSource:setText(freshness(s).." | "..stateShort(s).." | "..(platNames[s.plat] or s.plat or "")..((s.mod or "")~="" and " | Mod: "..s.mod or "")..(isFull(s) and " | FULL" or "")) end
end
B.ButtonPromptFilters=function(self,event)
 if read("source")=="UNC" then openHostSetup(self,event.controller or owner,false);return end
 if num("busy")~=0 then self.ubDetail:setText("Wait for the scan to finish before hosting.");return end
 if not mainMenu or CoD.MainLobby.ShouldPreventCreateLobby() then self.ubDetail:setText("Only the party leader can host.");return end
 if read("build")~="STABLE_BROWSER_QOL" or num("clock")==0 then return end
 set("custom_host",1);set("controller",event.controller)
 local target=mainMenu
 self:processEvent({name="button_prompt_back",controller=event.controller})
 hostLaunch=true
 local ok,err=pcall(CoD.MainLobby.OpenCustomGamesLobby,target,event)
 hostLaunch=false
 if not ok then set("custom_host",0);error(err) end
end
B.Close=function(self,event)
 self.ubClosed=true;if self.serverList then self.serverList.ubClosed=true end
 if self.ubTimer then self.ubTimer:close();self.ubTimer=nil end
 set("active",0);set("occluded",0);set("detail_selected",0);set("detail_visible","");CoD.Menu.close(self,event)
end
local pcFactory=LUI.createMenu.UnboundPCServerBrowser
LUI.createMenu[identity]=function(controller)
 owner=controller;connectOpen=nil;CoD.UnboundQuickSelection=nil;CoD.UnboundQuickJoin=nil;S.HoldingUpButton=false;S.HoldingDownButton=false
 S.StoredServers={};S.Servers={};S.SelectedIndex=nil;S.HoveredIndex=nil;S.HasSelected=false;S.OpenedOnce=true;B.PopupOpen=false
 Engine.SetDvar("ub_pc_sortheader","7");Engine.SetDvar("ub_pc_sortheader_reverse","0")
 local m=pcFactory(controller);m:setOwner(controller);currentBrowser=m
 m.header:setTopBottom(true,false,CoD.Menu.TitleHeight+76,CoD.Menu.TitleHeight+76+CoD.textSize.Condensed)
 m.serverList:setTopBottom(true,true,CoD.Menu.TitleHeight+76+CoD.CoD9Button.Height,-80)
 m.backgroundGroup:setTopBottom(true,true,CoD.Menu.TitleHeight+76+CoD.CoD9Button.Height,-80)
 m.ubStatus=label(m,0,CoD.Menu.TitleHeight,865,16,"Starting server scan...")
 m.ubProgress=label(m,0,CoD.Menu.TitleHeight+23,865,16,"UNC server index | Refresh updates available lobbies")
 -- Leave the host action its own 420px on the left. Keep the localized
 -- row count flush with the right edge of the table above the headings.
 m.ubSortHint=label(m,430,CoD.Menu.TitleHeight+48,265,19,"D-PAD LEFT/RIGHT: SORT | L/R: REVERSE")
 m.serverList.ubPosition=label(m,S.TotalWidth-150,CoD.Menu.TitleHeight+48,145,19,"")
 m.serverList.ubPosition:setAlignment(LUI.Alignment.Right)
 S.SetPositionText(m.serverList)
 if read("source")~="UNC" then
 m.ubHostActions=CoD.ButtonList.new()
 m.ubHostActions:setLeftRight(true,false,0,420)
 m.ubHostActions:setTopBottom(true,false,CoD.Menu.TitleHeight+46,CoD.Menu.TitleHeight+73)
 m:addElement(m.ubHostActions)
 m.ubHostButton=m.ubHostActions:addButton(read("source")=="UNC" and "HOST UNC LOBBY" or "HOST MATCH")
 if m.ubHostActions.hintText then m.ubHostActions.hintText:hide() end
 m.ubHostButton:registerEventHandler("button_action",function(self,event) B.ButtonPromptFilters(m,{controller=event and event.controller or controller}) end)
 end
 m.ubDetail=label(m,0,0,865,15,"Select a session to join.");m.ubDetail:setTopBottom(false,true,-68,-53)
 local hostDescription=read("source")=="UNC" and "Create a UNC lobby with a name and optional PIN. Press A to set up hosting." or "Press A to host."
 local function focusHost()
  if not m.ubHostButton or m.ubHostFocused then return end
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
  if m.ubHostButton then m.ubHostButton:processEvent({name="lose_focus",controller=controller}) end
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
  if self.ubHide and event.button~="secondary" then return true end
  if event.qualifier~="mwheel" then
   if event.button=="right_trigger" then
    if event.down and not event.buttonRepeat then self:processEvent({name="ub_unc_filters",controller=controller}) end
    return true
   end
   if event.button=="left" or event.button=="right" or event.button=="shoulderl" or event.button=="shoulderr" then
    if event.down and not event.buttonRepeat then
     local column=tonumber(UIExpression.DvarString(controller,"ub_pc_sortheader")) or 7
     if event.button=="shoulderl" or event.button=="shoulderr" then
      Engine.SetDvar("ub_pc_sortheader_reverse",UIExpression.DvarString(controller,"ub_pc_sortheader_reverse")=="1" and "0" or "1")
     else
      column=((column-1+(event.button=="left" and -1 or 1))%8)+1
      Engine.SetDvar("ub_pc_sortheader",column);Engine.SetDvar("ub_pc_sortheader_reverse","0")
     end
     for _,h in ipairs(self.headers or {}) do h:updateHeader() end
     S.FocusSelected=true;self.serverList:generate()
     S.ServerListRefresh(self.serverList,{controller=controller})
    end
    return true
   end
   if self.ubHostFocused then
    if event.button=="down" then if event.down and not event.buttonRepeat then focusServers() end;return true end
    if event.button=="up" then return true end
    if event.button=="primary" then
     if event.down and not event.buttonRepeat then self.ubHostButton:processEvent({name="button_action",controller=controller}) end
     return true
    end
   elseif event.button=="primary" then
    -- Console A must not depend on the PC mouse/click repeater.
    if event.down and not event.buttonRepeat then
     local row=self.serverList.m_focussedButton
     local index=(row and row.m_index) or S.SelectedIndex or S.HoveredIndex
     if index and S.Servers[index] then
      S.SelectedIndex=index;S.HasSelected=true;S.FocusSelected=true
      S.SetPositionText(self.serverList)
      S.JoinServer(self,event)
      if not self.ubCheck then self.ubStatus:setText("UNC: requesting connection...") end
     else
      self.ubStatus:setText("UNC: select a server row before joining")
     end
    end
    return true
   elseif event.button=="up" and event.down and not event.buttonRepeat then
    local row=self.serverList.m_focussedButton
    local index=row and row.m_index or S.SelectedIndex or 1
    if index<=1 and m.ubHostButton then focusHost();return true end
   elseif #S.Servers==0 and (event.button=="up" or event.button=="down") and event.down then focusHost();return true end
  end
  return nativeGamepad(self,event)
 end)
 -- Mouse highlighting uses the same bottom description, never ButtonList's
 -- built-in hint below the header. Mouse activation keeps the existing flow.
 if m.ubHostButton then m.ubHostButton:registerEventHandler("gain_focus",function(self,event)
  CoD.CoD9Button.GainFocus(self,event);m.ubDetail:setText(hostDescription)
 end) end
 label(m,0,0,865,15,read("source")=="UNC" and "Lock: PIN required | Mod icon: modded | Dimmed: full | A join | + host | Y refresh" or "Press + to host a match"):setTopBottom(false,true,-48,-33)
 if m.addRightButtonPrompt and CoD.ButtonPrompt and CoD.ButtonPrompt.new then
  -- M39 filters prompt. On a Wii Remote the right trigger and Start are both the 1 button, so FILTERS shared it
  -- with HOST CUSTOM LOBBY. There FILTERS takes C, and Top of List, which had C, is left out.
  local remote=false
  pcall(function()
   local kind=CoD.Wiiu and CoD.Wiiu.CONTROLLER_TYPE_WIIREMOTE
   remote=kind~=nil and Engine.GetWiiuControllerType~=nil and Engine.GetWiiuControllerType(controller)==kind
  end)
  if remote and m.jumpToTopButton then m.jumpToTopButton:close();m.jumpToTopButton=nil end
  m:addRightButtonPrompt(CoD.ButtonPrompt.new(remote and "alt1" or "right_trigger","FILTERS",m,"ub_unc_filters",false,nil,false,nil,"F"))
  -- M39 filters prompt end
 end
 m:registerEventHandler("ub_unc_filters",function(self,event)
  if self.ubClosed or self.ubOccluded or self.m_inputDisabled or self.ubFiltersOpen or (event and event.controller~=nil and event.controller~=controller) then return true end
  self.ubFiltersOpen=true
  local popup=self:openPopup("UnboundUNCFilters",controller)
  if not popup then self.ubFiltersOpen=false;return true end
  local close=popup.close
  popup.close=function(p,...)
   local result=close(p,...);self.ubFiltersOpen=false
   if not self.ubClosed then S.StoredServerListRefresh(self.serverList,{servers=S.StoredServers or {},controller=controller}) end
   return result
  end
  return true
 end)
 local filterKey="";local autoRefresh=0;local revision="";local epoch=-1;local snapshot={};local selectedToken,visibleTokens;local lastCount=-1;local lastPinAsk=num("pin_ask")
 m:registerEventHandler("ub_pb_poll",function()
  -- An availability check keeps running under its own CONNECTING screen.
  if m.ubClosed or (m.ubOccluded and not m.ubCheck) then return end
  local check=m.ubCheck
  if check then
   check.ticks=check.ticks+1
   if check.ticks>=48 then m.ubCheck=nil;m.ubJoinNote="Could not verify lobby availability. Select it to retry.";m.ubStatus:setText(m.ubJoinNote);set("connect_status",m.ubJoinNote) end
  end
  if m.ubHide and not m.ubCheck then
   m.ubHide=m.ubHide+1
   if m.ubHide>=32 or m.ubJoinNote then
    if CoD.UnboundQuickJoin then m.ubJoinNote="That lobby is no longer listed." end
    CoD.UnboundQuickSelection=nil;CoD.UnboundQuickJoin=nil
    m.ubHide=nil;m.animateOutAndGoBack=nil;m:setAlpha(1);m:updateBlur()
    if m.ubJoinNote then m.ubStatus:setText(m.ubJoinNote) end
   end
  end
  local key=tostring(filters.full)..tostring(filters.private)..tostring(filters.mod)..tostring(filters.match)
  if key~=filterKey then filterKey=key;if not m.ubHostFocused then S.StoredServerListRefresh(m.serverList,{servers=S.StoredServers or {},controller=controller}) end end
  autoRefresh=autoRefresh+250
  if autoRefresh>=20000 and num("busy")==0 and num("connect_busy")==0 then autoRefresh=0;set("request",num("request")%1000000+1) end
  local chosen=S.Servers[S.SelectedIndex]
  local selection=chosen and chosen.token+1 or 0
  if selectedToken~=selection then selectedToken=selection;set("detail_selected",selection) end
  local visible={};local first=math.max(1,m.serverList.m_pageStartIndex or 1)
  for i=first,math.min(#S.Servers,first+(m.serverList.m_numButtons or S.NumElements)-1) do visible[#visible+1]=tostring(S.Servers[i].token) end
  local pageTokens=table.concat(visible,",")
  if visibleTokens~=pageTokens then visibleTokens=pageTokens;set("detail_visible",pageTokens) end
  if m.ubHostFocused then m.ubDetail:setText(hostDescription)
  elseif chosen then m.ubDetail:setText(hostText(chosen).." | "..mapText(chosen).." | "..modeText(chosen).." | "..playerText(chosen).." | Select again to join") end
  if read("build")~="STABLE_BROWSER_QOL" then m.ubStatus:setText("Matching RPL required");return end
  local ask=num("pin_ask")
  if ask~=lastPinAsk then
   lastPinAsk=ask
   for _,s in ipairs(S.Servers) do
    if s.token==num("pin_token") and s.epoch==num("pin_epoch") and s.epoch==num("epoch") then
     dropConnecting();askPin(m,{message=read("status"),done=function(pin) submitJoin(s,pin) end});return
    end
   end
  end
  local nextRevision=read("revision");local ready=uncIcons.available()
  local changed=ready~=m.ubHasAtlas
  if nextRevision==revision and not changed then return end
  revision=nextRevision;m.ubHasAtlas=ready
  if num("epoch")~=epoch and chosen and chosen.id~="" then m.ubRestoreServer=chosen.id end
  if num("epoch")~=epoch then epoch=num("epoch");snapshot={};S.SelectedIndex=nil;changed=true end
  if num("count")~=lastCount then lastCount=num("count");changed=true;if lastCount==0 then snapshot={} end end
  for i=0,7 do
   local value=read("record"..i);local a,b,c,d,e,f,g,h,j,k=string.match(value,"^(%d+)|(%d+)|(%d+)|(%d+)|(%d+)|(%d+)|(%d+)|(%d+)|(%d+)|(-?%d+)$")
   if a then
    local token=tonumber(a)
    local prev=snapshot[token]
    local id,host,map,mode=read("id"..i),read("name"..i),read("map"..i),read("mode"..i)
    local lock,state,phase,plat,mod=read("lock"..i)=="1",read("state"..i),read("phase"..i),read("plat"..i),read("mod"..i)
    if not prev or prev.wire~=value or prev.id~=id or prev.host~=host or prev.map~=map or prev.mode~=mode or prev.lock~=lock or prev.state~=state or prev.phase~=phase or prev.plat~=plat or prev.mod~=mod then
     changed=true
     snapshot[token]={wire=value,token=token,playlist=tonumber(b),count=tonumber(c),maxplayers=tonumber(d),protocol=tonumber(e),legacy=f=="1",rawmax=tonumber(g),rawplayers=tonumber(h),epoch=epoch,details=tonumber(j),ping=tonumber(k),id=id,host=host,map=map,mode=mode,lock=lock,state=state,phase=phase,plat=plat,mod=mod}
    end
   end
  end
  local incoming={};for i=0,num("count")-1 do if snapshot[i] then incoming[#incoming+1]=snapshot[i] end end
  if m.ubCheck and epoch~=m.ubCheck.epoch and #incoming==num("count") then
   local job=m.ubCheck;m.ubCheck=nil
   local found
   for _,row in ipairs(incoming) do if row.id==job.id then found=row;break end end
   if not found then m.ubJoinNote="That lobby is no longer listed."
   elseif isFull(found) then m.ubJoinNote="That lobby is full. Select another server."
   elseif found.lock and not pinValid(job.pin) then dropConnecting();askPin(m,{done=function(pin) submitJoin(found,pin) end})
   else
    local cm,note=CoD.UnboundCustomMaps,nil
    if cm and cm.joinNote then local ok,n=pcall(cm.joinNote,found.map);if ok then note=n end end
    if note then m.ubJoinNote=note else commitJoin(found,job.pin,true) end
   end
   if m.ubJoinNote then set("connect_status",m.ubJoinNote) end
  end
  if changed and #incoming==num("count") then
   if m.ubHostFocused then m.ubPendingServers=incoming
   else S.StoredServers={};S.StoredServerListRefresh(m.serverList,{servers=incoming,controller=controller}) end
  end
  if m.ubRestoreServer and not m.ubHostFocused then
   for row,entry in ipairs(S.Servers) do if entry.id==m.ubRestoreServer then S.SelectedIndex=row;S.HasSelected=true;S.FocusSelected=true;m.serverList:generate(row);m.ubRestoreServer=nil;break end end
   if num("busy")==0 then m.ubRestoreServer=nil end
  end
  if CoD.UnboundQuickSelection then
   for row,entry in ipairs(S.Servers) do
    if entry.id==CoD.UnboundQuickSelection and entry.epoch==num("epoch") then
     CoD.UnboundQuickSelection=nil;S.SelectedIndex=row;S.HasSelected=true;S.FocusSelected=true
     m.serverList:generate(row);if CoD.UnboundQuickJoin then CoD.UnboundQuickJoin=nil;S.JoinServer(m.serverList,{controller=controller}) end;break
    end
   end
  end
  for i=0,num("count")-1 do if not snapshot[i] then set("page",math.floor(i/8));break end end
  m.ubStatus:setText(m.ubJoinNote or (m.ubCheck and "Checking lobby availability...") or read("status"))
  m.ubProgress:setText(string.format(read("source")=="UNC" and "UNC pages %d/%d | %d servers | %d request errors" or "%d/%d | %d sessions | %d failed",num("scan_done"),num("scan_total"),num("count"),num("scan_errors")))
 end)
 set("controller",controller);set("active",1);set("page",0);set("occluded",0);set("detail_selected",0);set("detail_visible","")
 set("request",num("request")%1000000+1)
 m.ubTimer=LUI.UITimer.new(250,"ub_pb_poll",false,m);m:addElement(m.ubTimer)
 return m
end

LUI.createMenu.UnboundProtariumSessionInfo=function(controller)
 local m=CoD.Menu.New("UnboundProtariumSessionInfo");m:setOwner(controller);m:addLargePopupBackground();m:addTitle("UNC / SESSION DETAILS");m:addBackButton()
 m.ubInfo=label(m,0,CoD.Menu.TitleHeight+30,850,20,"")
 m.ubSource=label(m,0,CoD.Menu.TitleHeight+60,850,16,"")
 label(m,0,CoD.Menu.TitleHeight+90,850,18,read("source")=="UNC" and "Details come from the host heartbeat published to UNC." or "Live details need a responding host.")
 label(m,0,CoD.Menu.TitleHeight+120,850,18,read("source")=="UNC" and "Refreshes every 20 seconds. -- means ping is unavailable; full lobbies are dimmed." or "Stale details are cached.")
 label(m,0,CoD.Menu.TitleHeight+150,850,18,read("source")=="UNC" and "Join uses UNC rendezvous and the PC protocol; compatible maps are required." or "Host replies are unconfirmed.")
 return m
end

-- P7: fail closed outside online MainLobby; never edit local/start-game menus.
local state=CoD.UnboundProtariumP7
local function online()
    if not UIExpression or type(UIExpression.SessionMode_IsOnlineGame)~="function" then return false end
    local ok,value=pcall(UIExpression.SessionMode_IsOnlineGame,0)
    return ok and (value==1 or value==true)
end
local function protected(fn,...)
    local ok,err=pcall(fn,...)
    if not ok then state.errors=state.errors+1;state.lastError=tostring(err) end
end
local function ensure(pane)
    if not online() or not pane or not pane.body or not pane.body.buttonList then return end
    if pane.menuName and pane.menuName~="MainLobby" then return end
    local body=pane.body;local list=body.buttonList
    if body.matchmakingButton then body.matchmakingButton:setLabel("PROTARIUM MATCH") end
    -- Normal online has no UNC entry points. League Play was previously
    -- repurposed as Host Lobby; keep that obsolete slot removed as well.
    for _,button in pairs({pane.ubProtariumButton,pane.ubUNCHostButton,body.leaguePlayButton})do
        if button then button:close() end
    end
    pane.ubProtariumButton=nil;pane.ubUNCHostButton=nil
    list:setLayoutCached(false);LUI.UIVerticalList.UpdateNavigation(list)
end

local hookedTables={}
local function install()
    local main=CoD.MainLobby
    if not main or hookedTables[main] then return end
    local key="UpdateButtonPaneButtonVisibilty";local original=main[key]
    if type(original)~="function" then return end
    -- One hook per table: never wrap another add-on back and forth on every menu.
    main[key]=function(pane,...)
        local result=original(pane,...)
        if online() then protected(ensure,pane) end
        return result
    end
    hookedTables[main]=true
end
local originalNew=CoD.Menu.New
CoD.Menu.New=function(name,...)
    -- Always finish the unmodified constructor first. Added code cannot throw
    -- into local lobby creation, loading screens or console-started matches.
    if uncHosting and not uncConstructing and UIExpression.DvarString(0,"ub_unc_owned_party")~="1" and (name=="MainMenu" or name=="MainLobby" or name=="PrivateLocalGameLobby" or name=="PrivateOnlineGameLobby" or name=="SplitscreenGameLobby") then
        uncHosting=false;Engine.SetDvar("ub_unc_host","0")
    end
    local menu=originalNew(name,...)
    if name=="MainLobby" and online() then
        set("custom_host",0)
        local main=CoD.MainLobby
        if main and not main.ubPublicHostGuard and type(main.OpenCustomGamesLobby)=="function" then
            local original=main.OpenCustomGamesLobby
            main.OpenCustomGamesLobby=function(self,event)
                if not hostLaunch then set("custom_host",0) end
                return original(self,event)
            end
            main.ubPublicHostGuard=true
        end
    end
    if name=="PrivateOnlineGameLobby" and online() and num("custom_host")==1 then
        protected(function()
            local status=label(menu,300,0,560,14,"Preparing public listing...")
            status:setTopBottom(false,true,-68,-54)
            menu:registerEventHandler("ub_custom_listing_status",function()
                status:setText(read("host_status").." | Public playlist ID "..num("host_playlist"))
            end)
            menu:addElement(LUI.UITimer.new(500,"ub_custom_listing_status",false,menu))
        end)
    end
    if name=="MainLobby" and online() then
        protected(install)
        protected(function()
            menu:registerEventHandler(hostEvent,function(self,event)
                if online() then mainMenu=self;currentBrowser=nil;openHostSetup(self,event.controller,false) end
            end)
            menu:registerEventHandler(eventName,function(self,event)
                if online() then mainMenu=self;self:openPopup(identity,event.controller) end
            end)
        end)
    end
    return menu
end

-- Wii U UNC front end. Included after the existing browser module.
-- Keep the native open_main_lobby_requested handler intact: the second button
-- dispatches to that exact handler, including its platform online checks.
local frontendIdentity="UnboundOnline"
local frontendEvent="ub_open_unbound_online"
-- UNC-only sprite layer on the native Zombies globe. No asset replacement.
local function attachZombieActivity(menu,controller)
 if not CoD.isZombie or not CoD.GameGlobeZombie or not CoD.GameGlobeZombie.gameGlobe then return end
 local globe=CoD.GameGlobeZombie.gameGlobe
 local layer=LUI.UIElement.new()
 layer:setLeftRight(true,true,0,0);layer:setTopBottom(true,true,0,0)
 menu:addElement(layer)
 local dots,generation={},nil
 local lastStatus
 local function status(value)
  if lastStatus~=value then lastStatus=value;Engine.SetDvar("ub_unc_zm_dots_status",value) end
 end
 local projectedRadius=CoD.GameGlobeZombie.CornerRadius
 local material=RegisterMaterial("lui_glow_point")
 status("attached")
 menu.ubZombieDots=layer
 menu:registerEventHandler("ub_zombie_activity",function(self)
  if self.ubFrontClosed then return true end
  local visible=not self.ubFrontOccluded and UIExpression.DvarString(controller,"ub_unc_zm_heat_ready")=="1"
  if layer.ubVisible~=visible then layer.ubVisible=visible;layer:setAlpha(visible and 1 or 0) end
  if not visible then status(self.ubFrontOccluded and "occluded" or "waiting_heatmap");return true end
  if type(globe.getRect)=="function" and type(menu.getRect)=="function" then
   local gl,gt,gr,gb=globe:getRect();local ml,mt,mr,mb=menu:getRect()
   if gl and gt and gr and gb and ml and mt and mr and mr~=ml then
    local scale=864/(mr-ml)
    projectedRadius=(gr-gl)*scale/2
    local left,right=(gl-ml)*scale,(gr-ml)*scale
    local top,bottom=(gt-mt)*scale,(gb-mt)*scale
    if layer.ubLeft~=left or layer.ubRight~=right then
     layer.ubLeft,layer.ubRight=left,right;layer:setLeftRight(true,false,left,right)
    end
    if layer.ubTop~=top or layer.ubBottom~=bottom then
     layer.ubTop,layer.ubBottom=top,bottom;layer:setTopBottom(true,false,top,bottom)
    end
   end
  end
  local gen=UIExpression.DvarString(controller,"ub_unc_zm_heat_generation")
  if generation~=gen then
   generation=gen
   local used=0
   for y=0,17 do
    local row=UIExpression.DvarString(controller,"ub_unc_zm_heat_"..y) or ""
    for x=0,35 do
     local v=#row==72 and tonumber(string.sub(row,x*2+1,x*2+2),16) or 0
     if v and v>0 then
      used=used+1
      local d=dots[used]
      if not d then d=LUI.UIImage.new();d:setImage(material);d:setRGB(1,1,1);layer:addElement(d);dots[used]=d end
      local lat=(-85+y*10)*math.pi/180;local lon=(-175+x*10)*math.pi/180
      d.wx=math.cos(lat)*math.sin(lon);d.wy=math.sin(lat);d.wz=math.cos(lat)*math.cos(lon)
      d.size=2+math.min(v,100)/50;d.used=true
     end
    end
   end
   Engine.SetDvar("ub_unc_zm_dots_count",used)
   layer.ubDotCount=used
   for i=used+1,#dots do dots[i].used=false;dots[i]:setAlpha(0) end
  end
  local pitch,yaw,roll=globe:getShaderVector2()
  if not pitch or not yaw or not roll then status("missing_rotation");return true end
  status((layer.ubDotCount or 0)>0 and "rendering" or "empty_heatmap")
  local cy,sy=math.cos(yaw),math.sin(yaw)
  local cp,sp=math.cos(pitch),math.sin(pitch)
  local cr,sr=math.cos(roll),math.sin(roll)
  local radius=projectedRadius
  for i=1,layer.ubDotCount or 0 do
   local d=dots[i]
   local x=d.wx*cy+d.wz*sy;local z=-d.wx*sy+d.wz*cy
   local y=d.wy*cp-z*sp;z=d.wy*sp+z*cp
   local sx=(x*cr-y*sr)*radius;local sy=-(x*sr+y*cr)*radius
   local size=d.size
   d:beginAnimation("ub_zm_dot_motion",16)
   d:setLeftRight(false,false,sx-size,sx+size);d:setTopBottom(false,false,sy-size,sy+size)
   d:setAlpha(math.max(0,math.min(1,z*8)))
  end
  return true
 end)
 menu:addElement(LUI.UITimer.new(16,"ub_zombie_activity",false,menu))
 local close=menu.close
 menu.close=function(self,...)layer:close();return close(self,...)end
end

local function showStockMpGlobe(menu)
 if menu and menu.ubFrontLeaving then return end
 -- Retail main.lua owns the material, shader vectors, animation callbacks and
 -- native population texture. Reuse its shared element exactly as Lobby.New.
 Engine.SetDvar("ub_unc_globe","1")
 if CoD.isZombie then
  local z=CoD.GameGlobeZombie
  if z and z.gameGlobe and z.MoveToCornerJoinLobby then
   if menu then z.gameGlobe.currentMenu=menu end
   z.gameGlobe:completeAnimation()
   z.MoveToCornerJoinLobby()
   -- Native helper starts a long rotation; do not append visibility to it.
   z.gameGlobe:completeAnimation()
   z.gameGlobe:setAlpha(1)
   z.gameGlobe:setShaderVector(0,2,2,0,0)
   z.gameGlobe:setShaderVector(2,z.ShaderVector2X,z.ShaderVector2YMin,z.ShaderVector2Z,0)
   z.RotateMaxLoopAnim((z.ShaderVector2YMax-z.ShaderVector2YMin)/z.SelfRotationSpeed)
   z.gameGlobe.shown=true
  end
 end
 if not CoD.isZombie and ShowGlobe and not (CoD.globe and CoD.globe.shown) then ShowGlobe() end
end
local function openUncEditor(menu,controller,name)
 local required=tonumber(UIExpression.DvarString(controller,"ub_unc_cac_lock")) or 0
 if name=="CACChooseClass" and required>0 then
  if menu.uncClassButton then menu.uncClassButton:setLabel("CREATE A CLASS    /    LEVEL "..required) end
  return true
 end
 -- Match the profile context of retail SwitchToSystemLinkGame. Do not run
 -- SwitchToSystemLinkLobby: it also resets rules and starts host parties.
 Engine.SessionModeSetOnlineGame(false)
 Engine.SessionModeSetSystemLink(true)
 Engine.GameModeSetMode(CoD.GAMEMODE_PRIVATE_MATCH,false)
 Engine.SetDvar("ub_unc_editor","1")
 return menu:openPopup(name,controller)
end
local function uncRead(k) return UIExpression.DvarString(owner,"ub_unc_"..k) or "" end
-- UNC example: leaderboards/ppc-boards.lua
-- M52: UNC's own profile in the menus (RPL F121). The RPL keeps a saved profile for UNC, apart from the game's online
-- stats, and says what it holds in dvars: ub_unc_profile (earned, unlockall, or empty when none is mounted),
-- ub_unc_level, ub_unc_prestige, ub_unc_xp, ub_unc_prestige_ok. The menu writes two: ub_unc_unlock_all (0 or 1: which
-- profile) and ub_unc_prestige_do (1: take Prestige). The RPL acts on both within a second, in the menus only.
local function unlockAllOn()
 if uncRead("role")=="guest" then return uncRead("effective_unlock")=="1" end
 return uncRead("unlock_all")=="1"
end
-- The stock Barracks, on UNC's profile: what the Windows build's installUncBarracks does, with the RPL's dvars where
-- Windows asks its own bindings. Everything stock is put back to its own behaviour whenever this Barracks is not the
-- one on screen (active()). The Unlock All card: the profile is swapped by the RPL up to a second after the dvar is
-- written, and replacing the focused carousel inside its own input event froze the Windows build, so the cards are
-- rebuilt by a timer a second and a half later.
local uncBarracks={}
local function installUncBarracks()
 if uncBarracks.installed then return end
 require("T6.Menus.Barracks")
 local barracks=CoD.Barracks
 local createBarracks,createCareer=LUI.createMenu.Barracks,LUI.createMenu.CRCareer
 local addCarousels,addLine,miniBoard=barracks.AddCarousels,barracks.AddDecorativeLine,barracks.SetMiniLeaderboardCache
 local canRankUp,prestigeAvail,customMatch=CoD.CanRankUp,CoD.PrestigeAvail,CoD.IsLeagueOrCustomMatch
 local opening,career=false,nil
 local function active()
  local menu=uncBarracks.menu
  return opening or (menu and menu:getParent()~=nil) or (career and career:getParent()~=nil) or false
 end
 local function openLocal(action,...)
  local previous=opening;opening=true
  local ok,result=pcall(action,...)
  opening=previous
  if not ok then error(result,0) end
  return result
 end
 local function caption()
  local prefix=uncRead("role")=="guest" and "HOST " or ""
  return prefix..(unlockAllOn() and "UNLOCK ALL: ON" or "UNLOCK ALL: OFF")
 end
 CoD.CanRankUp=function(controller)
  if active() then return uncRead("level")~="" end
  return canRankUp and canRankUp(controller)
 end
 CoD.PrestigeAvail=function(controller)
  if active() then return uncRead("prestige_ok")=="1" end
  return prestigeAvail and prestigeAvail(controller)
 end
 CoD.IsLeagueOrCustomMatch=function(...)
  if active() then return false end
  return customMatch and customMatch(...)
 end
 -- The stock Prestige confirmation runs this command; for UNC's profile the RPL does the reset.
 for _,name in ipairs({"Exec","ExecNow"}) do
  local original=Engine[name]
  if original then Engine[name]=function(controller,command,...)
   if command=="exec mp/prestige_reset.cfg" and active() then Engine.SetDvar("ub_unc_prestige_do","1");return end
   return original(controller,command,...)
  end end
 end
 if miniBoard then barracks.SetMiniLeaderboardCache=function(...) if not active() then return miniBoard(...) end end end
 if addLine then barracks.AddDecorativeLine=function(menu,...)
  if active() then
   if menu.uncHasBarracksLine then return end
   menu.uncHasBarracksLine=true
  end
  return addLine(menu,...)
 end end
 barracks.AddCarousels=function(menu,list,controller)
  if not active() or (CoD.CRCommon and CoD.CRCommon.OtherPlayerCRMode) or barracks.ShowLeagueTeamsOnly then return addCarousels(menu,list,controller) end
  barracks.AddChallengesCarousel(Engine.Localize("MENU_CHALLENGES_CAPS"),list,controller)
  -- The career card reads the profile. The other combat-record cards need match history and sorting the profile does not have.
  local restore={}
  for _,suffix in ipairs({"Summary","Gamemodes","Medals","Weapons","Equipment","Scorestreaks"}) do
   local name="AddCombatRecord"..suffix.."Card"
   restore[name]=barracks[name];barracks[name]=function() end
  end
  local previousXuid=CoD.CRCommon and CoD.CRCommon.CurrentXuid
  if CoD.CRCommon then CoD.CRCommon.CurrentXuid="0" end
  local ok,err=pcall(function()
   local title=Engine.Localize("MENU_COMBAT_RECORD_CAPS")
   if unlockAllOn() then
    local record=list:addCardCarousel(title)
    barracks.SetupCardCarouselTitleTextPosition(record,list)
    record:registerEventHandler("card_gain_focus",barracks.CombatRecordCarouselCardGainFocus)
    barracks.AddCombatRecordCareerCard(record,controller)
   else
    barracks.AddCombatRecordCarousel(title,list,controller)
   end
  end)
  for name,original in pairs(restore) do barracks[name]=original end
  if not ok then
   if CoD.CRCommon then CoD.CRCommon.CurrentXuid=previousXuid end
   error(err,0)
  end
  barracks.AddPrestigeCarousel(Engine.Localize("MPUI_PRESTIGE_MODE_CAPS"),list,controller)
-- UNC example: achievements/ppc-carousel.lua
  local options=list:addCardCarousel(Engine.Localize("MENU_OPTIONS_CAPS"))
  barracks.SetupCardCarouselTitleTextPosition(options,list)
  local card=options:addNewCard()
  barracks.SetupCarouselCard(card,caption())
  menu.uncUnlockCard=card
  card.popup=menu
  card.hintText=uncRead("role")=="guest" and "Only the host can change this setting." or "Use a separate profile with all weapons and scorestreaks available."
  card:setActionEventName("unc_barracks_unlock_all")
 end
 LUI.createMenu.Barracks=function(controller,...)
  local localProfile=active()
  local menu=createBarracks(controller,...)
  if localProfile then
   uncBarracks.menu=menu
   menu:registerEventHandler("unc_barracks_unlock_all",function(current,event)
    if uncRead("role")=="guest" then return true end
    if current.uncRefreshPending then return true end
    local card=current.uncUnlockCard
    if CoD.CardCarousel and CoD.CardCarousel.GetCurrentCarouselInfo then barracks.CurrentCarouselInfo=CoD.CardCarousel.GetCurrentCarouselInfo(card) end
    Engine.SetDvar("ub_unc_unlock_all",unlockAllOn() and "0" or "1")
    if card then card.titleText=caption();if card.title then card.title:setText(card.titleText) end end
    current.uncRefreshPending=true
    current:addElement(LUI.UITimer.new(1500,"unc_refresh_profile_cards",true,current))
    return true
   end)
   menu:registerEventHandler("unc_refresh_profile_cards",function(current)
    current.uncRefreshPending=nil
    if current:getParent() and uncBarracks.menu==current then
     -- Only Barracks follows the profile: the stock list update would repopulate the menu underneath as well.
     local ok,err=pcall(function() current.cardCarouselList:close();barracks.AddCardCarouselList(current,controller) end)
     if not ok then Engine.SetDvar("ub_ui_lobby_error","barracks refresh: "..tostring(err)) end
    end
    return true
   end)
  end
  return menu
 end
 if createCareer then LUI.createMenu.CRCareer=function(controller,...)
  local menu=createCareer(controller,...)
  if active() then
   career=menu
   local back=menu.goBack
   if back then menu.goBack=function(current,...) return openLocal(back,current,...) end end
  end
  return menu
 end end
 uncBarracks.open=function(menu,event)
  if not CoD.MainLobby then require("T6.MainLobby") end
  local available=CoD.MainLobby.OnlinePlayAvailable
  CoD.MainLobby.OnlinePlayAvailable=function() return 1 end
  local ok,result=pcall(openLocal,CoD.MainLobby.OpenBarracks,menu,event)
  CoD.MainLobby.OnlinePlayAvailable=available
  if not ok then error(result,0) end
  return result
 end
 uncBarracks.active=active
 uncBarracks.installed=true
end
-- BARRACKS, from UNC ONLINE or from the matchmaking lobby. A failure is noted for the support log and leaves the menu as it was.
local function openUncBarracks(menu,controller)
 if uncRead("profile")=="" then return true end                 -- no profile mounted (an RPL before F121): nothing to show
 Engine.SessionModeSetOnlineGame(false)
 Engine.SessionModeSetSystemLink(true)
 local ok,err=pcall(function() installUncBarracks();return uncBarracks.open(menu,{controller=controller,name="open_barracks"}) end)
 if not ok then Engine.SetDvar("ub_ui_lobby_error","barracks: "..tostring(err)) end
 return true
end
-- The stock match report, once, when the RPL has made one for the match just played (AfterActionReportStats.valid and
-- lobbyPopup "summary" in UNC's profile), as the Windows build's openCompletedReport.
local function openUncReport(menu,controller)
 if CoD.isZombie or uncRead("profile")~="earned" then return end
 local ok,err=pcall(function()
  local stats=Engine.GetPlayerStats(controller)
  local report=stats and stats.AfterActionReportStats
  if not report or report.lobbyPopup:get()~="summary" then return end
  local valid=report.valid:get()
  if not valid or valid==0 then return end
  require("T6.Menus.AfterActionReportMenu")
  CoD.AfterActionReport.OpenAfterActionReport(menu,controller)
  report.lobbyPopup:set("public")
 end)
 if not ok then Engine.SetDvar("ub_ui_lobby_error","report: "..tostring(err)) end
end
-- A lobby row's level number. The stock System Link row leaves room for the rank and waits for online player info
-- before showing it; the number is there (the party list carries it), so show it, as the Windows build does.
local function uncRankCell(row,data)
 if not row or not data or not data.xuid then return end
 local level=tonumber(data.rank)
 if data.isLocal==1 then level=tonumber(uncRead("level")) or level end
 if not level or level<1 then return end
 if not row.rankNumber then
  local font=CoD.PlayerListRow.Font
  local height=CoD.textSize[font]
  row.rankNumber=LUI.UIText.new()
  row.rankNumber:setLeftRight(true,false,5,30)
  row.rankNumber:setTopBottom(false,false,-height/2,height/2)
  row.rankNumber:setFont(CoD.fonts[font])
  row:addElement(row.rankNumber)
 end
 row.rankNumber:setText(tostring(level))
 row.rankNumber:setAlpha(1)
 if row.rankIcon and data.rankIcon then row.rankIcon:setAlpha(1) end
end
-- M54: what a match shows (RPL F123), as the Windows build's two HUD chunks (lui_cod_init.cpp). This script runs in the
-- match's menu VM too. The Windows build asks native routines; here the RPL publishes the same answers as dvars:
--   ub_unc_ranks    "" = not a UNC Multiplayer match (the game's own scoreboard values stay); otherwise "u;" and then
--                   <client>=<level>.<Prestige>; for every player whose rank the host forwards
--   ub_unc_mm_lock  1 while the host has locked the teams (a matchmaking match)
--   ub_unc_owner    the controller whose earned profile is mounted; that player's own row shows the profile's level,
--                   which also covers a host that forwards no ranks
local function matchRead(k) return UIExpression.DvarString(nil,"ub_unc_"..k) or "" end
local function uncScoreboardRank(self)
 if not self.rankText or not self.rankIcon or self.clientNum==nil or self.scoreboardIndex==nil then return end
 local ranks=matchRead("ranks")
 if ranks=="" then return end
 if not CoD.UnboundMatchRows then CoD.UnboundMatchRows=true;Engine.SetDvar("ub_ui_match_rows","1") end      -- M57: for the support log
 local level,prestige
 local owner=tonumber(matchRead("owner"))
 if owner and matchRead("profile")=="earned" and Engine.GetClientNum then
  local ok,mine=pcall(Engine.GetClientNum,owner)
  if ok and mine==self.clientNum then level,prestige=tonumber(matchRead("level")),tonumber(matchRead("prestige")) end
 end
 if not level then
  local l,p=string.match(ranks,";"..tostring(self.clientNum).."=(%d+)%.(%d+);")
  level,prestige=tonumber(l),tonumber(p)
 end
 if not level or level<1 or level>55 or not prestige or prestige>11 then
  self.rankText:setText("");self.rankIcon:setAlpha(0);return          -- not known: clear what a reused row showed
 end
 self.rankText:setText(prestige==tonumber(CoD.MAX_PRESTIGE) and "" or tostring(level))   -- the last Prestige shows its icon alone
 local name=UIExpression.TableLookup(nil,CoD.rankIconTable or "mp/rankIconTable.csv",0,level-1,prestige+1)
 if name and name~="" then self.rankIcon:setImage(RegisterMaterial(name));self.rankIcon:setAlpha(1) else self.rankIcon:setAlpha(0) end
end
-- Called when the script loads and from the root's half-second tick: the match's scripts may be loaded after this one.
CoD.UnboundMatchUi=function()
 local lobby=rawget(CoD,"GameLobby")
 if lobby and type(lobby.Button_CAC)=="function" and lobby.Button_CAC~=lobby.ubCac then
  local open=lobby.Button_CAC
  lobby.ubCac=function(menu,event)
   if not CoD.isZombie and (tonumber(matchRead("cac_lock")) or 0)>0 then return true end
   return open(menu,event)
  end
  lobby.Button_CAC=lobby.ubCac
 end
 local camo=rawget(CoD,"CACCamo")
 if camo and type(camo.AddCamos)=="function" and camo.AddCamos~=camo.ubList then
  local original=camo.AddCamos
  camo.ubList=function(...)
   if CoD.isZombie or matchRead("profile")~="earned" then return original(...) end
   local saved=rawget(UIExpression,"IsSignedInToLive")
   rawset(UIExpression,"IsSignedInToLive",function() return 1 end)
   local ok,result=pcall(original,...)
   rawset(UIExpression,"IsSignedInToLive",saved)
   if not ok then error(result,0) end
   return result
  end
  camo.AddCamos=camo.ubList
 end
 local change=rawget(CoD,"ChangeClass")
 if change and type(change.AddButton)=="function" and change.AddButton~=change.ubLocked then
  local add=change.AddButton
  change.ubLocked=function(menu,c,text,action,disabled,className,...)
   if not CoD.isZombie and className==nil and (tonumber(matchRead("cac_lock")) or 0)>0 then disabled=true end
   return add(menu,c,text,action,disabled,className,...)
  end
  change.AddButton=change.ubLocked
 end
 local row=rawget(CoD,"ScoreboardRow")
 if row and type(row.setClient)=="function" and not row.ubRanks then
  row.ubRanks=true;Engine.SetDvar("ub_ui_match_hooks","rows;"..(rawget(CoD,"Class") and rawget(CoD,"Class").ubTeamLock and "class;" or ""))   -- M57
  local setClient=row.setClient
  row.setClient=function(self,...)
   local result=setClient(self,...)
   if uncIcons then
    local a,b,c,d,mode,mine=...
    local ok,err=pcall(uncIcons.score,self,mine,mode)
    if not ok then Engine.SetDvar("ub_ui_lobby_error","badge: "..tostring(err)) end
   end
   local ok,err=pcall(uncScoreboardRank,self)
   if not ok then Engine.SetDvar("ub_ui_lobby_error","scoreboard: "..tostring(err)) end
   return result
  end
  -- a row made from now on uses the wrapped routine, also if the stock script hands it its own copy
  local new=row.new
  if type(new)=="function" then row.new=function(...)
   local made=new(...)
   if type(made)=="table" and made.setClient==setClient then made.setClient=row.setClient end
   return made
  end end
 end
 local class=rawget(CoD,"Class")
 if class and type(class.AddButton)=="function" and not class.ubTeamLock then
  class.ubTeamLock=true;Engine.SetDvar("ub_ui_match_hooks",(rawget(CoD,"ScoreboardRow") and rawget(CoD,"ScoreboardRow").ubRanks and "rows;" or "").."class;")   -- M57
  local addButton=class.AddButton
  class.AddButton=function(menu,label,action,...)
   if action=="open_chooseTeam" and matchRead("mm_lock")=="1" then return end
   return addButton(menu,label,action,...)
  end
 end
end
pcall(CoD.UnboundMatchUi)
-- M54: end of the match block
-- M60: matchmaking player actions, as the Windows build (pc_index_browser.lua's FriendPopup and KickPlayerPopup, net_direct_client.cpp's
-- NetDirect_MatchmakingBlocksHostKick). In a UNC Find Match session nobody kicks, the host included; Mute and Unmute stay as the stock
-- popup offers them (CoD.canMutePlayer: any other player of the current session). The stock popup adds Kick Player when
-- CoD.canKickPlayer says so, and its confirmation runs the kick from CoD.KickPlayerPopup.Button_Yes: both are wrapped. The second is
-- judged when Yes is pressed, so a confirmation opened before the session became a matchmaking one does not kick either. An ordinary
-- hosted lobby is untouched. This script runs in the match's VM too, and the stock scripts arrive later: called again from the root's tick.
CoD.UnboundPlayerActions=function()
 local function get(k)return UIExpression.DvarString(0,k) or "" end
 local function matchmaking()
  if UIExpression.SessionMode_IsOnlineGame then local v=UIExpression.SessionMode_IsOnlineGame(0);if v==1 or v==true then return false end end
  return get("net_matchmaking_playlist")~="" and (get("ub_unc_host")=="1" or get("ub_dc_active")=="1")
 end
 local function count(k)Engine.SetDvar(k,(tonumber(get(k)) or 0)+1)end
 local canKick=rawget(CoD,"canKickPlayer")
 if type(canKick)=="function" and not rawget(CoD,"UnboundCanKickStock") then
  CoD.UnboundCanKickStock=canKick
  CoD.canKickPlayer=function(...)if matchmaking() then return false end;return canKick(...)end
 end
 local popup=rawget(CoD,"KickPlayerPopup")
 if type(popup)=="table" and type(popup.Button_Yes)=="function" and not popup.UnboundYesStock then
  local yes=popup.Button_Yes;popup.UnboundYesStock=yes
  popup.Button_Yes=function(self,event)
   if matchmaking() then
    count("ub_ui_kick_refused")
    if self and self.processEvent then self:processEvent({name="closeallpopups",controller=event and event.controller}) end
    return true
   end
   return yes(self,event)
  end
 end
end
pcall(CoD.UnboundPlayerActions)
-- M60: end of the player actions block
-- M61: UNC's message of the day, the menu's side of the Windows lane's WIIU_MOTD_HANDOFF.md (the user, 2026-11-30: "also
-- do this"). F133 does the request and keeps what was acknowledged (unc_motd.c); this block asks it when UNC ONLINE is
-- entered, looks four times a second whether its thread is done (nothing is sent by looking), and shows a message that
-- has not been acknowledged in the game's own MOTD screen: the stock constructor reads Engine.GetMOTD, which is given
-- the headline and the body for the length of that one call (version 0, no picture, no banner, no action, so the stock
-- Accept marks nothing as viewed with the game's service). Accept and Back both close that one popup, once, and say so
-- to the RPL; focus goes back to UNC ONLINE. Shown only while UNC ONLINE is on top and takes input: an answer that
-- comes after the player went on is not shown (the next entry asks again, or gets the last answer inside a minute).
-- If the stock screen cannot be built here, a plain screen of this block's own shows the same text. With an RPL before
-- F133 the request answers "" and nothing happens. Nothing in the tick can raise: an error in a timer handler is fatal
-- on the Wii U.
do
local M={}
CoD.UnboundMotd=M
local probe
local function ask(request)
 local ok,r=pcall(function() if not probe then probe=LUI.UIElement.new() end;return probe:setupCustomMaps(request) end)
 return ok and type(r)=="string" and r or ""
end
local function text(key,english)
 local ok,v=pcall(Engine.Localize,key)
 if not ok or type(v)~="string" or v=="" or string.find(v,key,1,true) then return english end
 return v
end
-- "motd\n<state>\n<revision>\n<headline>\n<body>": the body is everything after the fourth line feed, line feeds and all
local function read(answer)
 local a=string.find(answer,"\n",1,true);if not a or string.sub(answer,1,a-1)~="motd" then return nil end
 local b=string.find(answer,"\n",a+1,true);if not b then return nil end
 local c=string.find(answer,"\n",b+1,true);if not c then return nil end
 local d=string.find(answer,"\n",c+1,true);if not d then return nil end
 return {state=string.sub(answer,a+1,b-1),rev=string.sub(answer,b+1,c-1),title=string.sub(answer,c+1,d-1),body=string.sub(answer,d+1)}
end
M.read=read
local function onTop(home)
 if not (home and home.getParent and home:getParent()) or home.m_inputDisabled or not home.openPopup then return false end
 local over=home.occludedBy
 return not (over and over.getParent and over:getParent())
end
function M.show(home,controller,r)
 if not onTop(home) then return false end
 local function open(name) local ok,p=pcall(function() return home:openPopup(name,controller) end);return ok and p or nil end
 local popup
 if type(LUI.createMenu.MOTD)~="function" then pcall(require,"T6.Menus.MOTD") end
 if type(LUI.createMenu.MOTD)=="function" and type(Engine.GetMOTD)=="function" then
  local stock=Engine.GetMOTD
  local given=pcall(function()
   Engine.GetMOTD=function() return {isValid=true,motdVersion=0,title=r.title,message=r.body,image="",bannerImage="",action="",actionString="",actionContext=0,
                                     bannerTitle="",bannerAction="",bannerActionString="",bannerActionContext=0} end
  end)
  if given then popup=open("MOTD") end
  pcall(function() Engine.GetMOTD=stock end)
 end
 if not popup then M.pending=r;popup=open("UnboundMotd");M.pending=nil end
 if not popup then return false end
 local closed=false
 local function done(self,event)
  if closed then return true end
  closed=true
  ask("motd_ack|"..r.rev)
  pcall(function() if self.goBack then self:goBack(controller) else CoD.Menu.goBack(self,controller) end end)
  return true
 end
 popup:registerEventHandler("motd_accept",done)
 popup:registerEventHandler("button_prompt_back",done)
 M.shown=(M.shown or 0)+1
 return true
end
-- UNC ONLINE was built: ask once for this visit, then look until the request is done.
function M.enter(home,controller)
 if not home or home.ubMotd then return end
 local s={looks=0}
 home.ubMotd=s
 if not read(ask("motd")) then s.done=true;return end
 home:registerEventHandler("ub_motd_tick",function(self)
  pcall(function()
   if s.done then return end
   s.looks=s.looks+1
   local r=read(ask("motd_poll"))
   if not r or s.looks>80 then s.done=true;return end        -- twenty seconds: the request itself gives up after twelve
   if r.state=="pending" then return end
   s.done=true
   if r.state=="show" then M.show(self,controller,r) end
  end)
  return true
 end)
 home:addElement(LUI.UITimer.new(250,"ub_motd_tick",false,home))
end
-- The plain screen, for a game whose own MOTD screen cannot be built here.
LUI.createMenu.UnboundMotd=function(controller)
 local r=M.pending or {title="",body=""}
 local m=CoD.Menu.New("UnboundMotd");m:setOwner(controller);m:addLargePopupBackground()
 m:addTitle(text("MENU_MESSAGE_OF_THE_DAY","MESSAGE OF THE DAY"));m:addBackButton()
 local top=CoD.Menu.TitleHeight+30
 local function words(y,size,font,s)
  local t=LUI.UIText.new({leftAnchor=true,rightAnchor=true,left=0,right=0,topAnchor=true,bottomAnchor=false,top=y,bottom=y+size,font=font,alignment=LUI.Alignment.Left})
  t:setText(s);m:addElement(t);return t
 end
 m.ubHead=words(top,CoD.textSize.Big,CoD.fonts.Big,r.title)
 m.ubBody=words(top+CoD.textSize.Big+14,CoD.textSize.Default,CoD.fonts.Default,r.body)
 local list=CoD.ButtonList.new();m.buttonList=list;list:setLeftRight(true,false,0,380);list:setTopBottom(true,false,top+340,top+400);m:addElement(list)
 local b=list:addButton(text("MENU_MOTD_ACCEPT","Roger That"))
 b:registerEventHandler("button_action",function(self,event) m:processEvent({name="motd_accept",controller=controller});return true end)
 list:processEvent({name="gain_focus",controller=controller})
 return m
end
end
-- M61: end of the message of the day block
-- M52: end of the profile block
local function quickPanels(m,controller)
local function quickRecord(record)
 local prefix,suffix=string.match(record,"^(.*)|(-?%d+)$")
 local ping=tonumber(suffix) or -1
 if prefix then record=prefix end
 local id,token,ep,name,map,mode,count,max,lock,state,plat,mod=string.match(record,"^([^|]+)|([^|]+)|(%d+)|([^|]*)|([^|]*)|([^|]*)|(%d+)|(%d+)|(%d+)|([^|]+)|([^|]*)|([^|]*)$")
 if not id then return nil end
 name=string.gsub(name,"%s*%[match%]$","");name=string.gsub(name,"%s*%[lobby%]$","")
 return {id=id,token=tonumber(token),epoch=tonumber(ep),host=name,map=map,mode=mode,count=tonumber(count),maxplayers=tonumber(max),lock=lock=="1",state=state,plat=plat,mod=mod,ping=ping}
end
local quickKeys={"top0","top1","top2","top3","recent0","recent1","recent2"}
local previous,entries={},{}
local previousStatus,previousBusy,previousIndexer
local function joinLobby(menu,c,s)
 mainMenu=menu
 CoD.UnboundPad(c)
 -- The browser does the lookup out of sight; the connecting screen is the first thing shown.
 local anim=CoD.Menu.disablePopupOpenCloseAnim;CoD.Menu.disablePopupOpenCloseAnim=true
 local b=menu:openPopup(identity,c)
 CoD.Menu.disablePopupOpenCloseAnim=anim
 CoD.UnboundQuickSelection=s.id;CoD.UnboundQuickJoin=true
 if b then b:setAlpha(0);b:setBlur(false);b.ubHide=0;b.animateOutAndGoBack=b.goBack end
end
-- F86: the friends list joins a UNC friend's lobby by its ID, the same way.
CoD.UnboundJoinById=function(menu,c,id)joinLobby(menu,c,{id=id})end

local ORANGE = {1, 0.6, 0.2}
local GREEN = {0.55, 0.85, 0.45}
local YELLOW = {1, 0.85, 0.35}
local RED = {1, 0.4, 0.35}
local WHITE = {1, 1, 1}
local GREY = {0.6, 0.6, 0.6}

local function tint(element, color, alpha)
	element:setRGB(color[1], color[2], color[3])
	element:setAlpha(alpha or 1)
end

local function cut(text, n)
	if string.len(text) <= n then return text end
	return string.sub(text, 1, n - 3) .. "..."
end

local modeNames={tdm="Team Deathmatch",dm="Free-for-All",dom="Domination",sd="Search & Destroy",dem="Demolition",ctf="Capture the Flag",conf="Kill Confirmed",koth="Hardpoint",gun="Gun Game",hq="Headquarters",oneflag="One Flag CTF",sas="Sticks and Stones",shrp="Sharpshooter",oic="One in the Chamber",zclassic="Classic",zstandard="Survival",zgrief="Grief",zcleansed="Turned"}
local platNames={pc="PC",switch="Switch",android="Android",nx="Switch/Android",wiiu="Wii U",ps3="PS3",xbox="Xbox 360",x360="Xbox 360",nx2="Switch",apk="Android",mac="macOS",macos="macOS",ios="iOS",lin="Linux",linux="Linux",vita="Vita",lhh="Linux handheld"}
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
	if text==s.map then local cm=CoD.UnboundCustomMaps;if cm and cm.title then local ok,t=pcall(cm.title,s.map);if ok and t then text=t end end end
	return text
end
local function modeText(s) if s.mode=="" then return "Unknown game mode" end return modeNames[s.mode] or string.upper(s.mode) end
local function playerText(s) return s.count.."/"..s.maxplayers end
local function pingText(s) if s.ping>=0 then return tostring(s.ping).." ms" end return "N/A" end
local function platText(s) return platNames[s.plat] or (s.plat~="" and string.upper(s.plat) or "") end
local function isFull(s) return s.maxplayers>0 and s.count>=s.maxplayers end
local QUICK_WIDTH, QUICK_ROW, QUICK_GAP = 470, 54, 6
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

-- UNC's head count under the buttons: a beating dot while UNC answers, players online, lobbies listed.
local function onlineStats(menu)
	local w = LUI.UIElement.new()
	-- Shared MP/ZM footer: stop before the right-hand Recent/Popular column.
	w:setLeftRight(true, false, 0, 370)
	w:setTopBottom(false, true, -CoD.ButtonPrompt.Height - 66, -CoD.ButtonPrompt.Height - 16)
	menu:addElement(w)
	box(w, 0, 0, 370, 50, BLACK, 0.55)
	box(w, 0, 0, 4, 50, ORANGE, 1)
	w.dot = box(w, 16, 21, 24, 29, GREEN, 1)
	w.players = words(w, 28, 8, 94, 42, CoD.fonts.Big, LUI.Alignment.Right, WHITE, "--")
	words(w, 102, 12, 180, 27, CoD.fonts.Default, LUI.Alignment.Left, GREY, "PLAYERS")
	words(w, 102, 27, 180, 42, CoD.fonts.Default, LUI.Alignment.Left, GREY, "ONLINE")
	box(w, 184, 10, 185, 40, WHITE, 0.25)
	w.lobbies = words(w, 190, 8, 256, 42, CoD.fonts.Big, LUI.Alignment.Right, WHITE, "--")
	words(w, 264, 12, 366, 27, CoD.fonts.Default, LUI.Alignment.Left, GREY, "LOBBIES")
	words(w, 264, 27, 366, 42, CoD.fonts.Default, LUI.Alignment.Left, GREY, "ON UNC")
	w.beat = 0
	w.update = function(self)
		local players,lobbies=tonumber(uncRead("online_players")),tonumber(uncRead("online_lobbies"))
        if not (players and lobbies) then players,lobbies="--","--" end
        if self.previousPlayers~=players then self.previousPlayers=players;self.players:setText(tostring(players)) end
        if self.previousLobbies~=lobbies then self.previousLobbies=lobbies;self.lobbies:setText(tostring(lobbies)) end
		self.beat = 1 - self.beat
		pcall(function() self.dot:beginAnimation("beat", 900) end)
		if players ~= "--" then tint(self.dot, GREEN, self.beat == 1 and 1 or 0.3) else tint(self.dot, GREY, 0.6) end
	end
	w:update()
	return w
end

local function quickJoin(menu, controller)
	local p = LUI.UIElement.new()
	p:setLeftRight(false, true, -QUICK_WIDTH, 0)
	p:setTopBottom(true, false, CoD.Menu.TitleHeight + 12, CoD.Menu.TitleHeight + 572)
	menu:addElement(p)
	p.rows = {}
	local y = 0
	local function header(title)
		box(p, 0, y + 3, 4, y + 25, ORANGE, 1)
		words(p, 14, y + 1, 300, y + 27, CoD.fonts.Big, LUI.Alignment.Left, WHITE, title)
		box(p, 150, y + 14, QUICK_WIDTH, y + 15, WHITE, 0.2)
		y = y + 34
	end
	local function row()
		local b = LUI.UIButton.new({leftAnchor = true, rightAnchor = true, left = 0, right = 0,
			topAnchor = true, bottomAnchor = false, top = y, bottom = y + QUICK_ROW})
		p:addElement(b)
		box(b, 0, 0, QUICK_WIDTH, QUICK_ROW, BLACK, 0.5)
		b.glow = box(b, 0, 0, QUICK_WIDTH, QUICK_ROW, ORANGE, 0)
		b.bar = box(b, 0, 0, 4, QUICK_ROW, ORANGE, 0.35)
		b.name = words(b, 16, 6, QUICK_WIDTH - 205, 29, CoD.fonts.Default, LUI.Alignment.Left, WHITE)
		b.sub = words(b, 16, 30, QUICK_WIDTH - 112, 46, CoD.fonts.Default, LUI.Alignment.Left, GREY)
		b.ping = words(b, QUICK_WIDTH - 200, 9, QUICK_WIDTH - 112, 29, CoD.fonts.Default, LUI.Alignment.Right, GREY)
		b.count = words(b, QUICK_WIDTH - 108, 5, QUICK_WIDTH - 14, 31, CoD.fonts.Big, LUI.Alignment.Right, WHITE)
		b.tag = words(b, QUICK_WIDTH - 170, 31, QUICK_WIDTH - 14, 46, CoD.fonts.Default, LUI.Alignment.Right, GREY)
		b:registerEventHandler("button_over", function(self) if self.used then p.select(self) end; return true end)
		b:registerEventHandler("button_up", function() return true end)
		b:registerEventHandler("button_action", function(self, event) p.join(self, event.controller or controller); return true end)
		b:setAlpha(0)
		p.rows[#p.rows + 1] = b
		y = y + QUICK_ROW + QUICK_GAP
		return b
	end
	header("RECENT")
	p.recentEmpty = words(p, 16, y + 16, QUICK_WIDTH, y + 36, CoD.fonts.Default, LUI.Alignment.Left, GREY)
	p.recent = {}
	for i = 1, QUICK_RECENT do p.recent[i] = row() end
	y = y + 10
	header("POPULAR")
	p.popularEmpty = words(p, 16, y + 16, QUICK_WIDTH, y + 36, CoD.fonts.Default, LUI.Alignment.Left, GREY)
	p.popular = {}
	for i = 1, QUICK_POPULAR do p.popular[i] = row() end
	p.note = words(p, 0, y + 4, QUICK_WIDTH, y + 22, CoD.fonts.Default, LUI.Alignment.Left, ORANGE)
	p.setNote = function(text) p.noteText = text; p.note:setText(text) end

	local function paint(b, on)
		b.glow:setAlpha(on and 0.16 or 0)
		b.bar:setAlpha(on and 1 or 0.35)
	end
	-- The lobby's own buttons (its button pane), and the one in focus there.
	local function buttons()
		return menu.buttonList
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
			b = menu.uncActions and menu.uncActions[1] or (list and list:getFirstChild())
		end
		if b ~= nil then b:processEvent({name = "gain_focus", controller = controller}) end
		p.setNote("")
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
		if menu.m_inputDisabled or menu.ubFrontOccluded or b == nil or not b.used then return end
		if b.s == nil then p.setNote("\"" .. cut(b.host or "", 28) .. "\" is not listed right now."); return end
		p.setNote("Connecting to \"" .. cut(b.host or "", 28) .. "\"...")
		joinLobby(menu, c, b.s)
	end

	-- s: what the row names; live: the listed server a select joins (nil: not listed now).
	local function show(b, s, live)
		b.used, b.s, b.host = true, live, s.host
		b:setAlpha(live and 1 or 0.55)
		local info = live or s
		local name,badge=uncIcons.title(b,b.name,info,s.host,16,QUICK_WIDTH-205,23,-9.5,1,"")
		b.name:setText(name)
		local parts = {mapText(info), modeText(info)}
		if not badge and platText(info) ~= "" then parts[#parts + 1] = platText(info) end
		if live and live.mod ~= "" then parts[#parts + 1] = "Mod " .. live.mod end
		b.sub:setText(cut(table.concat(parts, " | "), 46))
		b.count:setText(live and playerText(live) or "")
        b.ping:setText(live and pingText(live) or "N/A")
        tint(b.ping,(not live or live.ping<0) and GREY or (live.ping<80 and GREEN or (live.ping<150 and YELLOW or RED)))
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
		uncIcons.hide(b)
		b.used, b.s, b.host = false, nil, nil
		b:setAlpha(0)
	end
	p.fill = function()
		local changed=false
		for i,key in ipairs(quickKeys) do
			local raw=uncRead(key)
			if previous[i]~=raw then
				previous[i]=raw;entries[i]=quickRecord(raw);changed=true
			end
		end
		local message,busy,indexer=read("status"),num("busy")~=0,UIExpression.DvarString(controller,"ub_unc") or ""
		local ready=uncIcons.available()
		if ready==p.ubHasAtlas and not changed and previousStatus==message and previousBusy==busy and previousIndexer==indexer then return end
		p.ubHasAtlas=ready
		previousStatus,previousBusy,previousIndexer=message,busy,indexer
		local all,byId={},{}
		for i=1,#quickKeys do
			local entry=entries[i]
			if entry and entry.token and not byId[entry.id] then
				byId[entry.id]=entry;all[#all+1]=entry
			end
		end
		local n = 0
		for i = 1, QUICK_RECENT do
			local recent=entries[QUICK_POPULAR+i]
			if not recent then break end
			local live=byId[recent.id]
			-- Wii U keeps session-ID identity; do not join a different host by name.
			n = n + 1
			show(p.recent[n], recent, live)
		end
		for i = n + 1, QUICK_RECENT do hide(p.recent[i]) end
		p.recentEmpty:setText(n == 0 and "Servers you join show up here." or "")
		local popular = {}
		for _, s in ipairs(all) do
			if not s.lock and not isFull(s) then popular[#popular + 1] = s end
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
			if indexer == "" then text = "No UNC server set (net_index)."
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


local stats=onlineStats(m);local quick=quickJoin(m,controller)
m.uncStats=stats;m.uncQuick=quick
local ticks=0
m:registerEventHandler("ub_front_quick_tick",function(self)
 if self.ubFrontClosed then return true end
 if self:getParent() then
  local above=self:getNextSibling()
  while above do if above.menuName then return true end;above=above:getNextSibling() end
  if self.occludedBy and self.occludedBy:getParent() then return true end
  if self.ubFrontOccluded or self.occludedBy or self.m_inputDisabled then
   self:processEvent({name="occlusion_change",occluded=false,controller=controller})
  end
  local list=self.buttonList
  if not self.m_inputDisabled and list and list.m_inputDisabled then
   CoD.ButtonList.EnableInput(list)
   list:dispatchEventToChildren({name="enable_input",controller=controller})
  end
  if not self.m_inputDisabled and not quick.selected and not quick.leftFocused() then quick.back() end
 end
 if self.ubFrontOccluded then return true end
 ticks=ticks+1
 if ticks%40==1 then set("request",num("request")%1000000+1) end
 if ticks%2==1 then stats:update() end
 quick.fill()
 return true
end)
m:addElement(LUI.UITimer.new(500,"ub_front_quick_tick",false,m))
local nativePad=CoD.Menu.GamepadButton
m:registerEventHandler("gamepad_button",function(self,e)
 if not self.m_inputDisabled and not self.ubFrontOccluded and e.down and e.qualifier~="mwheel" then
  local b=e.button
  if quick.selected then
   if b=="left" then if not e.buttonRepeat then quick.back() end;return true
   elseif b=="up" or b=="down" then quick.step(b=="up" and -1 or 1);return true
   elseif b=="primary" then if not e.buttonRepeat then quick.join(quick.selected,e.controller or controller) end;return true
   elseif b=="right" then return true end
  elseif b=="right" and not e.buttonRepeat and quick.firstRow() then quick.select(quick.firstRow());return true
  elseif (b=="up" or b=="down" or b=="primary") and self.uncActions and #self.uncActions>0 and (e.controller==nil or e.controller==controller) then
   local actions=self.uncActions
   local index=1
   for i,button in ipairs(actions) do if button:isInFocus() then index=i;break end end
   if b=="primary" then
    if not e.buttonRepeat then actions[index]:processEvent({name="button_action",controller=controller}) end
   else
    actions[index]:processEvent({name="lose_focus",controller=controller})
    index=(index-1+(b=="down" and 1 or -1))%#actions+1
    local target=actions[index];target:processEvent({name="gain_focus",controller=controller});quick.leftButton=target
   end
   return true
  end
 end
 return nativePad(self,e)
end)
local occlusion=CoD.Menu.OcclusionChange
m:registerEventHandler("occlusion_change",function(self,e)
 -- An occlusion change can arrive after close(). The stock handler still runs, because it clears the
 -- popup blur (updateBlur); only the browser's own state stays off.
 if self.ubFrontClosed then if occlusion then return occlusion(self,e) end return true end
 self.ubFrontOccluded=e.occluded==true or e.occluded==1
 Engine.SetDvar("ub_unc_front_active",self.ubFrontOccluded and "0" or "1")
 if self.ubFrontOccluded then if quick.selected then quick.select(nil);quick.restoreLeft=true end
 else
  Engine.SetDvar("ub_unc_editor","0")
  if quick.restoreLeft then quick.restoreLeft=nil;quick.back() end
  showStockMpGlobe(self)
 end
 local result;if occlusion then result=occlusion(self,e) end
 if not CoD.isZombie and CoD.globe and CoD.globe.setShaderVector then CoD.globe:setShaderVector(0,2,2,0,0) end
 return result
end)
local oldClose=m.close
m.close=function(self,...)
 Engine.SetDvar("ub_unc_editor","0");self.ubFrontClosed=true;Engine.SetDvar("ub_unc_front_active","0");Engine.SetDvar("ub_unc_globe","0")
 return oldClose(self,...)
end
Engine.SetDvar("ub_unc_front_active","1")
m:processEvent({name="ub_front_quick_tick"})

end
local function frontButton(menu,text,action)
 local b=menu.buttonList:addButton(text)
 menu.uncActions=menu.uncActions or {};table.insert(menu.uncActions,b)
 b:registerEventHandler("button_action",function(self,e)
  if menu.m_inputDisabled then return true end
  local c=e and e.controller or menu:getOwner();CoD.UnboundPad(c)
  action(menu,c);return true
 end)
 return b
end
LUI.createMenu[frontendIdentity]=function(controller)
 Engine.SetDvar("ub_unc_editor","0")
 Engine.SetDvar("ub_unc_home","1") -- M40: UNC Online is where an error returns to (errorReturn)
 local m=CoD.Menu.New(frontendIdentity);m:setOwner(controller)
 m:setPreviousMenu("MainMenu");m:addTitle("UNC ONLINE");m:addBackButton()
 m:addSelectButton()
 m.buttonList=CoD.ButtonList.new()
 m.buttonList:setLeftRight(true,false,0,410)
 m.buttonList:setTopBottom(true,false,CoD.Menu.TitleHeight+35,CoD.Menu.TitleHeight+410) -- M52: two more rows; M53: a spacer and OPTIONS
 m:addElement(m.buttonList)
 mainMenu=m;currentBrowser=nil
 owner=controller
 frontButton(m,"SERVER BROWSER",function(self,c)
  mainMenu=self;self:openPopup(identity,c)
 end)
 frontButton(m,"HOST LOBBY",function(self,c)
  mainMenu=self;currentBrowser=nil;openHostSetup(self,c,false)
 end)
 if not CoD.isZombie then
  m.buttonList:addSpacer(20)
  m.uncClassButton=frontButton(m,"CREATE A CLASS",function(self,c) openUncEditor(self,c,"CACChooseClass") end)
  frontButton(m,"SCORESTREAKS",function(self,c) openUncEditor(self,c,"Rewards") end)
  -- M52, changed in M54: BARRACKS, on UNC's own profile (RPL F121 and later). The row is plain and always there. It used to
  -- be added only when the RPL already reported a profile (ub_unc_profile), but the RPL mounts the profile a moment after
  -- this menu asks for it (ub_unc_home, set above), so the first time the menu was built in a boot the row was missing.
  -- A press before the profile is mounted waits for it, up to two seconds. Unlock All is a card inside Barracks, as on PC.
  local function barracksWhenReady(self,c,tries)
   if uncRead("profile")~="" then mainMenu=self;return openUncBarracks(self,c) end
   if tries<=0 then return end
   self.ubBarracksWait={c=c,tries=tries-1}
   self:addElement(LUI.UITimer.new(250,"ub_barracks_wait",true,self))
  end
  m:registerEventHandler("ub_barracks_wait",function(self)
   local w=self.ubBarracksWait;self.ubBarracksWait=nil
   if w and not self.m_inputDisabled and not (self.occludedBy and self.occludedBy:getParent()) then pcall(barracksWhenReady,self,w.c,w.tries) end
   return true
  end)
  local barracksRow=frontButton(m,"BARRACKS",function(self,c) if not self.ubBarracksWait then barracksWhenReady(self,c,8) end end)
  barracksRow.hintText="Your UNC rank, career and Prestige, and the Unlock All option."
 else
-- UNC example: leaderboards/ppc-button.lua
 end
 -- M53: OPTIONS, as on PC's Online menu. The stock Options menu, over UNC ONLINE; a failure to open is noted and nothing else happens.
 if m.buttonList.addSpacer then m.buttonList:addSpacer(24) end
 local optionsRow=frontButton(m,"OPTIONS",function(self,c)
  mainMenu=self
  local ok,err=pcall(self.openPopup,self,"OptionsMenu",c)
  if not ok then Engine.SetDvar("ub_ui_lobby_error","options: "..tostring(err)) end
 end)
 optionsRow.hintText="Controls, sound and the UNC settings."
 -- M54: the match report over UNC ONLINE, as PC shows it over its Online lobby when there is no return to the host's lobby
 -- or the return ended without it. While the return is running (ub_unc_follow_busy, RPL F123) the report is held for
 -- the lobby that return opens. openUncReport shows a pending report once and marks it shown.
 if not CoD.isZombie then
  m:registerEventHandler("ub_report_check",function(self)
   if UIExpression.DvarString(nil,"ub_unc_follow_busy")~="1" and not self.m_inputDisabled and not (self.occludedBy and self.occludedBy:getParent()) then openUncReport(self,controller) end
   return true
  end)
  m:addElement(LUI.UITimer.new(1000,"ub_report_check",false,m))
 end
 m:registerEventHandler("button_prompt_back",function(self,e)
  if self.m_inputDisabled then return true end
  local c=e and e.controller or controller
  uncHosting=false;Engine.SetDvar("ub_unc_host","0");Engine.SetDvar("ub_unc_return_pending","0")
  Engine.SetDvar("ub_unc_home","0");Engine.SetDvar("ub_unc_error_return","0") -- M40: the player left UNC Online themselves
  Engine.SetDvar("ub_mm_resume","0") -- M55: and with it a Find Game that was waiting for a mod to unload
  local previous=self:openMenu("MainMenu",c)
  if previous then self:close() end
  return true
 end)
 quickPanels(m,controller)
 attachZombieActivity(m,controller)
 showStockMpGlobe(m)
 -- The UnboundOnline wrapper below assigns initial focus.
 return m
end
local function wireFrontend(menu)
 local primary=menu.mainLobbyButton
 local list=menu.buttonList
 if not primary or not list then return false end
 primary:setLabel("UNC ONLINE")
 primary:setActionEventName(frontendEvent)
 if not menu.ubPlatformNetwork then
  local button=list:addButton("PROTARIUM NETWORK")
  button:setActionEventName("open_main_lobby_requested")
  button.hintText="Open the game's normal online service and matchmaking."
  button:close();button:addElementAfter(primary)
  menu.ubPlatformNetwork=button
 end
 list:setLayoutCached(false);LUI.UIVerticalList.UpdateNavigation(list)
 return true
end
local frontOriginalNew=CoD.Menu.New
CoD.Menu.New=function(name,...)
 local m=frontOriginalNew(name,...)
 if name=="MainMenu" then
  -- Native connection errors recreate MainMenu. Wait for the error popup to
  -- release input, then consume this UNC-only return request exactly once.
  m:registerEventHandler("ub_unc_return_check",function(self)
   local c=self:getOwner()
   if self.m_inputDisabled or UIExpression.DvarString(c,"ub_dc_active")=="1" then return true end
   if UIExpression.DvarString(c,"ub_unc_return_pending")=="1" then
    Engine.SetDvar("ub_unc_return_pending","0")
    local menu=self:openMenu(frontendIdentity,c)
    if menu then self:close() end
   end
   return true
  end)
  m:addElement(LUI.UITimer.new(100,"ub_unc_return_check",false,m))
  m:registerEventHandler(frontendEvent,function(self,e)
   if self.m_inputDisabled then return true end
   local c=e and e.controller or self:getOwner();CoD.UnboundPad(c)
   if self.buttonList.saveState then self.buttonList:saveState() end
   local menu=self:openMenu(frontendIdentity,c)
   if menu then
    if CoD.isZombie and CoD.GameGlobeZombie and CoD.GameGlobeZombie.gameGlobe then
     CoD.GameGlobeZombie.gameGlobe.currentMenu=menu
    end
    self:close()
   end
   return true
  end)
  -- CoD.Menu.New runs before MainMenu adds its buttons. Defer until construction
  -- finishes; the timer belongs to this menu and is closed after one success.
  m:registerEventHandler("ub_frontend_attach",function(self)
   if wireFrontend(self) and self.ubFrontendTimer then
    self.ubFrontendTimer:close();self.ubFrontendTimer=nil
   end
   return true
  end)
  m.ubFrontendTimer=LUI.UITimer.new(100,"ub_frontend_attach",false,m)
  m:addElement(m.ubFrontendTimer)
 end
 return m
end


-- UNC progression is optional. Do not fabricate or modify a saved profile.
local function uncWeaponProfileScope(controller)
 return not CoD.isZombie and UIExpression.DvarString(controller or 0,"ub_dc_active")=="1"
end
local function uncWeaponProfileReady(controller,item)
 local ok,ready=pcall(function()
  if item==nil or type(Engine.GetPlayerStats)~="function" then return false end
  local profile=Engine.GetPlayerStats(controller)
  local entry=profile and profile.itemStats and profile.itemStats[item]
  if not entry or not entry.pLevel or not entry.xp then return false end
  if type(entry.pLevel.get)~="function" or type(entry.xp.get)~="function" then return false end
  return type(entry.pLevel:get())=="number" and type(entry.xp:get())=="number"
 end)
 local available=ok and ready==true
 local state=available and "available" or "unavailable_weapon_progress_hidden"
 if UIExpression.DvarString(controller or 0,"ub_unc_weapon_profile")~=state then
  Engine.SetDvar("ub_unc_weapon_profile",state)
 end
 return available
end
local function uncHideWeaponProgress(widget)
 if not widget then return end
 if type(widget.hide)=="function" then widget:hide()
 elseif type(widget.setAlpha)=="function" then widget:setAlpha(0) end
end
local function installUncWeaponProfileGuard()
 local w=CoD.WeaponLevel
 if type(w)~="table" then return end
 CoD.UnboundWeaponProfileGuards=CoD.UnboundWeaponProfileGuards or {}
 local guards=CoD.UnboundWeaponProfileGuards
 for _,name in ipairs({"GetWeaponPLevel","GetWeaponLevel","Update","WeaponLevelIconUpdate"}) do
  local original=w[name]
  if type(original)=="function" and guards[name]~=original then
   local getter=name=="GetWeaponPLevel" or name=="GetWeaponLevel"
   local wrapped
   if getter then
    wrapped=function(controller,item,...)
     if uncWeaponProfileScope(controller) and not uncWeaponProfileReady(controller,item) then return nil end
     return original(controller,item,...)
    end
   else
    wrapped=function(widget,controller,item,...)
     if uncWeaponProfileScope(controller) and not uncWeaponProfileReady(controller,item) then
      uncHideWeaponProgress(widget);return
     end
     return original(widget,controller,item,...)
    end
   end
   guards[name]=wrapped;w[name]=wrapped
  end
 end
end
installUncWeaponProfileGuard()
local uncProfileMenuNew=CoD.Menu.New
CoD.Menu.New=function(...)
 installUncWeaponProfileGuard()
 local menu=uncProfileMenuNew(...)
 installUncWeaponProfileGuard()
 return menu
end

-- F40 matchmaking integration
-- UNC matchmaking is an alternative party type. Browser/custom paths stay native.
do
local MM={};CoD.UnboundMatchmaking=MM
local function get(k)return UIExpression.DvarString(0,k) or "" end
local function bump(k)Engine.SetDvar(k,(tonumber(get(k)) or 0)+1)end
local function session()
 if UIExpression.SessionMode_IsOnlineGame then local v=UIExpression.SessionMode_IsOnlineGame(0);if v==1 or v==true then return false end end
 return get("net_matchmaking_playlist")~="" and (get("ub_unc_host")=="1" or get("ub_dc_active")=="1")
end
local function back(m,c)Engine.SetDvar("ub_mm_active","0");CoD.Menu.goBack(m,c)end
local function popup(name,c,title)
 local m=CoD.Menu.New(name);m:setOwner(c);m:addLargePopupBackground();m:addTitle("UNC / "..(title or "FIND GAME"));m:addBackButton()
 m.note=label(m,0,CoD.Menu.TitleHeight+30,850,20,"");return m
end
local function host(target,c)
 local selectedMap,selectedMode=get("ui_mapname"),get("ui_gametype")
 if not CoD.isZombie then
  Engine.ExecNow(c,"leaveAllParties");Engine.PartyHostClearUIState();Engine.SessionModeResetModes();CoD.MainMenu.InitializeLocalPlayers(c);CoD.SwitchToSystemLinkLobby(c)
  Engine.SetGametype(selectedMode);Engine.SetDvar("ui_gametype",selectedMode);Engine.SetDvar("ui_mapname",selectedMap)
 end
 Engine.SetDvar("ub_unc_host_pin","");Engine.SetDvar("ub_unc_host","1");uncHosting=true
 target:openMenu("UnboundUNCHostGameLobby",c);target:close()
 if CoD.isZombie then Engine.Exec(c,"xsessionupdate") end
end
LUI.createMenu.UnboundMMSearch=function(c)
 local m=popup("UnboundMMSearch",c);Engine.SetDvar("ub_mm_active","1");Engine.SetDvar("ub_mm_action","pending");bump("ub_mm_search")
 m.note:setText("Searching for an available matchmaking lobby or match...")
 m:registerEventHandler("button_prompt_back",function(self,e)bump("ub_mm_cancel");back(self,c);return true end)
 m:registerEventHandler("ub_mm_search_tick",function(self)
  if self.finished then return true end
  local action=get("ub_mm_action");local text=get("ub_mm_search_status");if text~="" then self.note:setText(text)end
  if action=="joining" then self.finished=true;currentBrowser=self;owner=c
   local device=get("ub_mm_host_plat")
   Engine.SetDvar("ub_mm_host_plat","")
   showConnecting(self,c,{plat=device})
  elseif action=="host" then self.finished=true;local target=MM.zombieTarget or mainMenu;back(self,c);host(target,c)
  elseif action=="error" then self.finished=true end
  return true
 end)
 m:addElement(LUI.UITimer.new(100,"ub_mm_search_tick",false,m));return m
end
LUI.createMenu.UnboundMMPlaylists=function(c)
 local m=LUI.createMenu.PlaylistSelection(c)
 m.filter="player";m.totalCategoryPlayerCount=0;m.playlistContainer:setLeftRight(true,false,0,m.selectionContainerWidth);m.categoryContainer:close()
 if m.searchPreferencesButton then m.searchPreferencesButton:close()end
 Engine.SetDvar("ub_mm_active","1");Engine.SetDvar("ub_mm_page",MM.page or 0)
 local function leave(self)back(self,c);return true end
 local function render()
  for _,b in ipairs(m.playlistButtons or {})do b:close()end
  local page=tonumber(get("ub_mm_page")) or 0;local total=tonumber(get("ub_mm_count")) or 0;local items={};local revision=get("ub_mm_revision")
  local function pageItem(p,name)items[#items+1]={index=0,name=name,description="",icon=RegisterMaterial("playlist_generic_01"),playerCount=0,locked=false,uncPage=p}end
  if page>0 then pageItem(page-1,"Previous playlists")end
  for i=0,9 do local id=get("ub_mm_id"..i);if id~="" then items[#items+1]={index=page*10+i+1,name=get("ub_mm_name"..i),description="",icon=RegisterMaterial(get("ub_mm_icon"..i)),playerCount=0,locked=false,uncPlaylist=id,uncRevision=revision}end end
  if (page+1)*10<total then pageItem(page+1,"Next playlists")end
  -- M39: the stock screen installs its own Back handler each time it adds buttons (back to its category list, which
  -- this screen does not use), so the first Back press only emptied the list. Ours goes back in after every draw.
  m:addPlaylistButtons(c,{index=0,playerCount=0,playlists=items});m:registerEventHandler("button_prompt_back",leave);CoD.ButtonList.EnableInput(m.playlistButtonList)
  local focus=page>0 and 2 or 1;for i,item in ipairs(items)do if item.uncPlaylist==MM.focus then focus=i end end
  if m.playlistButtons and m.playlistButtons[focus]then m.playlistButtons[focus]:processEvent({name="gain_focus",controller=c})end
 end
 m:registerEventHandler("playlist_button_gain_focus",function(self,e)if e.itemInfo and e.itemInfo.uncPlaylist then MM.focus=e.itemInfo.uncPlaylist end;if CoD.PlaylistSelection.ButtonGainFocus then return CoD.PlaylistSelection.ButtonGainFocus(self,e)end end)
 m:registerEventHandler("playlist_button_action",function(self,e)
  local item=e.itemInfo;if not item then return true end
  if item.uncPage~=nil then MM.page=item.uncPage;MM.focus=nil;Engine.SetDvar("ub_mm_page",item.uncPage)
  elseif item.uncPlaylist then Engine.SetDvar("ub_mm_selected",item.uncPlaylist);Engine.SetDvar("ub_mm_selected_revision",item.uncRevision);back(self,c);mainMenu:openPopup("UnboundMMSearch",c)end
  return true
 end)
 local generation="";m:registerEventHandler("ub_mm_playlist_tick",function()local g=get("ub_mm_generation");if g~=generation then generation=g;render()end;return true end)
 m:registerEventHandler("button_prompt_back",leave)
 m:addElement(LUI.UITimer.new(100,"ub_mm_playlist_tick",false,m));return m
end
LUI.createMenu.UnboundMMConfig=function(c)
 local m=popup("UnboundMMConfig",c);Engine.SetDvar("ub_mm_active","1");local generation=get("ub_mm_generation");bump("ub_mm_request");local elapsed=0
 m:registerEventHandler("button_prompt_back",function(self)back(self,c);return true end)
 m:registerEventHandler("ub_mm_config_tick",function(self)
  if self.finished then return true end;elapsed=elapsed+100;self.note:setText(get("ub_mm_status"))
  if get("ub_mm_generation")~=generation and get("ub_mm_busy")=="0" and (tonumber(get("ub_mm_count"))or 0)>0 then self.finished=true;back(self,c);mainMenu:openPopup("UnboundMMPlaylists",c)
  elseif elapsed>=16000 then self.finished=true;self.note:setText("Playlists unavailable. Go back and retry.")end
  return true
 end)
 m:addElement(LUI.UITimer.new(100,"ub_mm_config_tick",false,m));return m
end
-- As PC (pc_index_browser.lua): matchmaking needs the unmodified game. A loaded mod is offered for unloading first.
local function modPhase(menu)
 local L=CoD.UnboundModLifecycle;if not L or not L.status then return "none" end
 local ok,s=pcall(L.status,menu);return ok and type(s)=="table" and s.phase or "none"
end
LUI.createMenu.UnboundMMMod=function(c)
 local m=popup("UnboundMMMod",c,"MOD LOADED");local phase=modPhase(m)
 if phase=="active" then
  m.note:setText("Find Game needs the unmodified game. Press X to unload the mod; Find Game then starts by itself.")
  m:addRightButtonPrompt(CoD.ButtonPrompt.new("alt1","Unload mod",m,"ub_mm_unload"))
  -- M55: the press that unloads the mod also asks for Find Game to resume, once, in the clean menus (ub_mm_resume; UNC ONLINE
  -- takes it up, see its ub_mm_resume_tick). ub_unc_return_pending brings the player back to UNC ONLINE if the menus reload.
  m:registerEventHandler("ub_mm_unload",function(self)
   local r=CoD.UnboundModLifecycle.unload(self)
   if r~="accepted" then self.note:setText("The mod can't be unloaded right now. Unload it from MODS.");return true end
   Engine.SetDvar("ub_mm_resume","1");Engine.SetDvar("ub_unc_return_pending","1")
   self.note:setText("Unloading the mod. Find Game starts when it is done.")
   if not self.ubResumeTimer then self.ubResumeTimer=LUI.UITimer.new(250,"ub_mm_resume_here",false,self);self:addElement(self.ubResumeTimer) end
   return true
  end)
  -- the unload did not reload the menus: this window goes away and UNC ONLINE, under it, resumes
  m:registerEventHandler("ub_mm_resume_here",function(self)
   if self.ubResumeDone or get("ub_mm_resume")~="1" then return true end
   local now=modPhase(self)
   if now=="error" then
    self.ubResumeDone=true;Engine.SetDvar("ub_mm_resume","0");Engine.SetDvar("ub_unc_return_pending","0")
    self.note:setText("The mod could not be unloaded. Unload it from MODS, then choose FIND GAME again.")
   elseif now=="none" or now=="unavailable" then
    self.ubResumeDone=true;Engine.SetDvar("ub_unc_return_pending","0");back(self,c)
   end
   return true
  end)
 elseif phase=="error" then m.note:setText("A mod failed to load. Unload it from MODS, then choose FIND GAME again.")
 else m.note:setText("A mod is loading or unloading. Wait for it to finish, then choose FIND GAME again.") end
 return m
end
local function open(menu,c)
 mainMenu=menu;MM.zombieTarget=nil
 local phase=modPhase(menu);if phase~="none" and phase~="unavailable" then menu:openPopup("UnboundMMMod",c);return end
 if not CoD.isZombie then menu:openPopup("UnboundMMConfig",c);return end
 MM.zombieSelecting=true;bump("ub_mm_clear");Engine.SetDvar("net_matchmaking_playlist","");Engine.SetDvar("ub_unc_host","0")
 prepareUncZombieSelection(menu)
 CoD.MainMenu.OpenSystemLinkLobby(menu,{controller=c,name="open_system_link_lobby"})
end
LUI.createMenu.UnboundMissingMap=function(c)
 local m=popup("UnboundMissingMap",c,"MAP NOT INSTALLED")
 -- The name comes from the host; show only map-name characters.
 local map=string.sub((string.gsub(get("ub_unc_missing_map"),"[^%w_]","")),1,32)
 m.note:setText("You do not have "..map..". The host selected this map; you have returned to the UNC Online lobby.")
 Engine.SetDvar("ub_unc_missing_map","");return m
end
local function missingNotice(m,c)
 m:registerEventHandler("ub_missing_map_tick",function(self)
  if self.ubMissingHandled or self.m_inputDisabled or get("ub_unc_missing_map")=="" or get("ub_dc_active")=="1" then return true end
  self.ubMissingHandled=true;Engine.SetDvar("ub_unc_return_pending","0")
  local front=self:openMenu("UnboundOnline",c);if front then self:close() end;return true
 end)
 m:addElement(LUI.UITimer.new(100,"ub_missing_map_tick",false,m));return m
end
local nativeFront=LUI.createMenu.UnboundOnline
LUI.createMenu.UnboundOnline=function(c)
 local m=nativeFront(c);
 pcall(function() if CoD.UnboundMotd then CoD.UnboundMotd.enter(m,c) end end)   -- M61: the message of the day, asked for once per visit
 -- M55: Find Game resumes by itself, once, after the mod it asked to unload is gone, as PC ("resume Find Match once in the clean
 -- frontend"). Looked at four times a second while ub_mm_resume is 1: a failed unload or a minute without clean menus ends it.
 local resumeLooks=0
 m:registerEventHandler("ub_mm_resume_tick",function(self)
  if get("ub_mm_resume")~="1" then resumeLooks=0;return true end
  resumeLooks=resumeLooks+1;local phase=modPhase(self)
  if phase=="error" or resumeLooks>240 then Engine.SetDvar("ub_mm_resume","0");resumeLooks=0;return true end
  if (phase~="none" and phase~="unavailable") or self.m_inputDisabled or (self.occludedBy and self.occludedBy:getParent()) then return true end
  Engine.SetDvar("ub_mm_resume","0");resumeLooks=0;CoD.UnboundPad(c);open(self,c)
  return true
 end)
 m:addElement(LUI.UITimer.new(250,"ub_mm_resume_tick",false,m))
 if get("ub_unc_missing_map")~="" then
  m:registerEventHandler("ub_missing_map_notice",function(self)if not self.m_inputDisabled and get("ub_unc_missing_map")~="" then self:openPopup("UnboundMissingMap",c) end;return true end)
  m:addElement(LUI.UITimer.new(100,"ub_missing_map_notice",false,m))
 end
 local first=m.buttonList:getFirstChild();local b=m.buttonList:addButton("FIND GAME");m.uncActions=m.uncActions or {};table.insert(m.uncActions,1,b);if first then b:close();b:addElementBefore(first) end;b.hintText="Join an available matchmaking game, or create a public matchmaking lobby."
 b:registerEventHandler("button_action",function(_,e)if not m.m_inputDisabled then local pad=e and e.controller or c;CoD.UnboundPad(pad);open(m,pad)end;return true end)
 m.buttonList:setLayoutCached(false);LUI.UIVerticalList.UpdateNavigation(m.buttonList);b:processEvent({name="gain_focus",controller=c});return m
end
local function installPublic()
 if not CoD.PublicGameLobby or not LUI.createMenu.PublicGameLobby then return false end
 if MM.publicInstalled then return true end;MM.publicInstalled=true
 -- M54: matchmaking assigns the teams, as PC (lui_cod_lobby_s12_seam_client.cpp): in a Multiplayer matchmaking lobby the team-cycling calls do nothing
 for _,key in ipairs({"LocalPlayerPartyNextTeam","LocalPlayerPartyPrevTeam"})do
  local cycle=Engine[key]
  if type(cycle)=="function" then Engine[key]=function(...)if session() and not CoD.isZombie then return end;return cycle(...)end end
 end
 for _,api in ipairs({Engine,UIExpression})do
  for _,key in ipairs({"GetPlaylistName","GetPlaylistCategoryName","GetPlaylistID","GetPlaylistCategoryFilter"})do
   -- As PC: the playlist name and category in both modes; the ID and category filter only in Zombies.
   local original=api[key];local field=key
   if original then api[field]=function(...)if session()and(CoD.isZombie or field=="GetPlaylistName" or field=="GetPlaylistCategoryName")then if field=="GetPlaylistName" then return get("ub_mm_session_name")elseif field=="GetPlaylistCategoryName" then return "UNC MATCHMAKING LOBBY"elseif field=="GetPlaylistID" then return 0 else return "player"end end;return original(...)end end
  end
 end
 for _,key in ipairs({"MatchmakingProgress","AddDetailedStatusText"})do local original=CoD.PublicGameLobby[key];if original then CoD.PublicGameLobby[key]=function(...)if session()then return end;return original(...)end end end
 -- As PC (pc_index_browser.lua): a failing prompt step must not cost the lobby. Stock AddButtonPrompts reads
 -- Engine.GetPlayerStats(c).AfterActionReportStats, absent in a UNC session, so the whole lobby failed to build.
 for _,key in ipairs({"AddButtonPrompts","UpdateButtonPromptVisibility"})do local step=CoD.PublicGameLobby[key];if type(step)=="function" then CoD.PublicGameLobby[key]=function(...)local ok,err=pcall(step,...);if not ok then Engine.SetDvar("ub_ui_lobby_error",key..": "..tostring(err))end end end end
 local nativePopulate=CoD.PublicGameLobby.PopulateButtons
 if nativePopulate then CoD.PublicGameLobby.PopulateButtons=function(pane,c)
  local result=nativePopulate(pane,c)
  if session() and pane.body then
   local body=pane.body
   -- M52: with UNC's profile mounted (ub_unc_profile, RPL F121) the Multiplayer lobby keeps the stock Barracks button,
   -- directly after Scorestreaks, as PC does. Otherwise it goes, as before.
   local keep=not CoD.isZombie and get("ub_unc_profile")~="" and body.barracksButton and body.rewardsButton and body.barracksButton~=body.rewardsButton
   for _,key in ipairs({"barracksButton","lobbyLeaderboardButton"})do
    local button=body[key];if button and not(keep and key=="barracksButton") then button:close() end
   end
   if keep then local b=body.barracksButton;b:close();b:addElementAfter(body.rewardsButton) end
   local focus=body.rewardsButton or body.createAClassButton or body.readyupButton
   if body.mapVoter then body.mapVoter.focusResetElement=focus end
   -- Native Zombies ready-up uses this reference when its button disappears.
   if not keep then body.barracksButton=focus end;body.lobbyLeaderboardButton=focus
   if body.buttonList then body.buttonList:setLayoutCached(false);LUI.UIVerticalList.UpdateNavigation(body.buttonList) end
  end
  return result
 end end
 local nativeLeave=CoD.PublicGameLobby.LeaveLobby
 CoD.PublicGameLobby.LeaveLobby=function(m,e)
  if not m.ubMatchmaking and not session()then return nativeLeave(m,e)end
  bump("ub_mm_cancel");bump("ub_mm_clear");Engine.SetDvar("net_matchmaking_playlist","");Engine.SetDvar("ub_unc_host","0");m:setPreviousMenu("UnboundOnline")
  -- Record a failing leave for the support log; the input watchdog closes a lobby it leaves behind.
  local ok,err=pcall(CoD.PrivateGameLobby.LeaveLobby,m,e);if not ok then Engine.SetDvar("ub_ui_lobby_error","leave: "..tostring(err)) end
 end
 return true
end
-- Zombies ready bubbles. The stock row draws one from the member's native ready flag only for the "playermatch"
-- category; ours is "player", as PC's. Report "playermatch" while a row is built, and only then.
local function readyRows()
 local row=CoD.PlayerListRow and CoD.PlayerListRow.CreateRow
 if not row or row==MM.rows then return end
 MM.rows=function(...)
  local _,data=...
  local r
  if not session() then
   r=row(...)
  elseif not CoD.isZombie then
   r=row(...);pcall(uncRankCell,r,data)
  else
   local f=CoD.PlaylistCategoryFilter;CoD.PlaylistCategoryFilter="playermatch"
   local ok;ok,r=pcall(row,...);CoD.PlaylistCategoryFilter=f;if not ok then error(r,0) end
  end
  if uncIcons then
   local ok,err=pcall(uncIcons.lobby,r,data)
   if not ok then Engine.SetDvar("ub_ui_lobby_error","lobby badge: "..tostring(err)) end
  end
  return r
 end
 CoD.PlayerListRow.CreateRow=MM.rows
end
local function public(c)
 if not installPublic()then error("Native PublicGameLobby is unavailable")end
 readyRows()
 -- As PC: Ready Up and its bubbles need a ready share above 0. A Wii U host's party sets it; a Wii U joining a PC host
 -- has no other source. The stock private and party lobbies set it back to 0 when they open.
 if CoD.isZombie then Engine.SetDvar("party_readyPercentRequired",0.51)end
 local m=LUI.createMenu.PublicGameLobby(c);m.ubMatchmaking=true;m:setPreviousMenu("UnboundOnline")
 m:registerEventHandler("button_prompt_back",CoD.PublicGameLobby.Button_Back)
 if not CoD.isZombie then
  -- M52: the lobby's Barracks button opens UNC's Barracks; the stock match report opens once, shortly after the lobby is built
  m:registerEventHandler("open_barracks",function(self,e) return openUncBarracks(self,e and e.controller or c) end)
  m:registerEventHandler("ub_report_once",function(self) openUncReport(self,c);return true end)
  m:addElement(LUI.UITimer.new(100,"ub_report_once",true,m))
  m:registerEventHandler("ub_mm_vote_tick",function(self)
   local function n(k)return tonumber(get("ub_mm_vote_"..k))or 0 end
   local ready=get("ub_mm_vote_ready")~="0";local voter=self.buttonPane and self.buttonPane.body and self.buttonPane.body.mapVoter
   if voter then voter:setAlpha(ready and 1 or 0);voter.m_inputDisabled=not ready end
   if not ready then return true end
   self:processEvent({name="map_vote_set_votes_and_maps",selfVote=n("self"),previousMapName=get("ub_mm_previous_map"),previousGametype=get("ub_mm_previous_mode"),nextMapName=get("ub_mm_next_map"),nextGametype=get("ub_mm_next_mode"),previousMapVoteCount=n("previous"),nextMapVoteCount=n("next"),randomMapVoteCount=n("random")});return true
  end);m:addElement(LUI.UITimer.new(250,"ub_mm_vote_tick",false,m))
 end
 return m
end
-- If the stock public lobby still fails to build, record why and fall back to the UNC lobby: the vote and countdown run natively.
for _,key in ipairs({"UnboundUNCClientLobby","UnboundUNCHostGameLobby","PrivateLocalGameLobby"})do local original=LUI.createMenu[key];LUI.createMenu[key]=function(c)if session()and installPublic()then local ok,pm=pcall(public,c);if ok then return missingNotice(pm,c)end;Engine.SetDvar("ub_ui_lobby_error","public: "..tostring(pm))end;local m=original(c);if type(m)=="table" then missingNotice(m,c) end;return m end end
if CoD.SelectStartLocZombie and CoD.SelectStartLocZombie.GameTypeSelected then
 local original=CoD.SelectStartLocZombie.GameTypeSelected
 CoD.SelectStartLocZombie.GameTypeSelected=function(m,e)
  if not MM.zombieSelecting then return original(m,e)end
  local rules=CoD.Zombie.GameTypeGroups[e.ref];if not rules or not e.group or not m.selectedMapStartLocation then return true end
  local previous=get("ui_gametype");Engine.Exec(e.controller,"resetCustomGametype");Engine.SetGametype(e.ref);Engine.SetDvar("ui_gametype",e.ref);Engine.SetDvar("ui_zm_gamemodegroup",e.group);Engine.SetDvar("ui_zm_mapstartlocation",m.selectedMapStartLocation)
  Engine.Exec(e.controller,"xupdatepartystate");Engine.SetProfileVar(e.controller,CoD.profileKey_gametype,e.ref);Engine.PartyHostClearUIState();Engine.CommitProfileChanges(m.m_ownerController);CoD.SelectStartLocZombie.SetUIMapName(m,e)
  if previous~=e.ref then Engine.PartyHostReassignTeams()end
  Engine.PartySetMaxPlayerCount(rules.maxPlayers);Dvar.party_maxplayers_systemlink:set(rules.maxPlayers);Dvar.party_maxlocalplayers_systemlink:set(rules.maxLocalPlayers)
  MM.zombieSelecting=false;MM.zombieTarget=m;Engine.SetDvar("ub_mm_selected","zm");Engine.SetDvar("ub_mm_selected_revision","");m:openPopup("UnboundMMSearch",e.controller);return true
 end
end
if CoD.SelectMapZombie and CoD.SelectMapZombie.BackButton then local original=CoD.SelectMapZombie.BackButton;CoD.SelectMapZombie.BackButton=function(m,e)MM.zombieSelecting=false;return original(m,e)end end
-- A lobby asked to open a menu that does not exist raised "function expected instead of nil" in CoDMenu.openMenu
-- (Cemu, joining a PC matchmaking lobby). Record the name for the support log and stay in the lobby.
if CoD.Lobby and CoD.Lobby.OpenMenu then local open=CoD.Lobby.OpenMenu;CoD.Lobby.OpenMenu=function(m,e)if e and e.menuName and not LUI.createMenu[e.menuName] then Engine.SetDvar("ub_ui_missing_menu",tostring(e.menuName));return end;return open(m,e)end end
installPublic();readyRows();CoD.UnboundReadyRows=readyRows
end

-- M1 Wii U modern main-menu styling
-- Adapted for Cafe from MestreTM 92df5b9d5a3ad0732bac8d2dbae298085fd7443b.
-- Visual groups authorized for M2; actions and native gameplay globe remain intact.
do
-- Modern main menu (Zombies and Multiplayer). NOT RETAIL, pure LUI: see MENUS.md.
--
-- The stock MainMenu keeps building the menu (every event handler, the injected SOLO PLAY /
-- SPLIT-SCREEN / SYSTEM LINK / MODS buttons). LUI.createMenu.MainMenu is wrapped: once the
-- original has built it, CoD.ModernMenu.Apply() redraws it:
--   * a dark side panel with the title, and the buttons right-aligned in groups, with ONE
--     selector box that slides to the focused button;
--   * the focused button's description in a box at the bottom right;
--   * Zombies: the globe sits in the right half, spinning among the asteroids, and flies
--     from there to the map screen (SOLO PLAY, SPLIT-SCREEN, SYSTEM LINK).
-- `set ui_modernmenu 0` (before the menu is built) gives the classic menu back.
--
-- LUI globals are strict (creating one is a fatal "LUI Panic"): fields on CoD / LUI and
-- locals only.
if CoD.WiiUModernMenuInstalled then return end
CoD.WiiUModernMenuInstalled=true
CoD.ModernMenu=CoD.ModernMenu or {}
local MM=CoD.ModernMenu

-- ---------------------------------------------------------------------------
-- Look. Everything tunable is here. Lengths are LUI units (the screen is 720 high).
-- ---------------------------------------------------------------------------
MM.Config={
    accent={r=1,g=0.45,b=0.05},      -- selector, kicker, rules
    panelWidth=500,                  -- the dark side panel (at most 48% of a narrow screen)
    panelAlpha=0.82,
    panelFade=170,                   -- soft edge past the panel
    margin=56,                       -- header text, left
    listLeft=40,                     -- the list / selector, from the screen's left edge
    ruleYLogoZM=212,                 -- the rule under the header (the list starts 28 below it)
    ruleYLogoMP=150,
    ruleYText=172,                   -- text title instead of the logo
    rowHeight=38,
    rowGap=2,
    groupGap=22,                     -- the separator between groups
    labelPad=34,                     -- the label's distance from the selector's right edge
    stockLogo=true,                  -- the game's own title image(s) in the header (false: a text title)
}

MM.Descriptions={
 ["UNC ONLINE"]={"UNC ONLINE","Play across Wii U, PC, Switch and Android through UNC. Find a game, browse servers or host a lobby."},
 ["PROTARIUM NETWORK"]={"PROTARIUM NETWORK","Connect to Protarium for the game's normal online matchmaking."},
 ["LOCAL"]={"LOCAL","Play offline on this console, including local split-screen."},
 ["SOLO PLAY"]={"SOLO PLAY","Start a solo Zombies game and choose your map and mode."},
 ["SPLIT-SCREEN"]={"SPLIT-SCREEN","Play together locally with multiple controllers."},
 ["SYSTEM LINK"]={"SYSTEM LINK","Host or join a game with other consoles on your local network."},
 ["OPTIONS"]={"OPTIONS","Adjust your game, audio and display settings."},
 ["CONTROLS"]={"CONTROLS","Configure controller and Wii Remote controls, sensitivity and button layouts."},
 ["MODS"]={"MODS","Browse, load, switch or unload your installed mods."},
 ["MULTIPLAYER"]={"MULTIPLAYER","Switch to Multiplayer."},
 ["ZOMBIES"]={"ZOMBIES","Switch to Zombies."},
 ["CAMPAIGN"]={"CAMPAIGN","Return to Campaign."}
}
MM.EventLabels={ub_open_unbound_online="UNC ONLINE",open_main_lobby_requested="PROTARIUM NETWORK",
 open_local_match_lobby="LOCAL",open_system_link_lobby="SYSTEM LINK",open_system_link_flyout="SYSTEM LINK",open_options_menu="OPTIONS",
 open_controls_menu="CONTROLS",open_mp_switch_popup="MULTIPLAYER",open_zm_switch_popup="ZOMBIES",open_sp_switch_popup="CAMPAIGN"}
local function buttonName(button)
 local label=string.upper(tostring(button.labelString or "")):gsub("%^%d","")
 return MM.Descriptions[label] and label or MM.EventLabels[button.actionEventName] or label
end

local function read(name)
    local ok,value=pcall(UIExpression.DvarString,nil,name)
    return ok and type(value)=="string" and value or ""
end

-- `print` is a no-op in the LUI VM; the console is the way to the log (blackops2_zm.log).
-- Only used for errors.
-- (there is no `echo` command: `exec <name>` of a file that does not exist prints "couldn't exec <name>")
function MM.Log(text)
    Engine.SetDvar("ub_modern_error",string.sub(tostring(text),1,200))
end
function MM.Enabled()
    return read("ui_modernmenu")~="0"
end

local function screenWidth()
    local ok,aspect=pcall(Engine.GetAspectRatio)
    -- the root is 720 units high and 720 * aspect wide: 960 in a 4:3 window, 1280 in 16:9
    return ok and type(aspect)=="number" and aspect>0 and 720*aspect or 1280
end

local function clean(value)
    local s=tostring(value or "")
    s=string.gsub(s,"%^%d","")
    s=string.gsub(s,"%c"," ")
    return s
end

local function rect(parent,left,top,width,height,r,g,b,a)
    local e=LUI.UIImage.new({leftAnchor=true,rightAnchor=false,left=left,right=left+width,
        topAnchor=true,bottomAnchor=false,top=top,bottom=top+height,red=r,green=g,blue=b,alpha=a})
    parent:addElement(e)
    return e
end

local function label(parent,left,top,width,height,font,text,r,g,b,a,alignment)
    local e=LUI.UIText.new({leftAnchor=true,rightAnchor=false,left=left,right=left+width,
        topAnchor=true,bottomAnchor=false,top=top,bottom=top+height,font=font,
        red=r,green=g,blue=b,alpha=a})
    e:setAlignment(alignment or LUI.Alignment.Left)
    e:setText(text)
    parent:addElement(e)
    return e
end

local function textWidth(text,font,size)
    if type(GetTextDimensions)=="function" then
        local ok,x,_,right=pcall(GetTextDimensions,text,font,size)
        if ok and type(x)=="number" and type(right)=="number" then return math.abs(right-x) end
    end
    return #text*size*0.5
end

local function wrap(text,pixels,font,size)
    local lines={}
    local line=""
    for word in string.gmatch(clean(text),"%S+") do
        local candidate=line=="" and word or line.." "..word
        if line~="" and textWidth(candidate,font,size)>pixels then
            lines[#lines+1]=line
            line=word
        else
            line=candidate
        end
    end
    if line~="" then lines[#lines+1]=line end
    return lines
end

-- ---------------------------------------------------------------------------
-- Layout numbers shared by the pieces (computed once per menu).
-- ---------------------------------------------------------------------------
local function layout(menu)
    local C=MM.Config
    local wide=screenWidth()
    local L={wide=wide}
    L.panelWidth=math.min(C.panelWidth,math.floor(wide*0.48))
    L.panelFade=math.min(C.panelFade,math.floor(wide*0.15))
    L.listLeft=C.listLeft
    L.listWidth=L.panelWidth-12-C.listLeft          -- the selector ends 12 units inside the panel
    L.rightEdge=wide-44
    L.areaLeft=L.panelWidth+L.panelFade*0.4          -- the free area on the right
    L.areaWidth=L.rightEdge-L.areaLeft
    menu.ubLayout=L
    return L
end

-- ---------------------------------------------------------------------------
-- One button: the stock CoD9Button keeps its events, sounds, hint and state handling;
-- only what it draws changes. Two stock behaviors need care:
--  * every button_up animates the button (and its label) back to the REGISTERED "default"
--    state: a layout set with setTopBottom/setLeftRight alone is undone at the next hover
--    (the rows used to change height), so the geometry is registered as the default;
--  * the focus pulse (alpha 1 <-> 0.5) is part of the classic look: steady instead.
-- ---------------------------------------------------------------------------
local function noop() end

local function styleButton(menu,list,button)
    local C=MM.Config
    local L=menu.ubLayout
    if button.ubModernStyled or button.label==nil or button.container==nil then return end
    button.ubModernStyled=true
    button:registerAnimationState("default",{leftAnchor=true,rightAnchor=true,left=0,right=0,
        topAnchor=true,bottomAnchor=false,top=0,bottom=C.rowHeight,alpha=1})
    button:animateToState("default")
    if button.brackets then
        -- Zombies: CoD9Button.GainFocus/LoseFocus animate the side brackets; an empty
        -- stand-in keeps those calls working
        button.brackets:close()
        button.brackets=LUI.UIElement.new()
        button.container:addElement(button.brackets)
    end
    local text=button.label
    local half=CoD.textSize.Condensed/2
    text:registerAnimationState("default",{leftAnchor=true,rightAnchor=true,left=0,right=-C.labelPad,
        topAnchor=false,bottomAnchor=false,top=-half,bottom=half,alignment=LUI.Alignment.Right,
        red=0.66,green=0.66,blue=0.70,alpha=1})
    text:registerAnimationState("button_over",{leftAnchor=true,rightAnchor=true,left=0,right=-C.labelPad-10,
        topAnchor=false,bottomAnchor=false,top=-half,bottom=half,alignment=LUI.Alignment.Right,
        red=1,green=1,blue=1,alpha=1})
    text:animateToState("default")
    -- gain/lose focus: the classic handlers first (hint, prompts, sounds), then the selector
    local gain=button.m_eventHandlers and button.m_eventHandlers.gain_focus
    button:registerEventHandler("gain_focus",function(self,event)
        local result
        if gain then result=gain(self,event) end
        if self:isInFocus() then MM.OnFocus(menu,self) end
        return result
    end)
end

-- ---------------------------------------------------------------------------
-- Keep native button/spacer order and identity. Only calculate selector positions.
local ranks={ ["UNC ONLINE"]={1,1},["PROTARIUM NETWORK"]={1,2},["SOLO PLAY"]={2,1},["SPLIT-SCREEN"]={2,2},["LOCAL"]={2,1},["SYSTEM LINK"]={2,3},["OPTIONS"]={3,1},["CONTROLS"]={3,2},["MODS"]={3,3},["MULTIPLAYER"]={4,1},["ZOMBIES"]={4,2},["CAMPAIGN"]={4,3} }
local function reorder(menu)
 local list=menu.buttonList;local buttons={};local extras={};local signature=""
 local child=list:getFirstChild();local focused=nil
 while child do
  if child.ubModernStyled then
   buttons[#buttons+1]=child
   local name=buttonName(child);local rank=ranks[name] or {3,80}
   if CoD.isZombie and name=="LOCAL" and child.setLabel then child:setLabel("LOCAL") end
   child.ubGroup=rank[1];child.ubRank=rank[2];child.ubOrder=#buttons
   signature=signature..name..":"..tostring(child.actionEventName)..";"
   if child:isInFocus() then focused=child end
  elseif child.ubSeparator or (child.id=="LUIElement" and child.m_focusable~=true and child.getNumChildren and child:getNumChildren()==0) then extras[#extras+1]=child end
  child=child:getNextSibling()
 end
 if signature==menu.ubOrderSignature then return end
 table.sort(buttons,function(a,b)if a.ubGroup~=b.ubGroup then return a.ubGroup<b.ubGroup end;if a.ubRank~=b.ubRank then return a.ubRank<b.ubRank end;return a.ubOrder<b.ubOrder end)
 for _,e in ipairs(extras)do e:close()end
 for _,b in ipairs(buttons)do b:close()end
 local priority=0;local group=nil;local sorted=""
 for _,b in ipairs(buttons)do
  if group and group~=b.ubGroup then
   local gap=LUI.UIElement.new({leftAnchor=true,rightAnchor=true,left=0,right=0,topAnchor=true,bottomAnchor=false,top=0,bottom=22})
   gap:addElement(LUI.UIImage.new({leftAnchor=true,rightAnchor=true,left=18,right=-4,topAnchor=true,bottomAnchor=false,top=11,bottom=12,red=1,green=1,blue=1,alpha=0.16}))
   priority=priority+1;gap.ubSeparator=true;gap:setPriority(priority);list:addElement(gap)
  end
  priority=priority+1;b:setPriority(priority);list:addElement(b);group=b.ubGroup
  sorted=sorted..buttonName(b)..":"..tostring(b.actionEventName)..";"
 end
 menu.ubOrderSignature=sorted
 if LUI.UIVerticalList and LUI.UIVerticalList.UpdateNavigation then LUI.UIVerticalList.UpdateNavigation(list)end
 if focused and not focused:isInFocus() then focused:processEvent({name="gain_focus",controller=menu:getOwner()})end
end

function MM.Organize(menu)
    local list=menu.buttonList
    if not list then return end
    reorder(menu)
    local y=0
    local focused=nil
    local child=list:getFirstChild()
    while child do
        if child.ubModernStyled then
            child.ubY=y
            y=y+MM.Config.rowHeight+MM.Config.rowGap
            if child:isInFocus() then focused=child end
        else
            -- Retain native spacers and their ordering/priority/identity.
            local height=child.ubSeparator and 22 or 0
            if not child.ubSeparator and child.getLocalRect then
                local ok,l,t,r,b=pcall(child.getLocalRect,child)
                if ok and type(t)=="number" and type(b)=="number" then height=math.max(0,b-t) end
            end
            y=y+height+MM.Config.rowGap
        end
        child=child:getNextSibling()
    end
    list:setLayoutCached(false)
    if focused then MM.OnFocus(menu,focused,true) end
    MM.StartIntro(menu)
end

-- The panel fades in and the list slides in. It starts after the FIRST sorting, so the buttons never
-- show in the stock order and jump (a flicker); a fallback timer starts it anyway.
function MM.StartIntro(menu)
    if menu.ubIntroStarted or menu.ubRoot==nil then return end
    menu.ubIntroStarted=true
    menu.ubRoot:animateToState("shown",CoD.isZombie and 0 or 350,false,true)
    local list=menu.buttonList
    if list then list:animateToState("default",380,false,true) end
end

-- Buttons arrive from several places and at different times (the C++ injector right after
-- the menu is built, MODS from a 500 ms timer): sort once, shortly after the last one.
local function queueOrganize(menu)
    if menu.ubOrganizing then return end
    menu.ubOrganizing=true
    menu:addElement(LUI.UITimer.new(40,"mm_organize",true,menu))
end

-- ---------------------------------------------------------------------------
-- The selector (one box that slides) and the description box.
-- ---------------------------------------------------------------------------
local function buildSelector(menu,root)
    local C=MM.Config
    local A=C.accent
    local L=menu.ubLayout
    local sel=LUI.UIElement.new({leftAnchor=true,rightAnchor=false,left=L.listLeft,right=L.listLeft+L.listWidth,
        topAnchor=true,bottomAnchor=false,top=0,bottom=C.rowHeight,alpha=0})
    -- fill: dark at the left, the accent glowing toward the right edge
    local strips=18
    local width=L.listWidth
    for i=0,strips-1 do
        local a=0.05+0.34*((i+1)/strips)^2
        local piece=LUI.UIImage.new({leftAnchor=true,rightAnchor=false,left=width*i/strips,
            right=width*(i+1)/strips,topAnchor=true,bottomAnchor=true,top=0,bottom=0,
            red=A.r,green=A.g,blue=A.b,alpha=a})
        sel:addElement(piece)
    end
    local function edge(l,r,t,b,al)
        sel:addElement(LUI.UIImage.new({leftAnchor=l[1],rightAnchor=r[1],left=l[2],right=r[2],
            topAnchor=t[1],bottomAnchor=b[1],top=t[2],bottom=b[2],red=A.r,green=A.g,blue=A.b,alpha=al}))
    end
    edge({true,0},{true,0},{true,0},{false,1.5},0.95)        -- top
    edge({true,0},{true,0},{false,-1.5},{true,0},0.95)       -- bottom
    edge({true,0},{false,1.5},{true,0},{true,0},0.95)        -- left
    edge({false,-5},{true,0},{true,0},{true,0},1)            -- right (the bright notch)
    root:addElement(sel)
    menu.ubSel=sel
end

local function y_of(menu,button)
    return menu.ubLayout.listTopScreen+(button.ubY or 0)
end

function MM.OnFocus(menu,button,instant)
    local C=MM.Config
    local sel=menu.ubSel
    if sel and button.ubY~=nil then
        local y=y_of(menu,button)
        if instant or not menu.ubSelShown then
            sel:completeAnimation()
            sel:setTopBottom(true,false,y,y+C.rowHeight)
            sel:setAlpha(1)
            menu.ubSelShown=true
        else
            sel:beginAnimation("mm_sel",170,false,true)
            sel:setTopBottom(true,false,y,y+C.rowHeight)
        end
    end
    MM.SetDescription(menu,button)
end

function MM.SetDescription(menu,button)
    local box=menu.ubDesc
    if box==nil then return end
    local entry=button and MM.Descriptions[buttonName(button)]
    local title=button and button.labelString or (entry and entry[1])
    local text=button and button.hintText~=nil and clean(button.hintText) or nil
    if text=="" then text=nil end
    if entry then text=entry[2] end
    if text==nil and title then text="Open "..clean(title).."." end
    if menu.ubDescTitle==title and menu.ubDescText==text then return end
    menu.ubDescTitle=title
    menu.ubDescText=text
    local L=menu.ubLayout
    if box.ubContent then box.ubContent:close() end
    local content=LUI.UIElement.new({leftAnchor=true,rightAnchor=true,left=0,right=0,topAnchor=true,
        bottomAnchor=true,top=0,bottom=0,alpha=0})
    box.ubContent=content
    box:addElement(content)
    if title then
        label(content,22,12,L.descWidth-44,CoD.textSize.Condensed,CoD.fonts.Condensed,string.upper(clean(title)),1,1,1,1)
    end
    if text then
        local lines=wrap(text,L.descWidth-44,CoD.fonts.Default,CoD.textSize.Default)
        for i,line in ipairs(lines) do
            if i>2 then break end
            label(content,22,12+CoD.textSize.Condensed+10+(i-1)*(CoD.textSize.Default+2),L.descWidth-44,
                CoD.textSize.Default,CoD.fonts.Default,line,0.78,0.78,0.82,1)
        end
    end
    content:registerAnimationState("shown",{alpha=1})
    content:animateToState("shown",180,false,true)
end

local function buildDescription(menu,root)
    local C=MM.Config
    local A=C.accent
    local L=menu.ubLayout
    L.descWidth=L.areaWidth
    local box=LUI.UIElement.new({leftAnchor=true,rightAnchor=false,left=L.areaLeft,right=L.areaLeft+L.descWidth,
        topAnchor=true,bottomAnchor=false,top=548,bottom=668})
    rect(box,0,0,L.descWidth,120,0.02,0.02,0.03,0.78)
    rect(box,0,0,L.descWidth,2,A.r,A.g,A.b,0.9)
    rect(box,0,0,1,120,1,1,1,0.10)
    rect(box,L.descWidth-1,0,1,120,1,1,1,0.10)
    rect(box,0,119,L.descWidth,1,1,1,1,0.10)
    root:addElement(box)
    menu.ubDesc=box
end

-- ---------------------------------------------------------------------------
-- The list: where it sits, the buttons it already has, and the ones that come later.
-- ---------------------------------------------------------------------------
local function styleList(menu)
    local list=menu.buttonList
    if list==nil then return end
    local C=MM.Config
    local L=menu.ubLayout
    -- the list lives in the 864x648 menu box, centred on the screen: convert the wanted
    -- screen position (from the screen's left / top edge) to the box's
    local boxLeft=(L.wide-864)/2
    L.listTopScreen=L.listTop
    local left=L.listLeft-boxLeft
    local top=L.listTop-36
    list.ubGeometry={leftAnchor=true,rightAnchor=false,left=left,right=left+L.listWidth,
        topAnchor=true,bottomAnchor=false,top=top,bottom=top+460,alpha=1}
    list:registerAnimationState("default",list.ubGeometry)
    list:animateToState("default")
    list:setSpacing(C.rowGap)
    local child=list:getFirstChild()
    while child~=nil do
        styleButton(menu,list,child)
        child=child:getNextSibling()
    end
    local addButton=list.addButton
    list.addButton=function(self,...)
        local button=addButton(self,...)
        if button then
            styleButton(menu,self,button)
            queueOrganize(menu)
        end
        return button
    end
    menu:registerEventHandler("mm_organize",function(self)
        self.ubOrganizing=false
        local ok,err=pcall(MM.Organize,self)
        if not ok then MM.Log("organize: "..tostring(err)) end
        return true
    end)
    -- the description lives in the box, not under the list
    if list.hintText then list.hintText:setAlpha(0) end
    local updateHint=list.updateHintText
    if updateHint then list.updateHintText=function(self,button,...)
        local result=updateHint(self,button,...)
        if self.hintText then self.hintText:setAlpha(0) end
        return result
    end end
    queueOrganize(menu)
end

-- ---------------------------------------------------------------------------
-- The globe showcase (Zombies). The stock flow puts the globe off the left edge and flies it
-- to the left corner, then to the center (ShowGlobe -> MapIn -> MoveToCenter). Here it waits on
-- the right of the main menu, spinning, and a direct entry (SOLO PLAY, SPLIT-SCREEN, SYSTEM LINK)
-- flies it from there to the center along the stock path machinery; the way back
-- (MoveToCorner) returns to the right. Online / lobby flows keep the stock behavior.
-- ---------------------------------------------------------------------------
local function buildZombieShowcase(menu,root)
 if not CoD.isZombie then return end
 local L=menu.ubLayout
 local radius=math.min(235,L.areaWidth/2-12)
 local cx=(L.areaLeft+L.rightEdge)/2
 local globe=LUI.UIElement.new()
 globe:setLeftRight(true,false,cx-radius,cx+radius)
 globe:setTopBottom(true,false,292-radius,292+radius)
 globe:setImage(RegisterMaterial("ui_globe_zm"))
 globe:setShaderVector(0,2,2,0,0)
 globe:setupGlobe()
 local G=CoD.GameGlobeZombie or {}
 local tilt=G.ShaderVector2X or 0.4
 local roll=G.ShaderVector2Z or 0.26
 local function rotate(self,event)
  if event and event.interrupted then return end
  self:setShaderVector(2,tilt,0,roll,0)
  self:beginAnimation("ub_modern_globe_spin",20000)
  self:setShaderVector(2,tilt,2*math.pi,roll,0)
 end
 globe:registerEventHandler("transition_complete_ub_modern_globe_spin",rotate)
 root:addElement(globe);menu.ubShowcaseGlobe=globe;rotate(globe)
end

-- Cafe MainMenu already handles start_mp/start_zombies through
-- BeginSwitchingGameMode, preserving native teardown and controller context.
local function ensureModeSwitch(menu)
 local event=CoD.isZombie and "start_mp" or "start_zombies"
 local child=menu.buttonList:getFirstChild()
 while child do
  if child.actionEventName==event then return end
  child=child:getNextSibling()
 end
 local button=menu.buttonList:addButton(CoD.isZombie and "MULTIPLAYER" or "ZOMBIES")
 button:setActionEventName(event)
 button.hintText=CoD.isZombie and "Switch to Multiplayer." or "Switch to Zombies."
 menu.ubModeSwitch=button
end

function MM.Apply(menu,controller)
    if menu.ubRoot or not menu.buttonList then return end
    ensureModeSwitch(menu)
    local C=MM.Config
    local A=C.accent
    local L=layout(menu)
    MM.lastLayout=L
    local wide=L.wide
    -- the stock title / backdrop images: the logo (Zombies) or the soldiers, smoke and
    -- title (Multiplayer)
    local images={}
    local child=menu:getFirstChild()
    while child~=nil do
        if child.id=="LUIImage" then images[#images+1]=child end
        child=child:getNextSibling()
    end
    -- The title images are the game's own logo art: kept and moved into the header (x, y from the
    -- screen's left / top edge; the images live in the 864x648 menu box, centred). Zombies: the
    -- logo (1 image). Multiplayer: after the soldiers and the smoke, the "BLACK OPS II" title and,
    -- in English, the "MULTIPLAYER" line (1 or 2 images).
    local m=C.margin
    local boxLeft=(wide-864)/2
    local logos={}
    if CoD.isZombie then
        if images[1] then logos[1]={images[1],m,44,300,150} end
    else
        local first=#images>=3 and 3 or #images+1
        if images[first] then logos[#logos+1]={images[first],m,58,360,45} end
        if images[first+1] then logos[#logos+1]={images[first+1],m,106,360,22} end
    end
    local useLogo=C.stockLogo and #logos>0
    for _,logo in ipairs(logos) do
        if useLogo then
            -- above the panel (priority -0.5), below the list (10): otherwise the dark panel dims it
            logo[1]:setPriority(1)
            logo[1]:setLeftRight(true,false,logo[2]-boxLeft,logo[2]-boxLeft+logo[4])
            logo[1]:setTopBottom(true,false,logo[3]-36,logo[3]-36+logo[5])
        else
            logo[1]:close()
        end
    end
    -- the rule that closes the header, then the list 28 units below it
    L.ruleY=useLogo and (CoD.isZombie and C.ruleYLogoZM or C.ruleYLogoMP) or C.ruleYText
    L.listTop=L.ruleY+28

    local root=LUI.UIElement.new({leftAnchor=false,rightAnchor=false,left=-wide/2,right=wide/2,
        topAnchor=false,bottomAnchor=false,top=-360,bottom=360})
    root.id="ModernMenu"
    -- above the Multiplayer soldiers (priority -1), below the list (10): Zombies has no such image
    root:setPriority(-0.5)
    menu:addElement(root)
    menu.ubRoot=root
    for _,key in ipairs({"leftButtonPromptBar","rightButtonPromptBar"})do
        local bar=menu[key];if bar then bar:close();bar:setPriority(100);menu:addElement(bar) end
    end

    -- side panel with a soft edge
    local panelWidth,panelFade=L.panelWidth,L.panelFade
    rect(root,0,0,panelWidth,720,0.02,0.02,0.03,C.panelAlpha)
    local steps=18
    local stepWidth=panelFade/steps
    for i=0,steps-1 do
        local a=C.panelAlpha*(1-(i+0.5)/steps)^2
        rect(root,panelWidth+i*stepWidth,0,stepWidth,720,0.02,0.02,0.03,a)
    end
    rect(root,panelWidth-1,0,1,720,1,1,1,0.12)
    -- thin frame lines across the screen
    rect(root,0,40,wide,1,1,1,1,0.10)

    -- header: the game's logo (or, without it, a kicker and a text title), and the rule that
    -- closes it with the name of the screen
    if not useLogo then
        label(root,m,54,300,22,CoD.fonts.ExtraSmall,"BLACK OPS II",A.r,A.g,A.b,1)
        local title=CoD.isZombie and Engine.Localize("MENU_ZOMBIE_CAPS") or Engine.Localize("MENU_MULTIPLAYER_CAPS")
        label(root,m,74,panelWidth-m,CoD.textSize.Morris,CoD.fonts.Morris,title,1,1,1,1)
        rect(root,m,140,64,3,A.r,A.g,A.b,1)
    end
    rect(root,L.listLeft,L.ruleY,L.listWidth,1,1,1,1,0.16)
    label(root,L.listLeft,L.ruleY-22,L.listWidth-C.labelPad,20,CoD.fonts.ExtraSmall,"MAIN MENU",0.5,0.5,0.55,1,LUI.Alignment.Right)

    -- top right: the player
    local player=clean(read("name"))
    if player~="" then
        label(root,wide-44-420,86,420,CoD.textSize.Condensed,CoD.fonts.Condensed,string.upper(player),1,1,1,1,LUI.Alignment.Right)
    end

    buildZombieShowcase(menu,root)
    buildSelector(menu,root)
    buildDescription(menu,root)
    styleList(menu)
    -- No globe/global/session changes. Native MP/ZM transitions and UNC data survive.
    root:registerAnimationState("shown",{alpha=1})
    MM.Organize(menu)
    -- Reconcile late injections/repositioned native spacers without reparenting.
    menu:registerEventHandler("ub_modern_layout",function(self)
        if not self.m_inputDisabled then MM.Organize(self) end
        return true
    end)
    menu:addElement(LUI.UITimer.new(250,"ub_modern_layout",false,menu))

end

-- ---------------------------------------------------------------------------
-- Install: wrap the factory. It can be called again; a wrapper is installed once per
-- factory it wraps (another module may wrap ours later, and that is fine).
-- ---------------------------------------------------------------------------
local function disableZombieStore()
 local main=CoD.MainMenu
 if not main or main.ubZombieStoreDisabled then return end
 main.ubZombieStoreDisabled=true
 for _,name in ipairs({"ShowStoreButton","AddStoreButton"})do
  local original=main[name]
  if original then main[name]=function(...)
   if CoD.isZombie then return false end
   return original(...)
  end end
 end
end
local function removeZombieStore(menu)
 if not CoD.isZombie then return end
 menu:registerEventHandler("showstorebutton",function()return true end)
 menu:registerEventHandler("open_store",function()return true end)
 local list=menu.buttonList
 if list then
  local child=list:getFirstChild()
  while child do
   local next=child:getNextSibling()
   if child==menu.ingameStoreButton or child.actionEventName=="open_store" then child:close() end
   child=next
  end
  list:setLayoutCached(false)
 end
 menu.ingameStoreButton=nil
end
function MM.Install()
    disableZombieStore()
    local create=LUI.createMenu.MainMenu
    if type(create)~="function" or create==MM.wrapper then return end
    local function modern(...)
        local controller=select(1,...)
        local menu=create(...)
        if menu then removeZombieStore(menu) end
        if menu~=nil and MM.Enabled() then
            local ok,err=pcall(MM.Apply,menu,controller)
            if not ok then MM.Log(tostring(err)) end
        end
        return menu
    end
    MM.wrapper=modern
    LUI.createMenu.MainMenu=modern
end
MM.Install()

end

-- UNC failures must construct the UNC destination, not the native System Link
-- flyout underneath the error popup. Ordinary MainMenu creation delegates.
do
local nativeMainMenu=LUI.createMenu.MainMenu
LUI.createMenu.MainMenu=function(controller,...)
 local returning=UIExpression.DvarString(controller,"ub_unc_return_pending")=="1"
 local hosting=uncHosting and UIExpression.DvarString(controller,"ub_unc_host")=="1"
 if UIExpression.DvarString(controller,"ub_unc_host")=="1" and UIExpression.DvarString(controller,"ub_unc_owned_party")=="1" then
  return LUI.createMenu.UnboundUNCHostGameLobby(controller)
 end
 if (returning or hosting) and UIExpression.DvarString(controller,"ub_dc_active")~="1" then
  Engine.SetDvar("ub_unc_return_pending","0")
  Engine.SetDvar("ub_unc_join_origin","0")
  if hosting then uncHosting=false;Engine.SetDvar("ub_unc_host","0") end
  return LUI.createMenu.UnboundOnline(controller)
 end
 return nativeMainMenu(controller,...)
end
end

-- A party refresh requests the stock lobby name. The UNC client already
-- displays that lobby under its own name, possibly underneath an editor.
do
local function joined(c)
 return UIExpression.DvarString(c,"ub_dc_active")=="1" and UIExpression.DvarString(c,"ub_party_joined")=="1" and UIExpression.DvarString(c,"ub_unc_host")~="1"
end
-- Keep the original element and sibling order. The native globe has its
-- own renderer; shader/alpha changes alone do not remove it from layout.
local hidden={}
local function retain(menu,g)
 if not g then return end
 local rec=hidden[g]
 local owner=g:getParent()
 if owner then
  rec=rec or {users=0}
  rec.parent=owner;rec.next=g:getNextSibling()
  rec.previous=g.getPreviousSibling and g:getPreviousSibling()
  hidden[g]=rec
 elseif not rec then return end
 if not menu.ubGlobeLeases[g] then menu.ubGlobeLeases[g]=true;rec.users=rec.users+1 end
 local parent=g:getParent()
 if parent then parent:removeElement(g) end
end
local function suppress(menu)
 if not menu.ubFindGameLoading then Engine.SetDvar("ub_unc_globe","0") end
 if (menu.ubFindGameLoading or menu.menuName=="UnboundUNCConnecting") and CoD.isZombie and CoD.GameMoonZombie then
  retain(menu,CoD.GameMoonZombie.gameSun)
 end
 retain(menu,CoD.globe)
 if CoD.isZombie and CoD.GameGlobeZombie then retain(menu,CoD.GameGlobeZombie.gameGlobe) end
end
local function release(menu)
 for g in pairs(menu.ubGlobeLeases) do
  -- Never let a missing record stop the lobby's close: the lobby would stay drawn under the next menu.
  local rec=hidden[g]
  if rec then rec.users=rec.users-1 end
  if rec and rec.users==0 then
   hidden[g]=nil
   local current=g==CoD.globe or (CoD.GameGlobeZombie and g==CoD.GameGlobeZombie.gameGlobe)
   current=current or (CoD.GameMoonZombie and g==CoD.GameMoonZombie.gameSun)
   if current and not g:getParent() and rec.parent:getParent() then
    if rec.next and rec.next:getParent()==rec.parent then g:addElementBefore(rec.next)
    elseif rec.previous and rec.previous:getParent()==rec.parent then g:addElementAfter(rec.previous)
    else rec.parent:addElement(g) end
   end
  end
 end
 menu.ubGlobeLeases={}
end
local function lobbyVisibility(m,loading)
 if not m or m.ubGlobeLeases then return m end
 m.ubFindGameLoading=loading
 m.ubGlobeLeases={}
 suppress(m)
 local close=m.close
 m.close=function(self,...)
  if self.ubGlobeLeases then release(self);self.ubGlobeLeases=nil end
  return close(self,...)
 end
 m:registerEventHandler("ub_lobby_globe_check",function(self)
  if self.ubGlobeLeases and not self.occludedBy then suppress(self) end
  return true
 end)
 m:addElement(LUI.UITimer.new(350,"ub_lobby_globe_check",false,m))
 return m
end
-- Repair the stock left pane after a closed popup or a rebuilt list loses focus.
local function repairLeft(m,c)
 if m.ubFocusCheck then return end;m.ubFocusCheck=true
 local previous,settled
 m:registerEventHandler("ub_unc_focus_check",function(self)
  if not self:getParent() then return true end
  local sibling=self:getNextSibling()
  while sibling do if sibling.menuName then return true end;sibling=sibling:getNextSibling() end
  if self.occludedBy then
   if self.occludedBy:getParent() then settled=false;return true end
   CoD.Menu.OcclusionChange(self,{occluded=false,controller=c});settled=false
  end
  local pane=self.buttonPane;local list=pane and pane.body and pane.body.buttonList
  if not list or self.m_inputDisabled then return true end
  local pm=self.panelManager
  if pm and pm.currentPanelIndex and pm.orderedPanels and pm.orderedPanels[pm.currentPanelIndex]~=pane then return true end
  local first=list:getFirstChild()
  if not first then return true end
  if previous~=first then previous=first;settled=false end
  local b=first
  while b do if b.isInFocus and b:isInFocus() then settled=false;return true end;b=b:getNextSibling() end
  if not settled then list:processEvent({name="gain_focus",controller=c});settled=true end
  return true
 end)
 m:addElement(LUI.UITimer.new(350,"ub_unc_focus_check",false,m))
end
local function protect(m,c)
 if not m or m.ubPartyRefreshGuard then return m end
 repairLeft(m,c);m.ubPartyRefreshGuard=true
 lobbyVisibility(m)
 m:registerEventHandler("open_menu",function(self,e)
  -- M54: also for a host's matchmaking lobby, as PC: party state can repeat the request while the match report is open over the lobby
  local mm=self.ubMatchmaking and UIExpression.DvarString(c,"net_matchmaking_playlist")~="" and UIExpression.DvarString(c,"ub_unc_host")=="1"
  if (joined(c) or mm) and (e.controller==nil or e.controller==c) and (e.menuName=="PrivateLocalGameLobby" or e.menuName=="UnboundUNCClientLobby" or (mm and e.menuName=="UnboundUNCHostGameLobby")) then return true end
  return CoD.Lobby.OpenMenu(self,e)
 end)
 return m
end
for _,key in ipairs({"PrivateLocalGameLobby","UnboundUNCClientLobby","UnboundUNCHostGameLobby"}) do
 local original=LUI.createMenu[key]
 LUI.createMenu[key]=function(c,...)
  local menu=original(c,...)
  if menu and (menu.ubUNCHost or menu.ubMatchmaking) then lobbyVisibility(menu) end
  if joined(c) then return protect(menu,c) end
  return menu
 end
end
-- M73U. Keep the stock translucent frames. Detach the scene before the
-- first draw, and restore it after the last overlapping popup closes.
for _,name in ipairs({"UnboundMMConfig","UnboundMMSearch"}) do
 local original=LUI.createMenu[name]
 LUI.createMenu[name]=function(...)
  local m=original(...)
  return lobbyVisibility(m,true)
 end
end
local open=LUI.createMenu.UnboundUNCConnecting
LUI.createMenu.UnboundUNCConnecting=function(c,...)
 return lobbyVisibility(open(c,...))
end
end


-- M42: custom maps. The RPL (F112, custom_maps.c) reads each installed map's descriptor (mods/<id>/modload.txt, map.*
-- keys) and keeps the installed, well-formed ones; this block asks it through the element method setupCustomMaps and
-- draws them: the list behind the Custom Maps pin of the Zombies globe (the table row zm_custom) and a Custom Maps
-- folder in the Multiplayer map picker (ChangeMap). Choosing a map takes the player to the lobby a stock map takes
-- them to (M41 started the match at once): in Zombies by running the stock mode selection
-- (CoD.SelectStartLocZombie.GameTypeSelected) with the values of the chosen mode, in Multiplayer by what the stock
-- picker does for a stock map. The lobby's map panel, its change-map button, the return to the globe and the UNC
-- browser's join are taught about a map that is not in the game's own table. With an older RPL the method does not
-- exist: every request answers "", no map is listed, and nothing here shows.
-- M61 (the user, 2026-11-30): the Zombies list is laid out as the Black Ops 1 "MISSION SELECT" screen, over the globe; no
-- debug lines are drawn; a map shows its own picture when its descriptor names one (F133's picture slot); the lobby of a
-- custom map leaves the globe where the stock lobby leaves it, so the stock ways out of the lobby run from the state they
-- expect, and the picture behind the lobby is the game's own backdrop, never a material that is not loaded.
do
local CM={CATEGORY="ub_custom_maps",PAGE=10,list={},mp={},mpPage=0,hasCache={}}
CoD.UnboundCustomMaps=CM
local probe
local function element() if not probe then probe=LUI.UIElement.new() end;return probe end
local function ask(request)
 local ok,r=pcall(function() return element():setupCustomMaps(request) end)
 return ok and type(r)=="string" and r or ""
end
local function fields(text) local t={};for f in string.gmatch(text,"([^|]*)|") do t[#t+1]=f end;return t end
local function word(s) return type(s)=="string" and string.find(s,"^[%l%d_]+$")~=nil end
-- A fixed label: the game's string when this language's zone has the key, else the English text.
local function text(key,english)
 local ok,v=pcall(Engine.Localize,key)
 if not ok or type(v)~="string" or v=="" or string.find(v,key,1,true) then return english end
 return v
end
local function dvar(name)
 local ok,v=pcall(function() return UIExpression.DvarString(nil,name) end)
 return ok and type(v)=="string" and v or ""
end
-- M44: while a lobby is being opened on a custom map each step leaves its name in ub_ui_repair, for the support log.
-- M61: the log file is no longer written at every step (a dozen file writes while the lobby opened: a stall each on a
-- console's card). It is written once, when the pick is over (CM.start), with the last step's name in it.
local function mark(step,zone) CM.step=step;Engine.SetDvar("ub_ui_repair","cm_"..step.."_"..tostring(zone)) end
-- M61: is a material by that name really loaded? F133 answers has|1| or has|0|; an older RPL answers "" and the
-- question stays open ("unknown": the layer's one picture is then drawn as before). A material that is not loaded is
-- never drawn: the game would draw its checkerboard.
local function has(name)
 if not word(name) then return false end
 local c=CM.hasCache
 if c[name]==nil then
  local f=fields(ask("has|"..name))
  if f[1]=="has" then c[name]=f[2]=="1" else c[name]="unknown" end
 end
 return c[name]
end
CM.has=has
-- M45: the session a pick was made in. The stock screens choose the lobby by these, in this order.
local function session()
 local function q(f) local ok,v=pcall(f);return ok and tostring(v) or "?" end
 return "systemlink="..q(function() return UIExpression.SessionMode_IsSystemlinkGame() end)
  .." local="..q(function() return Engine.GameModeIsMode(CoD.GAMEMODE_LOCAL_SPLITSCREEN) end)
  .." public="..q(function() return Engine.GameModeIsMode(CoD.GAMEMODE_PUBLIC_MATCH) end)
  .." private="..q(function() return Engine.GameModeIsMode(CoD.GAMEMODE_PRIVATE_MATCH) end)
  .." unc_host="..dvar("ub_unc_host")
end
-- M45 drew what the last pick of a custom map did in two lines at the top of the screen. M61: nothing is drawn (the
-- user: "tighten up the menu for zombies custom maps so it no longer had debug text"). The words are kept in memory
-- (CM.said); the support log has the same from ub_ui_repair, ub_ui_lobby_error and ub_ui_missing_menu.
local function board(parent,first,second)
 if first then CM.said=first;CM.saidMore=second or "" elseif second then CM.saidMore=second end
end
-- Reads the table again (the RPL reads the descriptors again and re-marks the game's map list first).
function CM.refresh()
 CM.hasCache={}        -- M61: a zone may have come or gone since the last look
 local list,head={},fields(ask("refresh"))
 if head[1]=="1" then
  local n=math.min(tonumber(head[2]) or 0,64)
  for i=0,n-1 do
   local f=fields(ask(tostring(i)))
   if (f[1]=="zm" or f[1]=="mp") and word(f[3]) and f[4] and f[4]~="" and f[5] and f[5]~="" then
    local e={kind=f[1],globe=f[2],zone=f[3],folder=f[4],title=f[5],caps=f[6] or "",loc=f[7] or "",desc=f[8] or "",thumb=f[9] or "generic",
             artMap=f[10] or "",artLoad=f[11] or "",pre=f[12] or "",rev=f[13] or "",modes={}}
    local count=math.min(tonumber(f[14]) or 0,8)
    for j=0,count-1 do
     local b=14+j*5
     if f[b+5] and f[b+1]~="" then e.modes[#e.modes+1]={label=f[b+1],gametype=f[b+2],uiGametype=f[b+3],group=f[b+4],start=f[b+5]} end
    end
    e.image=f[14+count*5+1] or ""      -- M61: F133's last field, the map's own picture file; "" from an older RPL or without one
    if #e.modes>0 then list[#list+1]=e end
   end
  end
 end
 CM.list=list;CM.fresh=true;CM.missed=nil;return list
end
-- The maps of one mode. A Zombies map with its own pin on the globe is not in the Custom Maps list.
function CM.of(kind)
 local out={}
 for _,e in ipairs(CM.list) do if e.kind==kind and (kind~="zm" or e.globe~="own") then out[#out+1]=e end end
 return out
end
function CM.find(zone)
 for _,e in ipairs(CM.list) do if e.zone==zone then return e end end
 return nil
end
-- True when the game's own map table of this mode has the map, and when that cannot be told: a map is treated as
-- custom only on the table's own word. The stock menus also set Tranzit names the table has no row for
-- (CoD.Zombie.MAP_ZM_TRANSIT_TM); every zm_transit name is the game's own.
function CM.stock(zone)
 if type(zone)~="string" or zone=="" or string.sub(zone,1,10)=="zm_transit" then return true end
 local ok,v=pcall(function() return UIExpression.TableLookup(nil,CoD.mapsTable,0,zone,0) end)
 if not ok or CoD.mapsTable==nil then return true end
 return type(v)=="string" and v~=""
end
-- The title of an installed custom map, for a screen that only has its zone name (the UNC browser). nil if not one.
function CM.title(zone)
 if not CM.fresh then pcall(CM.refresh) end
 local e=CM.find(zone)
 return e and e.title or nil
end
-- The one picture every custom map shows. The unbound layer names its material in the string UB_CUSTOM_MAP_ART; a layer
-- without that string has no picture, and none is drawn (a material that is not loaded would draw the engine's default).
function CM.art()
 local v=text("UB_CUSTOM_MAP_ART","")
 return word(v) and v or nil
end
-- M61: the material a custom map's picture is drawn with: the preview slot when the layer has it (a square picture, as
-- the Black Ops 1 previews are), else the layer's one picture unless the RPL says it is not loaded. nil: no picture.
function CM.slot()
 if has("menu_ub_map_preview")==true then return "menu_ub_map_preview" end
 local art=CM.art()
 if art and has(art)~=false then return art end
 return nil
end
-- ... and what it shows: F133 copies that map's own picture file into the material's image, or puts the image's own
-- pixels back for a map without one (zone "" asks for that too). The material to draw, or nil.
function CM.picture(zone)
 local slot=CM.slot()
 if slot then ask("image|"..slot.."|"..(word(zone) and zone or "")) end
 return slot
end
-- A package whose folder carries loose files (scripts, a fastfile) says map.mod=1 in its descriptor and is loaded as a
-- mod before its map is used. The RPL's record does not carry the key (F112 ignores keys it does not know), so the
-- descriptor is read here, the way the MODS menu reads it.
local function packaged(folder)
 local M=CoD.ModsMenu
 if not (M and M.ReadText) then return false end
 local ok,source=pcall(M.ReadText,element(),"mods/"..folder.."/modload.txt")
 if not ok or type(source)~="string" then return false end
 for line in string.gmatch(source,"[^\r\n]+") do
  local v=string.match(line,"^%s*[Mm][Aa][Pp]%.[Mm][Oo][Dd]%s*=%s*(%S*)%s*$")
  if v then return v=="1" end
 end
 return false
end
-- "ready": the map needs no mod, or its package is the loaded mod. "loading": the loader took the request (it answers
-- "active" a moment later; with another mod loaded it rebuilds the menus first). Else the loader's own reply.
function CM.package(e)
 if e.mod==nil then e.mod=packaged(e.folder) end
 if not e.mod then return "ready" end
 local L=CoD.UnboundModLifecycle
 if not (L and L.load and L.status) then return "unavailable" end
 local ok,s=pcall(L.status,element())
 if ok and type(s)=="table" and s.phase=="active" and s.current==e.folder then return "ready" end
 local sent,r=pcall(L.load,element(),{id=e.folder,name=e.title,cmds={},reload=false})
 r=sent and tostring(r) or "error"
 if r=="unchanged" then return "ready" end
 if r=="accepted" then CM.wait={e=e,ticks=0};return "loading" end
 return r
end
-- The console lines that start a map in one of its modes: what a loader mod's cmd= holds. nil if a field is not a plain word.
function CM.commands(e,mode)
 if not (word(e.zone) and word(mode.gametype) and word(mode.uiGametype)) then return nil end
 local c={"g_gametype "..mode.gametype,"ui_gametype "..mode.uiGametype}
 if e.kind=="zm" then
  if not (word(mode.group) and word(mode.start)) then return nil end
  c[#c+1]="ui_zm_gamemodegroup "..mode.group;c[#c+1]="ui_zm_mapstartlocation "..mode.start
 end
 c[#c+1]="ui_mapname "..e.zone
 if e.pre~="" then
  if string.find(e.pre,"[;\r\n\"]") then return nil end
  c[#c+1]=e.pre
 end
 c[#c+1]="map "..e.zone
 return c
end
-- The direct start M41 gave every map, kept for a mode the stock lobby cannot hold (see CM.lobbyMode): "accepted" when
-- the map is being started. The package is loaded as a mod first; when it is already the loaded mod the lines are run.
function CM.launch(menu,controller,e,mode)
 local L,c=CoD.UnboundModLifecycle,CM.commands(e,mode)
 local reply
 if not c then reply="invalid"
 elseif not (L and L.load) then reply="unavailable"
 else
  local ok,r=pcall(L.load,menu,{id=e.folder,name=e.title,cmds=c,reload=false})
  reply=ok and tostring(r) or "error"
  if reply=="unchanged" then for _,line in ipairs(c) do Engine.Exec(controller,line) end;reply="accepted" end
 end
 Engine.SetDvar("ub_ui_repair","cm_launch_"..e.zone.."_"..reply)
 return reply
end
-- A map's pre line sets one dvar: "<name> <value>", or "set <name> <value>" / "seta <name> <value>". The value it
-- replaces is kept and put back as soon as that map is no longer the selected one (another map is picked, the globe
-- is opened, a lobby on another map is joined), so a custom map's setting never reaches a stock map or another custom
-- map. It is kept in dvars, not in this file's memory: the menus are loaded again around a match. A line whose name is
-- not a dvar with a value (a command, say) is run and cannot be put back.
local function preName(pre)
 local name=string.match(pre,"^%s*[Ss][Ee][Tt][Aa]?%s+([%w_]+)%s+%S") or string.match(pre,"^%s*([%w_]+)%s+%S")
 if name and (string.lower(name)=="set" or string.lower(name)=="seta") then return nil end
 return name
end
function CM.restorePre()
 local zone,name,old=dvar("ub_cm_pre_zone"),dvar("ub_cm_pre_name"),dvar("ub_cm_pre_old")
 if zone=="" then return false end
 Engine.SetDvar("ub_cm_pre_zone","")
 if name~="" and string.find(name,"^[%w_]+$") then Engine.SetDvar(name,old) end
 return true
end
function CM.applyPre(controller,e)
 CM.restorePre()
 if e.pre=="" then return end
 local name=preName(e.pre)
 local old=name and dvar(name) or ""
 Engine.Exec(controller,e.pre)
 if name and old~="" then Engine.SetDvar("ub_cm_pre_name",name);Engine.SetDvar("ub_cm_pre_old",old);Engine.SetDvar("ub_cm_pre_zone",e.zone) end
end
-- From the half-second watchdog.
function CM.watch(top)
 local zone=dvar("ub_cm_pre_zone")
 if zone~="" and dvar("ui_mapname")~=zone then CM.restorePre() end
 -- M44: two seconds after a lobby was asked for, what is on top and whether it takes input goes to the support log.
 if CM.after then
  CM.after=CM.after-1
  if CM.after<=0 then
   CM.after=nil
   local g=CoD.GameGlobeZombie and CoD.GameGlobeZombie.gameGlobe
   Engine.SetDvar("ub_ui_lobby_error",(dvar("ub_ui_lobby_error")).." | after: top="..tostring(top and top.menuName).." input_off="..tostring(top and top.m_inputDisabled)
    .." occluded="..tostring(top and top.occludedBy~=nil).." globe_animating="..tostring(g and g.isAnimating).." first_map="..tostring(g and g.isGoToFirstMap).." map="..dvar("ui_mapname"))
   board(nil,nil,dvar("ub_ui_lobby_error"))     -- M61: kept in memory and in the dvar; no file write, nothing drawn
  end
 end
 if CM.dress then pcall(CM.dress,top) end   -- M48: a lobby built before this script ran (after a match)
 -- M64: after OTHER MAPS the globe's screen is watched until it takes input (CM.toStock, CM.globeRepair)
 local t=CM.toGlobe
 if t then
  local on=top~=nil and top.menuName=="SelectMapZM"
  if on and not top.m_inputDisabled then CM.toGlobe=nil
  elseif not on and t>=4 then CM.toGlobe=nil
  else
   CM.toGlobe=t+1
   if on and (t==6 or t==12) then pcall(CM.globeRepair,top,t) end
  end
 end
end
-- A Zombies mode the stock lobby can hold: the lobby reads its player limits from CoD.Zombie.GameTypeGroups by
-- ui_gametype, with no guard, so the gametype must be one of that table's, the same for the server and the menu.
function CM.lobbyMode(e,mode)
 local g,s=CoD.Zombie and CoD.Zombie.GameTypeGroups,CoD.SelectStartLocZombie
 return e.kind=="zm" and word(e.zone) and word(mode.gametype) and mode.gametype==mode.uiGametype and word(mode.group) and word(mode.start)
        and type(g)=="table" and type(g[mode.gametype])=="table" and s~=nil
        and (e.pre=="" or not string.find(e.pre,"[;\r\n\"]"))
end
-- The stock selection is kept while a custom map is the chosen one and put back before the stock globe is built: the
-- globe and the screens behind it read columns of the map's table row, and a custom map has no row.
local function keepStock()
 local now=dvar("ui_mapname")
 if now~="" and CM.stock(now) then CM.last={map=now,start=dvar("ui_zm_mapstartlocation"),group=dvar("ui_zm_gamemodegroup"),gametype=dvar("ui_gametype")} end
end
function CM.restoreStock()
 if not CoD.isZombie then return false end
 local now=dvar("ui_mapname")
 if now=="" or CM.stock(now) then return false end
 local s,Z=CM.last,CoD.Zombie
 if s then
  Engine.SetDvar("ui_mapname",s.map)
  if s.start~="" then Engine.SetDvar("ui_zm_mapstartlocation",s.start) end
  if s.group~="" then Engine.SetDvar("ui_zm_gamemodegroup",s.group) end
  if s.gametype~="" then Engine.SetDvar("ui_gametype",s.gametype) end
 else
  Engine.SetDvar("ui_mapname",Z and Z.MAP_ZM_TRANSIT or "zm_transit")
  if Z and Z.GetDefaultStartLocationForMap and Z.GetDefaultGameTypeGroupForMap and Z.GetDefaultGameTypeForMap then
   Engine.SetDvar("ui_zm_mapstartlocation",Z.GetDefaultStartLocationForMap())
   Engine.SetDvar("ui_zm_gamemodegroup",Z.GetDefaultGameTypeGroupForMap())
   Engine.SetDvar("ui_gametype",Z.GetDefaultGameTypeForMap())
  end
 end
 Engine.SetDvar("ub_ui_repair","cm_restore_"..now)
 return true
end
-- The globe as the stock lobby expects it: out of view above the screen, the flat map in its place. Stock reaches
-- this state by its start-location screen (GameGlobeZombie.MoveUp), or at once by MoveToExpectedMap, which this
-- repeats without that function's read of the map's table row.
-- M47: the stock MoveToExpectedMap without its last line, the turn of the globe to the map's latitude and longitude
-- (columns 16 and 17 of the map's table row, which a custom map does not have).
local function globeAway()
 local G=CoD.GameGlobeZombie
 local g=G and G.gameGlobe
 if not g then return false end
 if CoD.globe then CoD.globe.shown=true end
 g:beginAnimation("move_to_expected_map");g:setAlpha(0);g:setZoom(600)
 g:setLeftRight(false,false,-1440,1440);g:setTopBottom(false,false,-1440+(G.PlaceYOffSet or 0),1440+(G.PlaceYOffSet or 0))
 g:setShaderVector(0,2,2,0,0)
 return true
end
-- Each part after the globe is on its own: the flat map reads the map's row too, and what it cannot do for a map
-- without one must not stop the rest.
local function globeUp()
 local G=CoD.GameGlobeZombie
 if not globeAway() then return end
 G.MoveToCenterPathNodeCurrentIndex=(G.MoveToCenterPathNodeCount or 5)+1
 pcall(function() if CoD.GameMapZombie and CoD.GameMapZombie.SwitchToMapDirect then CoD.GameMapZombie.SwitchToMapDirect(2,true,0) end end)
 pcall(function() if CoD.GameMoonZombie and CoD.GameMoonZombie.FadeOutFlares then CoD.GameMoonZombie.FadeOutFlares() end end)
 pcall(function() if CoD.Fog and CoD.Fog.Hide then CoD.Fog.Hide(0) end end)
end
-- What is behind the lobby of a custom map. M48 gave it the look of a joined lobby (the globe turning in the corner).
-- The stock ways out of a lobby (GameGlobeZombie.MoveToCornerFromUp, MoveDownShow) start from the state the stock
-- lobby leaves the globe in, out of view above the screen: from the corner they flew the globe across the screen and
-- back, and the flat map's own animation could be cut short, which is what ends the leave (the user, 2026-11-30:
-- "sometimes the globe in the back acts strange or glitches ... sometimes backing out or changing map does not
-- properly work"). M61: the globe is put where stock puts it (globeUp), and the picture behind the lobby is the
-- game's own backdrop (the flat map's default material, by the wrap of GameMapZombie.SwitchToMapDirect in
-- CM.install): stock would set menu_<map>_map_blur, which a custom map does not have and which the game draws as a
-- checkerboard once it reports the missing picture "ready". Once per visit: a lobby builds its buttons many times, and
-- a call during the way out would cut that animation short.
local function lobbyGlobe()
 local map=dvar("ui_mapname")
 if CM.corner==map then return end
 CM.corner=map
 pcall(globeUp)
end
-- The flat map behind everything, for a map without pictures: the default backdrop, shown, in the size stock asks for,
-- with what else the stock function does (the rocks hidden). A late "streamed image ready" of the picture shown before
-- must not show anything.
local function flatMap(scale,blur,time)
 local GM=CoD.GameMapZombie
 local g=GM and GM.gameMap
 if not g then return end
 g:registerEventHandler("streamed_image_ready",function() return true end)
 if GM.defaultMaterial then g:setImage(GM.defaultMaterial) end
 g:setAlpha(GM.defaultMaterial and 1 or 0)
 if time~=nil and time>0 then g:beginAnimation("map",time) end
 g:setScale(scale)
 pcall(function() CoD.GameRockZombie.HideAll() end)
end
-- Zombies, from the globe: the stock mode selection, run from the screen under the list. It sets the gametype and the
-- party's limits and opens the lobby of the session the player is in (System Link, which a UNC host also is; local;
-- online private), then closes that screen.
-- M44: the steps of the stock function are written out here, in its order (decompiled Wii U
-- ui_mp/t6/zombie/selectstartloczombie.lua, GameTypeSelected), each with its mark. Left out of the stock function: its
-- Tranzit map-name rule (SetUIMapName) and its one-time difficulty question for a first private game.
function CM.enter(owner,controller,e,mode)
 local ref,rules=mode.gametype,CoD.Zombie.GameTypeGroups[mode.gametype]
 CM.entering=true
 mark("s1",e.zone)
 keepStock()
 -- M46: a public-match session is made private first: what the stock Custom Games entry does before it opens the
 -- globe (CoD.SwitchToPrivateLobby, then an empty start location), with the PC Declassified pack's solo entry's one
 -- more line for a solo session (party_maxplayers 1; the party's limit is set again below from the game mode, as the
 -- stock mode selection does there too). The switch may set the map and mode to its defaults, so it comes before
 -- the custom map is set.
 if CM.toPrivate then
  mark("s1_private",e.zone)
  local solo=CoD.PlaylistCategoryFilter~=nil and CoD.PlaylistCategoryFilter==CoD.Zombie.PLAYLIST_CATEGORY_FILTER_SOLOMATCH
  CoD.SwitchToPrivateLobby(controller)
  if solo then Dvar.party_maxplayers:set(1) end
  Engine.SetDvar("ui_zm_mapstartlocation","")
  mark("s1_private_done",e.zone)
 end
 Engine.SetDvar("ui_mapname",e.zone)
 CM.applyPre(controller,e)
 mark("s2",e.zone)
 CM.corner=nil;pcall(lobbyGlobe)
 -- the stock start-location screen names itself to the globe and the flat map when it is built
 pcall(function() CoD.GameGlobeZombie.gameGlobe.currentMenu=owner;CoD.GameMapZombie.gameMap.currentMenu=owner end)
 mark("s3",e.zone)
 local previous=dvar("ui_gametype")
 Engine.Exec(controller,"resetCustomGametype");Engine.SetGametype(ref)
 Engine.SetDvar("ui_gametype",ref);Engine.SetDvar("ui_zm_gamemodegroup",mode.group);Engine.SetDvar("ui_zm_mapstartlocation",mode.start)
 Engine.Exec(controller,"xupdatepartystate")
 mark("s4",e.zone)
 Engine.SetProfileVar(controller,CoD.profileKey_gametype,ref);Engine.PartyHostClearUIState();Engine.CommitProfileChanges(owner.m_ownerController)
 if previous~=ref then Engine.PartyHostReassignTeams() end
 Engine.PartySetMaxPlayerCount(rules.maxPlayers)
 local lobby
 if UIExpression.SessionMode_IsSystemlinkGame()==1 then
  mark("s5_systemlink",e.zone)
  lobby=owner:openMenu("PrivateLocalGameLobby",controller)
  mark("s6_systemlink",e.zone)
  lobby:setPreviousMenu("MainMenu")
  Dvar.party_maxplayers_systemlink:set(rules.maxPlayers);Dvar.party_maxlocalplayers_systemlink:set(rules.maxLocalPlayers)
 elseif Engine.GameModeIsMode(CoD.GAMEMODE_LOCAL_SPLITSCREEN)==true then
  mark("s5_local",e.zone)
  if CoD.isWIIU then
   local limit=UIExpression.DvarInt(nil,"party_maxlocalplayers_privatematch")
   if limit<rules.maxPlayers then Dvar.party_maxplayers:set(limit) end
  end
  lobby=owner:openMenu("SplitscreenGameLobby",controller)
  mark("s6_local",e.zone)
  lobby:setPreviousMenu("MainMenu")
  Dvar.party_maxplayers_local_splitscreen:set(rules.maxLocalSplitScreenPlayers);Dvar.party_maxlocalplayers_local_splitscreen:set(rules.maxLocalSplitScreenPlayers)
 else
  mark("s5_online",e.zone)
  lobby=owner:openMenu("PrivateOnlineGameLobby",controller)
  mark("s6_online",e.zone)
  lobby:setPreviousMenu("MainLobby")
  lobby:registerAnimationState("hide",{alpha=0});lobby:animateToState("hide")
  lobby:registerAnimationState("show",{alpha=1});lobby:animateToState("show",500)
  Dvar.party_maxplayers_privatematch:set(rules.maxPlayers);Dvar.party_maxlocalplayers_privatematch:set(rules.maxLocalPlayers)
 end
 mark("s7",e.zone)
 Engine.Exec(controller,"xsessionupdate")
 owner:close()
 mark("s8",e.zone)
 Engine.SetDvar("ui_mapname",e.zone)
 return "lobby"
end
-- Zombies, from the lobby's change-map button: the same settings, in the lobby that is open.
function CM.change(owner,controller,e,mode)
 local previous=dvar("ui_gametype")
 Engine.Exec(controller,"resetCustomGametype");Engine.SetGametype(mode.gametype)
 Engine.SetDvar("ui_gametype",mode.gametype);Engine.SetDvar("ui_zm_gamemodegroup",mode.group)
 Engine.SetDvar("ui_zm_mapstartlocation",mode.start);Engine.SetDvar("ui_mapname",e.zone)
 CM.applyPre(controller,e)
 Engine.Exec(controller,"xupdatepartystate");Engine.PartyHostClearUIState()
 if previous~=mode.gametype then Engine.PartyHostReassignTeams() end
 Engine.PartySetMaxPlayerCount(CoD.Zombie.GameTypeGroups[mode.gametype].maxPlayers)
 Engine.SystemNeedsUpdate(nil,"lobby");Engine.SystemNeedsUpdate(nil,"game_options")
 Engine.Exec(controller,"xsessionupdate")
 if CoD.GameMapZombie and CoD.GameMapZombie.SwitchToMapDirect then pcall(CoD.GameMapZombie.SwitchToMapDirect,2,true,0) end
 return "changed"
end
local function say(menu,line)
 local target=menu and (menu.cmStatus or (menu.infoContainer and menu.infoContainer.description))
 if target then target:setText(line) end
end
local function report(menu,reply,e)
 local line=reply=="accepted" and ("Loading "..e.title.."...")
  or reply=="loading" and ("Loading the map package for "..e.title..". Select the map again in a moment.")
  or reply=="busy" and "A mod is loading or unloading. Try again in a moment."
  or reply=="unavailable" and "Custom maps need the mod loader, which did not answer."
  or reply=="matchmaking" and "Custom maps are not part of Find Game. Host a lobby to play one."
  or "This map cannot be started ("..reply..")."
 say(menu,line)
 if reply=="accepted" then menu.cmStarted=true end
end
-- A menu is a userdata in the game (ConstructLUIElement), a table only in a test: its type is not asked.
local function open(menu) return menu~=nil and menu.cmOpen==true and menu.getParent~=nil and menu:getParent()~=nil end
local function screenLike(menu) return menu~=nil and menu.openMenu~=nil and menu.getParent~=nil and menu:getParent()~=nil end
local function publicMatch() local ok,v=pcall(function() return Engine.GameModeIsMode(CoD.GAMEMODE_PUBLIC_MATCH) end);return ok and v==true end
-- The list and its mode question leave at once (CoD.Menu.goBack has no closing animation), the upper one first.
local function closeScreens(controller)
 for _,key in ipairs({"modeMenu","listMenu"}) do
  local m=CM[key];CM[key]=nil
  if open(m) then m.cmOpen=false;CoD.Menu.goBack(m,controller) end
 end
end
-- One mode of a Zombies map was chosen.
function CM.start(menu,controller,e,mode)
 if menu.cmStarted then return "started" end
 local MM,reply=CoD.UnboundMatchmaking,nil
 local owner,lobby=CM.owner,CM.ownerLobby
 -- M45: the session, and where the lines on the screen hang, are taken before anything is closed.
 local where,parent=session(),nil
 pcall(function() parent=screenLike(owner) and owner:getParent() or menu:getParent() end)
 Engine.SetDvar("ub_ui_missing_menu","cm_session "..where)
 -- Why a pick takes the direct start M41 gave every map and not the lobby. In a public-match session the stock
 -- screens pick a playlist, not a game mode, and open the public lobby: a custom map has no playlist. The stock
 -- screens ask for System Link and local play first, so a session of either kind is never taken for a public one.
 local direct=nil
 if not CM.lobbyMode(e,mode) then direct="the lobby cannot hold its mode"
 elseif not screenLike(owner) then direct="no screen under the list"
 end
 -- M46: the stock Solo Play entry starts a public player-match session (CoD.SwitchToPlayerMatchLobby with the solo
 -- playlist filter), and so does Find Match: stock goes on to a playlist and the public lobby, and a custom map has
 -- no playlist. Such a session is made a private one before the lobby is opened (CM.enter). It keeps the direct
 -- start only where the game has no switch, or where the list was opened from a lobby (a private lobby is never in
 -- a public session, so that is not expected).
 local public=publicMatch() and not string.find(where,"systemlink=1",1,true) and not string.find(where,"local=true",1,true)
 if not direct and public and (lobby or type(CoD.SwitchToPrivateLobby)~="function") then direct="public-match session" end
 local private=public and not direct
 CM.toPrivate=private or nil
 if MM and MM.zombieSelecting then reply="matchmaking"
 elseif direct then reply=CM.launch(menu,controller,e,mode)
 else
  reply=CM.package(e)
  if reply=="ready" then
   closeScreens(controller)
   CM.step="";Engine.SetDvar("ub_ui_lobby_error","")
   local ok,r=pcall(lobby and CM.change or CM.enter,owner,controller,e,mode)
   reply=ok and r or "error"
   CM.entering=nil;CM.toPrivate=nil
   if not ok then Engine.SetDvar("ub_ui_lobby_error","custom map: step "..tostring(CM.step)..": "..tostring(r)) end
   Engine.SetDvar("ub_ui_repair","cm_"..reply.."_"..e.zone.."_"..mode.gametype)
   if not ok then ask("log") end      -- M61: the support log file is written at once only when the lobby did not open
   CM.after=4
   board(parent,"Custom map "..e.zone..": "..reply..(lobby and " (in the lobby)" or "")..(private and " (session made private)" or "").." | last step "..tostring(CM.step).." | "..where,ok and "" or tostring(r))
   return reply
  end
 end
 -- M45: an outcome that is not the lobby is recorded too (CM.launch has left its own mark in ub_ui_repair).
 if direct and reply~="matchmaking" then Engine.SetDvar("ub_ui_lobby_error","custom map: direct start, "..direct)
 else Engine.SetDvar("ub_ui_repair","cm_"..tostring(reply).."_"..e.zone) end
 ask("log")
 board(parent,"Custom map "..e.zone..": "..tostring(reply)..(direct and reply~="matchmaking" and " by the direct start ("..direct..")" or "").." | "..where,"")
 report(menu,reply,e);return reply
end
-- One mode: use it. Several: ask which.
function CM.choose(menu,controller,e)
 if menu.cmStarted then return "started" end
 if #e.modes>1 then CM.pick=e;menu:openPopup("UnboundCustomMapModes",controller);return "modes" end
 return CM.start(menu,controller,e,e.modes[1])
end
-- While a package loads, the list says where it is. The lobby is not opened from here: the player selects again.
function CM.waiting(menu)
 local w,L=CM.wait,CoD.UnboundModLifecycle
 if not w then return end
 w.ticks=w.ticks+1
 local ok,s=pcall(L.status,element())
 if ok and type(s)=="table" then
  if s.phase=="active" and s.current==w.e.folder then CM.wait=nil;say(menu,w.e.title.." is ready. Select it again.");return end
  if s.phase=="error" then CM.wait=nil;say(menu,"The map package for "..w.e.title.." could not be loaded. See the MODS menu.");return end
 end
 if w.ticks>=150 then CM.wait=nil;say(menu,"The map package is still loading. Select the map again in a moment.") end
end
-- Multiplayer: what the stock picker does for a stock map (CoD.ChangeMap.MapSelected), without writing the map to the
-- profile. The lobby keeps its game mode when the map lists it, else it takes the map's first.
function CM.pickMP(menu,controller,e)
 local reply=CM.package(e)
 if reply~="ready" then report(menu,reply,e);return reply end
 if not (word(e.zone) and menu.goBack and (e.pre=="" or not string.find(e.pre,"[;\r\n\"]"))) then reply=CM.launch(menu,controller,e,e.modes[1]);report(menu,reply,e);return reply end
 local current,mode=dvar("ui_gametype"),nil
 for _,m in ipairs(e.modes) do if m.gametype==current then mode=m;break end end
 if not mode then
  mode=e.modes[1]
  if word(mode.gametype) and mode.gametype~=current then Engine.SetGametype(mode.gametype);Engine.SetDvar("ui_gametype",mode.gametype) end
 end
 if menu.mapButtonList and menu.mapButtonList.saveState then menu.mapButtonList:saveState() end
 Engine.SetDvar("ui_mapname",e.zone)
 CM.applyPre(controller,e)
 Engine.Exec(controller,"xupdatepartystate")
 if menu.occludedMenu then menu.occludedMenu:processEvent({name="map_update",controller=controller,map=e.zone}) end
 Engine.PartyHostClearUIState();Engine.SystemNeedsUpdate(nil,"lobby");Engine.SystemNeedsUpdate(nil,"game_options")
 Engine.SetDvar("ub_ui_repair","cm_lobby_"..e.zone.."_"..mode.gametype)
 menu:goBack(menu.m_ownerController)
 return "lobby"
end
-- The UNC browser asks before it joins a lobby: nil when this console can take the lobby's map, else the line to show.
-- A map of the other mode is not judged here (the table at hand is this mode's).
function CM.joinNote(zone)
 if type(zone)~="string" or zone=="" or string.sub(zone,1,3)~=(CoD.isZombie and "zm_" or "mp_") or CM.stock(zone) then return nil end
 local e=CM.find(zone)
 if not e then pcall(CM.refresh);e=CM.find(zone) end
 if not e then return "That lobby is on a custom map this console does not have ("..zone..")." end
 local p=CM.package(e)
 if p=="ready" then return nil end
 if p=="loading" then return "Loading the map package for "..e.title..". Select the lobby again in a moment." end
 return "The map package for "..e.title.." could not be loaded ("..p..")."
end
local function mine(m,controller,event) return not m.m_inputDisabled and not (event and event.controller~=nil and event.controller~=controller) end
-- M61: the Custom Maps screens, laid out as the Black Ops 1 "MISSION SELECT" screen (the user, 2026-11-30, with a
-- picture of it: "i want this to appear over the normal globe when selecting our custom map selector ... with the
-- layout identical"). The numbers are that screen's, measured on the picture and on the T5 menu levels_zombie (its
-- rectangles are in 640 x 480 units about the centre, drawn at 1.5 on a 720-line screen): the panel 856 x 570, the
-- heading in its top left corner, eleven rows of 300 x 25.5 every 28.5 from 172.5 down the left side, the row in focus
-- white with dark letters and the select button's mark, the map's name over its picture on the right and its
-- description centred under it. Everything is placed from the centre of the screen. No backing of the game's is added,
-- so the globe stays behind it, darkened.
-- The red panel and its blood mask are Black Ops 1's own pictures, drawn when the layer has their materials
-- (menu_zombie_lobby_frame_outer_ingame, menu_zom_lobby_blood_big01); without them the same places are flat colours.
-- A plain coloured rectangle is an image without a material, as the main menu's panels are.
local WHITE,BLACK={1,1,1},{0,0,0}
local ROWS,ROW,GAP,LIST_L,LIST_T,LIST_W=11,25.5,3,-405,-187.5,300
local HEADING="MISSION SELECT"
local function at(l,t,w,h,more)
 local d={leftAnchor=false,rightAnchor=false,left=l,right=l+w,topAnchor=false,bottomAnchor=false,top=t,bottom=t+h}
 if more then for k,v in pairs(more) do d[k]=v end end
 return d
end
local function flat(parent,l,t,w,h,c,a) local e=LUI.UIImage.new(at(l,t,w,h,{red=c[1],green=c[2],blue=c[3],alpha=a}));parent:addElement(e);return e end
local function picture(parent,l,t,w,h,material,more) local e=LUI.UIImage.new(at(l,t,w,h,more));e:setImage(RegisterMaterial(material));parent:addElement(e);return e end
local function words(parent,l,t,w,h,font,align,c)
 local e=LUI.UIText.new(at(l,t,w,h,{font=font,alignment=align,red=c[1],green=c[2],blue=c[3],alpha=1}));parent:addElement(e);return e
end
-- What is behind the list and the texts, back to front. The panel's picture is larger than the panel: its opaque part
-- (49..974 of 1024 across, 25..487 of 512 down) is what lies on the 856 x 570.
local function dress(m)
 flat(m,-640,-360,1280,720,BLACK,0.5)
 if has("menu_zombie_lobby_frame_outer_ingame")==true then picture(m,-473.3,-315.8,947.6,631.7,"menu_zombie_lobby_frame_outer_ingame")
 else flat(m,-428,-285,856,570,{0.26,0.02,0.02},0.9);flat(m,-428,-285,856,62,{0.08,0,0},0.55) end
 if has("menu_zom_lobby_blood_big01")==true then picture(m,-426.6,-282.75,853.2,565.5,"menu_zom_lobby_blood_big01",{red=0.8,green=0,blue=0,alpha=0.125}) end
end
-- A row of the list is the game's own list button (its focus, its sounds, its way through the list), given the look:
-- no brackets, its label 27 in from the left (the mark's place), white, dark while the row has the focus. The row's
-- dark band, its white bar and the select button's mark are parts of the row itself, behind and beside its label, so
-- they are where the row is whatever the list does with its rows.
local function dressRow(b)
 local t=b.label
 if (type(t)~="userdata" and type(t)~="table") or not t.registerAnimationState then return end
 b:registerAnimationState("default",{leftAnchor=true,rightAnchor=true,left=0,right=0,topAnchor=true,bottomAnchor=false,top=0,bottom=ROW,alpha=1})
 b:animateToState("default")
 if b.brackets and b.container then
  b.brackets:close();b.brackets=LUI.UIElement.new();b.container:addElement(b.brackets)
 end
 local half=12.5      -- M62: the label as tall as the row lets it be (the user, after the first run of M61: "the text needs to be a larger font")
 t:registerAnimationState("default",{leftAnchor=true,rightAnchor=true,left=27,right=0,topAnchor=false,bottomAnchor=false,top=-half,bottom=half,
                                     alignment=LUI.Alignment.Left,red=1,green=1,blue=1,alpha=1})
 t:registerAnimationState("button_over",{leftAnchor=true,rightAnchor=true,left=27,right=0,topAnchor=false,bottomAnchor=false,top=-half,bottom=half,
                                         alignment=LUI.Alignment.Left,red=0.07,green=0.07,blue=0.07,alpha=1})
 t:animateToState("default")
 -- each of the three is on its own: a row without one of them is still a row
 pcall(function()
  local whole={leftAnchor=true,rightAnchor=true,left=0,right=0,topAnchor=true,bottomAnchor=true,top=0,bottom=0}
  local band=LUI.UIImage.new(at(0,0,0,0,whole));band:setRGB(0,0,0);band:setAlpha(0.22);band:addElementBefore(t)
  local bar=LUI.UIImage.new(at(0,0,0,0,whole));bar:setRGB(1,1,1);bar:setAlpha(0);bar:addElementBefore(t)
  b.cmBar=bar
 end)
 pcall(function()
  local mark=LUI.UIText.new({leftAnchor=true,rightAnchor=false,left=2,right=27,topAnchor=false,bottomAnchor=false,top=-half,bottom=half,
                             font=CoD.fonts.Default,alignment=LUI.Alignment.Left,red=1,green=1,blue=1,alpha=1})
  mark:setText(CoD.buttonStrings and CoD.buttonStrings.primary or "");mark:setAlpha(0)
  local parent=t.getParent and t:getParent() or b
  parent:addElement(mark);b.cmMark=mark
 end)
end
-- The white bar and the mark are shown on the row that has the focus, and taken off the row that had it: the row that
-- loses the focus is not asked to say so.
-- M63: a map's description (the descriptor's map.desc, up to 240 bytes with RPL F134) on several lines under the picture.
-- The game's text element draws one line, so the text is cut into lines here, each measured with the game's own routine,
-- and each line is an element of its own, centred. The letters are as large as the room allows: 26 high for up to four
-- lines (the official three-line texts), 22 for five, 19 for six; what six lines of 19 cannot hold is not drawn.
local DESC_L,DESC_T,DESC_W,DESC_MAX=-20,160,400,6
local DESC_SIZES={{26,4},{22,5},{19,6}}
local function wide(s,font,high)
 if type(GetTextDimensions)=="function" then
  local ok,x,_,right=pcall(GetTextDimensions,s,font,high)
  if ok and type(x)=="number" and type(right)=="number" then return math.abs(right-x) end
 end
 return #s*high*0.32
end
local function cut(s,font,high,pixels)
 local out,line={},""
 for w in string.gmatch(s,"%S+") do
  local try=line=="" and w or line.." "..w
  if line~="" and wide(try,font,high)>pixels then out[#out+1]=line;line=w else line=try end
 end
 if line~="" then out[#out+1]=line end
 return out
end
local function describe(m,s)
 s=tostring(s or "")
 m.cmDesc:setText(s)
 if not m.cmLines or #m.cmLines<DESC_MAX then return end
 local ok=pcall(function()
  local font,high,set=CoD.fonts.Default,nil,nil
  for _,size in ipairs(DESC_SIZES) do
   high,set=size[1],cut(s,font,size[1],DESC_W-8)
   if #set<=size[2] then break end
  end
  for i=1,DESC_MAX do
   local e=m.cmLines[i]
   e:setTopBottom(false,false,DESC_T+(i-1)*high,DESC_T+i*high);e:setText(set[i] or "")
  end
  m.cmDescHigh=high
 end)
 if not ok then
  for i=1,DESC_MAX do pcall(function() m.cmLines[i]:setText("") end) end
  m.cmDesc:setAlpha(1)
 end
end
CM.describe=describe
local function focusRow(m,b)
 local was=m.cmFocus
 if was and was~=b then
  if was.cmBar then was.cmBar:setAlpha(0) end
  if was.cmMark then was.cmMark:setAlpha(0) end
 end
 m.cmFocus=b
 if b.cmBar then b.cmBar:setAlpha(1) end
 if b.cmMark then b.cmMark:setAlpha(1) end
end
local function screen(name,controller,title)
 local m=CoD.Menu.New(name);m:setOwner(controller)
 -- what is added first is drawn behind the rest. If a part of the dressing cannot be made the rest still stands.
 m.cmDressed=pcall(dress,m)
 m.title=title
 -- M62: larger text, and each text where the official screen has it (measured side by side on the user's two pictures): the heading's
 -- letters centred 98 down the screen from 237 across, the map's name centred 190 down, the description from 523.
 pcall(function() local h=words(m,-403,-286,520,42,CoD.fonts.Big,LUI.Alignment.Left,WHITE);h:setText(title);m.cmHeading=h end)
 m:addBackButton()
 -- M62: the Back prompt where the official screen has it, under the panel's left edge (237 across, 657 down); the game's own
 -- place for it is the corner of the menu's frame, lower and further left
 pcall(function()
  local bar,high=m.leftButtonPromptBar,CoD.ButtonPrompt and CoD.ButtonPrompt.Height or 25
  if bar then bar:setLeftRight(false,false,-403,237);bar:setTopBottom(false,false,297-high/2,297+high/2) end
 end)
 local list=CoD.ButtonList.new();m.buttonList=list
 list:setLeftRight(false,false,LIST_L,LIST_L+LIST_W);list:setTopBottom(false,false,LIST_T,LIST_T+ROWS*(ROW+GAP))
 if list.setSpacing then list:setSpacing(GAP) end
 if list.hintText and list.hintText.setAlpha then list.hintText:setAlpha(0) end      -- the description has its own place on the right
 m:addElement(list)
 m.cmTitle=words(m,-40,-196,440,46,CoD.fonts.Big,LUI.Alignment.Center or LUI.Alignment.Left,WHITE)
 -- The map's picture: the slot's material, whose opaque part (7..251 of 256 across, 4..252 down) lies on 398 x 290.
 local slot=CM.slot()
 if slot and LUI.UIImage then pcall(function() m.cmArt=picture(m,-29.4,-142.7,417.6,299.4,slot);m.cmSlot=slot end) end
 m.cmLoc=words(m,0,152,360,2,CoD.fonts.Default,LUI.Alignment.Center or LUI.Alignment.Left,WHITE);m.cmLoc:setAlpha(0)   -- kept for its text; the description's place shows it for a map without a description
 -- M63: the description on several lines under the picture, as the official screen's three. m.cmDesc keeps the whole text and is
 -- what is drawn (one line) only if the lines cannot be laid out.
 m.cmDesc=words(m,DESC_L,DESC_T,DESC_W,26,CoD.fonts.Default,LUI.Alignment.Center or LUI.Alignment.Left,WHITE)
 m.cmLines={}
 pcall(function()
  for i=1,DESC_MAX do m.cmLines[i]=words(m,DESC_L,DESC_T+(i-1)*26,DESC_W,26,CoD.fonts.Default,LUI.Alignment.Center or LUI.Alignment.Left,WHITE) end
  m.cmDesc:setAlpha(0)
 end)
 -- the status line (a pick that cannot start, a package loading) under the list, clear of the description
 m.cmStatus=words(m,-405,236,390,22,CoD.fonts.Default,LUI.Alignment.Left,{1,0.85,0.5})
 m.cmOpen=true;m.cmRows=0;m.cmWant=nil;m.cmShown=nil
 m:registerEventHandler("button_prompt_back",function(self,event)
  if not mine(self,controller,event) then return true end
  self.cmOpen=false;CoD.Menu.goBack(self,controller);return true
 end)
 return m,list
end
-- A row: its action, and what the right side shows while it has the focus. zone: the map whose picture goes with it.
local function row(m,list,controller,label,title,loc,desc,action,zone)
 local b=list:addButton(label)
 m.cmRows=(m.cmRows or 0)+1
 pcall(dressRow,b)
 local watch=LUI.UIElement.new();b:addElement(watch)
 watch:registerEventHandler("gain_focus",function()
  m.cmTitle:setText(title);m.cmLoc:setText(loc);describe(m,desc~="" and desc or loc)
  m.cmWant=zone or "";pcall(focusRow,m,b)
 end)
 b:registerEventHandler("button_action",function(self,event) if mine(m,controller,event) and not m.cmStarted then action() end;return true end)
 return b
end
local function caps(e) return e.caps~="" and e.caps or string.upper(e.title) end
-- The picture follows the focus a tick later, not inside the event: moving down the list does not read a file per row passed.
local function showPicture(m)
 if m.cmWant~=nil and m.cmWant~=m.cmShown then m.cmShown=m.cmWant;CM.picture(m.cmWant) end
end
LUI.createMenu.UnboundCustomMaps=function(controller)
 pcall(CM.refresh)
 local m,list=screen("UnboundCustomMaps",controller,HEADING)
 CM.listMenu=m;CM.modeMenu=nil
 local maps,page,turn=CM.of(CoD.isZombie and "zm" or "mp"),0,nil
 -- eleven rows: every map when they fit, else nine to a page between the two rows that turn it
 local per=#maps<=ROWS and ROWS or ROWS-2
 local function draw()
  list:removeAllChildren();m.cmRows=0;m.cmFocus=nil
  local first=page*per
  if page>0 then row(m,list,controller,"PREVIOUS MAPS","","","",function() turn=page-1 end) end
  for i=first+1,math.min(first+per,#maps) do
   local e=maps[i]
   row(m,list,controller,caps(e),caps(e),e.loc,e.desc,function() CM.choose(m,controller,e) end,e.zone)
  end
  if first+per<#maps then row(m,list,controller,"NEXT MAPS","","","",function() turn=page+1 end) end
  -- M61: from the lobby of a custom map this list is the change-map screen, and the game's own maps are one row away
  if CM.ownerLobby and m.cmRows<ROWS then
   row(m,list,controller,"OTHER MAPS","","","Choose one of the game's own maps.",function() CM.toStock(m,controller) end)
  end
  list:processEvent({name="gain_focus",controller=controller})
 end
 draw()
 if #maps==0 then m.cmStatus:setText(text("UB_CUSTOM_MAPS_EMPTY","No custom maps are installed.")) end
 -- A page is turned on the next tick, not inside the press that asked for it: the row pressed is one of those removed.
 -- An error in a timer handler is fatal on the Wii U, so nothing in the tick can raise one.
 m:registerEventHandler("ub_cm_tick",function()
  if turn then page=turn;turn=nil;pcall(draw) end
  if CM.wait then pcall(CM.waiting,m) end
  pcall(showPicture,m)
  return true
 end)
 m:addElement(LUI.UITimer.new(100,"ub_cm_tick",false,m))
 return m
end
LUI.createMenu.UnboundCustomMapModes=function(controller)
 local e=CM.pick
 local m,list=screen("UnboundCustomMapModes",controller,e and caps(e) or HEADING)
 CM.modeMenu=m
 if e then
  for _,mode in ipairs(e.modes) do
   row(m,list,controller,string.upper(mode.label),caps(e),e.loc,e.desc~="" and e.desc or mode.label,function() CM.start(m,controller,e,mode) end,e.zone)
  end
  list:processEvent({name="gain_focus",controller=controller})
  m:registerEventHandler("ub_cm_tick",function() pcall(showPicture,m);return true end)
  m:addElement(LUI.UITimer.new(100,"ub_cm_tick",false,m))
 end
 return m
end
-- M61: the lobby of a custom map, "OTHER MAPS": the stock selection is put back (the stock screens read the map's table
-- row) and the game's own map selection is opened from the lobby.
-- M64: it goes back to the globe. M61 ran the stock change-map routine, which opens the stock start-location screen of
-- the map selected before; in the game that did not bring the globe back (the user, after the run of M63: 'clicking
-- "other maps" to return to the globe does not work'). Now the globe's own screen is opened from the lobby and the lobby
-- closed (what the stock routine does with its start-location screen), and the globe is brought down from where a lobby
-- keeps it by the stock move that Back on the start-location screen uses (GameGlobeZombie.MoveDownShow: its last frame
-- gives the globe's screen its input and turns the globe to the selected map). That move's flat map ends by sending
-- "its" screen back to the globe's; the globe's screen is already open here, so the flat map gets a stand-in to send back.
function CM.toStock(menu,controller)
 local lobby,Z,F=CM.owner,CoD.GameGlobeZombie,CoD.GameMapZombie
 if not (CM.ownerLobby and lobby and lobby.openMenu and LUI.createMenu.SelectMapZM and Z and Z.MoveDownShow) then return false end
 closeScreens(controller)
 CM.restorePre();CM.restoreStock();CM.corner=nil
 mark("other_maps",dvar("ui_mapname"))
 local ok,err=pcall(function()
  pcall(function() Engine.PartyHostSetUIState(CoD.PARTYHOST_STATE_SELECTING_GAMETYPE) end)     -- as the stock change-map routine
  local globe=lobby:openMenu("SelectMapZM",controller)
  CM.toGlobe=0                -- watched from here on (CM.watch): the screen must get its input
  lobby:close()
  if F and F.gameMap then
   local stand={}
   stand.goBack=function() if F.gameMap.currentMenu==stand then F.gameMap.currentMenu=globe end end
   F.gameMap.currentMenu=stand
  end
  Z.MoveDownShow(controller)
 end)
 if not ok then Engine.SetDvar("ub_ui_lobby_error","custom map: other maps: "..tostring(err));ask("log") end
 return ok
end
-- The globe's screen takes no input until the globe has arrived. If it has not after three seconds the globe is flown in
-- directly, and after six the screen is given its input: the repair the UNC front screen has for the same screen
-- (inputTick). t: half seconds since OTHER MAPS.
function CM.globeRepair(m,t)
 local z=CoD.GameGlobeZombie;local g=z.gameGlobe
 if t==6 and not g.isGoToFirstMap then
  mark("other_maps_flight",t)
  g:setAlpha(1);z.isMoveToCenterDirect=true;z.MoveToCenter(m:getOwner())
 else
  mark("other_maps_input",t)
  pcall(function() CoD.SelectMapZombie.GoToFirstMap_MapInfo(m,m.currentMapIndex) end)
  g.isGoToFirstMap=nil;m.m_inputDisabled=false;CM.toGlobe=nil
 end
 ask("log")
end
-- The lobby's map panel reads the map's name and picture from the game's table by itself. For a map without a row it
-- gets the descriptor's name, the mode's label and the one custom-map picture (no picture when the layer has none).
local function paint(self,map,gametype)
 if type(map)~="string" or map=="" or CM.stock(map) then return end
 if CoD.isZombie then
  local ok,state=pcall(Engine.PartyGetHostUIState)
  if ok and state~=nil and (state==CoD.PARTYHOST_STATE_SELECTING_GAMETYPE or state==CoD.PARTYHOST_STATE_SELECTING_MAP) then return end
 end
 local e=CM.find(map)
 if not e and CM.missed~=map then pcall(CM.refresh);CM.missed=map;e=CM.find(map) end
 if self.mapNameText then self.mapNameText:setText(e and (e.caps~="" and e.caps or string.upper(e.title)) or string.upper(map)) end
 if e and e.kind=="zm" and self.gameTypeText then
  local start,label=dvar("ui_zm_mapstartlocation"),nil
  for _,mode in ipairs(e.modes) do if mode.gametype==gametype and mode.start==start then label=mode.label;break end end
  if not label then for _,mode in ipairs(e.modes) do if mode.gametype==gametype then label=mode.label;break end end end
  if label then self.gameTypeText:setText(label) end
 end
 if self.mapImage then
  -- M61: the map's own picture when it has one (F133's slot), and set at once: the stock update, which ran just before
  -- this, has started a change to a picture this map does not have, and a change over a tenth of a second showed it
  -- (a flash of the game's checkerboard at every update of the lobby).
  local art=CM.picture(map)
  self.mapImage:registerAnimationState("change_map",art and {material=RegisterMaterial(art),alpha=1} or {alpha=0})
  self.mapImage:animateToState("change_map",0)
 end
end
-- M48: a lobby the game built before this script ran. It does that after a match: the lobby is rebuilt first, the
-- script is run after, so the lobby's map panel was bound to the stock update and shows nothing for a map without a
-- table row, and nothing is behind the lobby. From the half-second watchdog, once per lobby: the panel is bound to the
-- update that knows custom maps and painted, and the background is set. A lobby this script saw being built gets the
-- same, to no effect.
function CM.dress(top)
 if not top or top==CM.dressed or not CoD.isZombie then return end
 local name=top.menuName
 if type(name)~="string" or not string.find(name,"GameLobby",1,true) then return end
 CM.dressed=top
 local map=dvar("ui_mapname")
 if CM.stock(map) then return end
 pcall(function()
  local panel=top.buttonPane and top.buttonPane.body and top.buttonPane.body.mapInfoImage
  if panel then
   if CoD.MapInfoImage and CoD.MapInfoImage.ZombieUpdate then panel.update=CoD.MapInfoImage.ZombieUpdate end
   paint(panel,map,dvar("ui_gametype"))
  end
 end)
 pcall(lobbyGlobe)
 Engine.SetDvar("ub_ui_repair","cm_dress_"..map)
end
-- The stock screens are changed at class level, before an instance exists, so nothing of the stock screen shows first.
-- The classes are not always loaded when this file runs and the menus load again around a match, so this is called
-- from the half-second watchdog and does each part once per loaded class.
function CM.install()
 -- Zombies: selecting the Custom Maps pin opens the list over the globe, where stock would open its start locations.
 local s=CoD.SelectMapZombie
 if s and s.GamepadButton and not s.ubCustomMaps then
  s.ubCustomMaps=true
  local stock=s.GamepadButton
  s.GamepadButton=function(m,event)
   if event and event.down==true and event.button=="primary" and not m.m_inputDisabled and m.m_ownerController==event.controller then
    local globe=CoD.GameGlobeZombie and CoD.GameGlobeZombie.gameGlobe
    local info=m.mapInfos and m.mapInfos[m.currentMapIndex]
    if info and info.loadName=="zm_custom" and not (globe and globe.isGoToFirstMap==true) and #(s.MapRotationInput or {})==0 then
     CM.owner=m;CM.ownerLobby=false
     m:openPopup("UnboundCustomMaps",event.controller);return true
    end
   end
   return stock(m,event)
  end
 end
 -- ... and the globe asks the RPL to read the descriptors again before it lists its pins, and is never built around a
 -- custom map: the stock selection is put back first.
 if LUI.createMenu.SelectMapZM and not CM.globeHooked then
  CM.globeHooked=true
  local create=LUI.createMenu.SelectMapZM
  LUI.createMenu.SelectMapZM=function(...) CM.corner=nil;pcall(CM.refresh);pcall(CM.restoreStock);return create(...) end
 end
 -- M47: every Zombies private lobby (System Link, local, online) puts the globe away each time it builds its buttons:
 -- CoD.PrivateGameLobby.PopulateButtons_Project_Zombie calls GameGlobeZombie.MoveToUpDirectly, which calls
 -- MoveToExpectedMap, which turns the globe to the map's latitude and longitude from its table row. For a map without
 -- a row that is nil * number, raised out of the lobby's construction (seen in Cemu 2026-11-22: "step s5_local: ...
 -- operator * is not supported for nil * number"). On such a map both do what stock does, without the turn.
 local G=CoD.GameGlobeZombie
 if G and G.MoveToUpDirectly and G.MoveToExpectedMap and not G.ubCustomMaps then
  G.ubCustomMaps=true
  local up,expected=G.MoveToUpDirectly,G.MoveToExpectedMap
  G.MoveToExpectedMap=function(...)
   if not CoD.isZombie or CM.stock(dvar("ui_mapname")) then return expected(...) end
   pcall(globeAway)
  end
  G.MoveToUpDirectly=function(...)
   if not CoD.isZombie or CM.stock(dvar("ui_mapname")) then CM.corner=nil;return up(...) end
   pcall(lobbyGlobe)   -- the globe where stock puts it, the game's backdrop behind the lobby
   -- stock: the globe comes back at once when the lobby is left in local play or System Link
   local direct=false
   pcall(function() direct=Engine.GameModeIsMode(CoD.GAMEMODE_LOCAL_SPLITSCREEN)==true or UIExpression.SessionMode_IsSystemlinkGame()==1 end)
   G.isMoveToCenterDirect=direct
  end
 end
 -- M61: the flat map behind the globe's screens and the lobby. The stock function names the picture menu_<map>_map
 -- (or its blurred twin) and shows it when the game says it is ready; for a map without one that is a material that
 -- is not loaded. On such a map the game's backdrop is shown instead (flatMap). Every stock caller comes through here:
 -- the lobby's build and its game-type update, the start-location screen, the globe's way up.
 local GM=CoD.GameMapZombie
 if GM and GM.SwitchToMapDirect and not GM.ubCustomMaps then
  GM.ubCustomMaps=true
  local stock=GM.SwitchToMapDirect
  GM.SwitchToMapDirect=function(scale,blur,time,...)
   if not CoD.isZombie or CM.stock(dvar("ui_mapname")) then return stock(scale,blur,time,...) end
   pcall(flatMap,scale,blur,time)
  end
 end
 -- M50: a custom map's package is a map, not a mod. The MODS screen lists every folder under mods/ that
 -- CoD.ModsMenu.Enumerate names and whose modload.txt it can read; a folder the RPL's map table lists (an installed,
 -- well-formed map, so one the Custom Maps list or its own pin offers) is left out of that answer. A package that is
 -- not listed as a map stays in MODS: an old loader mod without map.* keys, and a map whose descriptor or files were
 -- refused, which would otherwise be offered nowhere. Folder names are compared without regard to case.
 local mods=CoD.ModsMenu
 if mods and mods.Enumerate and not mods.ubCustomMaps then
  mods.ubCustomMaps=true
  local enumerate=mods.Enumerate
  mods.Enumerate=function(...)
   local all=enumerate(...)
   if type(all)~="table" then return all end
   pcall(CM.refresh)
   local maps,out,hidden={},{},0
   for _,e in ipairs(CM.list) do maps[string.lower(e.folder)]=true end
   for _,id in ipairs(all) do
    if type(id)=="string" and maps[string.lower(id)] then hidden=hidden+1 else out[#out+1]=id end
   end
   CM.modsHidden=hidden
   return out
  end
 end
 -- The Zombies lobby's change-map button opens the stock start-location screen, which has no locations for a map
 -- without rows and raises an error. On a custom map it opens the Custom Maps list instead.
 local p=CoD.PrivateGameLobby
 if p and p.OpenChangeStartLoc and not p.ubCustomMaps then
  p.ubCustomMaps=true
  local stock=p.OpenChangeStartLoc
  CM.stockChangeMap=stock        -- the stock routine, kept (M61 ran it from "OTHER MAPS"; M64 goes to the globe itself, CM.toStock)
  p.OpenChangeStartLoc=function(menu,event)
   if CoD.isZombie and not CM.stock(dvar("ui_mapname")) then
    CM.owner=menu;CM.ownerLobby=true
    menu:openPopup("UnboundCustomMaps",event and event.controller);return
   end
   return stock(menu,event)
  end
 end
 local I=CoD.MapInfoImage
 if I and I.ZombieUpdate and I.Update and not I.ubCustomMaps then
  I.ubCustomMaps=true
  for _,key in ipairs({"ZombieUpdate","Update"}) do
   local stock=I[key]
   I[key]=function(self,map,gametype)
    if type(map)~="string" or map=="" or CM.stock(map) then return stock(self,map,gametype) end
    -- The stock code runs first for what else it keeps (the DLC warning, the modified-game mark); an error in it for
    -- a map without a row stops there and not the menu.
    -- M44: while the lobby is being opened, the panel's own update is marked too (it runs inside the lobby's construction).
    local step=CM.entering and CM.step or nil
    if step then mark(step.."_panel_stock",map) end
    local ok,err=pcall(stock,self,map,gametype)
    if step then mark(step.."_panel_paint",map);if not ok then Engine.SetDvar("ub_ui_lobby_error","panel stock: "..tostring(err)) end end
    pcall(paint,self,map,gametype)
    if step then mark(step.."_panel_done",map);CM.step=step end
   end
  end
 end
 -- Multiplayer: a third folder after Standard and DLC, there while a custom Multiplayer map is installed.
 local c=CoD.ChangeMap
 if c and c.CreateCategoryItemInfo and c.AddMapButtons and c.MapSelected and not c.ubCustomMaps then
  c.ubCustomMaps=true
  local items,add,selected=c.CreateCategoryItemInfo,c.AddMapButtons,c.MapSelected
  c.CreateCategoryItemInfo=function(...)
   local list=items(...)
   local ok=pcall(CM.refresh)
   CM.mp=ok and CM.of("mp") or {};CM.mpPage=0
   if type(list)=="table" and #CM.mp>0 then
    list[#list+1]={name=text("MPUI_MAP_CATEGORY_CUSTOM_CAPS","CUSTOM MAPS"),locked=false,mapPackTypeIndex=CM.CATEGORY,
                   description=text("MPUI_MAP_CATEGORY_CUSTOM_DESC","Maps added by map packages installed on this console."),iconMaterial=RegisterMaterial("playlist_map")}
   end
   return list
  end
  c.AddMapButtons=function(menu,controller,category)
   if category~=CM.CATEGORY then return add(menu,controller,category) end
   menu.mapButtons={}
   local art=CM.art()
   local function button(info)
    local b=CoD.PlaylistButton.new({leftAnchor=true,rightAnchor=true,left=0,right=0,topAnchor=true,bottomAnchor=false,top=0,bottom=CoD.CoD9Button.Height},
                                   "map_button_action","map_button_gain_focus","map_button_lose_focus",info,#menu.mapButtons+1)
    b:setLabel(info.name);menu.mapButtonList:addElement(b);table.insert(menu.mapButtons,b)
   end
   local first=CM.mpPage*CM.PAGE
   if CM.mpPage>0 then button({name="Previous maps",description="",size="",ubPage=CM.mpPage-1}) end
   for i=first+1,math.min(first+CM.PAGE,#CM.mp) do
    local e=CM.mp[i]
    button({name=e.title,loadName=e.zone,size="",description=e.desc~="" and e.desc or e.loc,iconMaterial=art and RegisterMaterial(art) or nil,ubCustom=e})
   end
   if first+CM.PAGE<#CM.mp then button({name="Next maps",description="",size="",ubPage=CM.mpPage+1}) end
   if #menu.mapButtons>0 and CoD.useController and not menu.mapButtonList:restoreState() then menu.mapButtons[1]:processEvent({name="gain_focus"}) end
   menu:registerEventHandler("button_prompt_back",c.MapBack)
  end
  c.MapSelected=function(menu,event)
   local info=event and event.itemInfo
   if not info or (not info.ubCustom and info.ubPage==nil) then return selected(menu,event) end
   Engine.PlaySound("cac_slide_equip_item")
   if info.ubPage~=nil then
    CM.mpPage=info.ubPage;menu.mapButtonList:removeAllChildren();c.AddMapButtons(menu,event.controller,CM.CATEGORY)
   else
    local ok,r=pcall(CM.pickMP,menu,event.controller,info.ubCustom)
    if not ok then Engine.SetDvar("ub_ui_lobby_error","custom map: "..tostring(r)) end
   end
  end
 end
end
pcall(CM.install)
end
-- M42 custom maps: end

-- native recovery occurs after a hosted UNC match ends, including when the new
-- frontend root has no menu. Keep normal root input and modal ownership intact.
do
local function read(c,name) return UIExpression.DvarString(c,name) or "" end
local function topMenu(root)
 local child=root:getFirstChild()
 local last
 while child do
  if child.menuName then last=child end
  child=child:getNextSibling()
 end
 return last
end
local function focusedList(menu,c)
 local pane=menu.buttonPane
 local list=pane and pane.body and pane.body.buttonList
 if not list then return false end
 local first=list:getFirstChild()
 if not first then return false end
 local row=first
 while row do
  if row.isInFocus and row:isInFocus() then return true end
  row=row:getNextSibling()
 end
 list:processEvent({name="gain_focus",controller=c})
 return false
end
-- Stock drops every press from a pad not marked as used, or not the menu's owner, and a console
-- disconnect after a failed join can leave either. Stock marks the pressing pad on each main menu
-- press; UNC menus do the same. Lobbies keep stock rules for splitscreen guests.
CoD.UnboundPad=function(c)
 if UIExpression.IsControllerBeingUsed(c)~=1 then Engine.ExecNow(c,"setclientbeingusedandprimary");Engine.SetDvar("ub_ui_repair","pad_"..c) end
end
-- The stock main menu gets the same repair: leaving a Zombies matchmaking match left it ignoring every press.
local stockPad=CoD.Menu.GamepadButton
CoD.Menu.GamepadButton=function(self,e)
 local c,o=e.controller,self.m_ownerController
 if c and not self.buttonPane and not self.m_inputDisabled and (self.menuName=="MainMenu" or string.find(self.menuName or "","^Unbound")) then
  if o and o~=c and UIExpression.IsControllerBeingUsed(o)~=1 then self:setOwner(c);o=c end
  if not o or o==c then CoD.UnboundPad(c) end
 end
 return stockPad(self,e)
end
CoD.Menu:registerEventHandler("gamepad_button",CoD.Menu.GamepadButton)
local function uiTop(e)
 local c,last=e:getFirstChild()
 while c do
  if c.menuName then last=c elseif c.name=="Main" then last=uiTop(c) or last end
  c=c:getNextSibling()
 end
 return last
end
-- Stock BeginSwitchingGameMode disables the main menu's input for its fade, then the UI reloads: leave that alone.
if CoD.MainMenu and CoD.MainMenu.BeginSwitchingGameMode then
 local begin=CoD.MainMenu.BeginSwitchingGameMode
 CoD.MainMenu.BeginSwitchingGameMode=function(m,...)if m then m.ubSwitching=true end;return begin(m,...)end
end
-- The top menu's input state for the support log, written when it changes.
local lastTop
local function traceTop(m)
 local own=m.m_ownerController;local occ=m.occludedBy
 local t=tostring(m.menuName).." in="..(m.m_inputDisabled and "0" or "1").." occ="..(occ and tostring(occ.menuName or "?")..(occ:getParent() and "" or "(gone)") or "-")
  .." own="..tostring(own).." used="..(own and tostring(UIExpression.IsControllerBeingUsed(own)) or "-")
 if t~=lastTop then lastTop=t;Engine.SetDvar("ub_ui_top",t) end
end
-- A matchmaking lobby still in the tree under another menu, and not covered by a live popup (Create-a-Class, mute
-- and the rest open as popups over it), failed to close on the way out: its map vote and lobby text kept drawing
-- over the menus that followed. Close it.
local function sweepLobbies(e,top)
 local c=e:getFirstChild()
 while c do
  local n=c:getNextSibling()
  if c~=top and c.menuName and c.ubMatchmaking and not (c.occludedBy and c.occludedBy:getParent()) then
   Engine.SetDvar("ub_ui_repair","stale_"..tostring(c.menuName));pcall(function()c:close()end)
  elseif c.name=="Main" then sweepLobbies(c,top) end
  c=n
 end
end
-- F86: Join on a UNC friend in the friends list hands their lobby ID over (ub_friend_join_id; the RPL counts requests in
-- ub_friend_join). UNC Online joins it like a quick join. The main menu opens UNC Online first; the Protarium main lobby
-- goes back to the main menu the stock way; another online lobby is left first. A request nothing takes in 40 s lapses.
-- M37: a request is taken once (ub_friend_join_seen), so one made before the menus loaded is still taken: a friend in the
-- other mode is joined by the stock relaunch, which repeats the join in the new mode. Not every top element is a menu
-- with getOwner (the relaunch's first one isn't): read the owner field.
local function friendJoin(m)
 local n=UIExpression.DvarString(0,"ub_friend_join")
 if n~=UIExpression.DvarString(0,"ub_friend_join_seen") then
  Engine.SetDvar("ub_friend_join_seen",n);CoD.UnboundFriendJoin=UIExpression.DvarString(0,"ub_friend_join_id");CoD.UnboundFriendTicks=0
 end
 local id=CoD.UnboundFriendJoin
 if not id then return end
 CoD.UnboundFriendTicks=CoD.UnboundFriendTicks+1
 if id=="" or CoD.UnboundFriendTicks>80 then CoD.UnboundFriendJoin=nil;return end
 if m.m_inputDisabled or m.occludedBy then return end
 local c,name=m.m_ownerController or 0,m.menuName
 if name=="UnboundOnline" then CoD.UnboundFriendJoin=nil;CoD.UnboundJoinById(m,c,id)
 elseif name=="MainMenu" then Engine.SetDvar("ub_unc_return_pending","1")
 elseif name=="MainLobby" then CoD.MainLobby.GoBack(m,{controller=c})
 elseif string.find(name,"Lobby",1,true) and not string.find(name,"^Unbound") and not m.ubMatchmaking then
  Engine.Exec(c,"leaveAllParties");Engine.PartyHostClearUIState();Engine.SessionModeResetModes()
  local f=m:openMenu("UnboundOnline",c);if f then m:close() end
 end
end
-- M40: an error (the EXE_... popup; its text is the dvar ui_errorMessage) while UNC Online was the player's place ends at
-- UNC Online, wherever the game put them: the stock main menu, a stock lobby, or the Zombies map globe.
--   ub_unc_home          1 from UNC Online opening until Back leaves it for the main menu
--   ub_unc_error_seen    the error text already taken, so one error is taken once (dvars outlive the menus reloading)
--   ub_unc_error_return  1 while a return is owed
-- Nothing happens while a popup is over the top menu, in a match, or on a UNC menu (already there). The stock main menu
-- uses its own return check (ub_unc_return_pending). A stock lobby or the globe is left the way a friend join leaves
-- one. A direct session still closing is given 8 s, then ended. The Zombies globe screens can be left with their input
-- off after an error: they are taken after 3 s all the same. Returns true when it replaced the top menu.
-- M69: the same return without an error text. When a party client loses its host the game's party code
-- (PartyClient_DisconnectFromHost) closes the lobby, shows a popup of its own and opens "MainLobby", the game's online
-- home; ui_errorMessage stays empty, so nothing above saw it (the owner, 2026-12-06: "when lost connection to host on
-- matchmaking it sends me to a protarium or original online home screen - it should send me to the unc home screen").
-- The RPL says when a UNC session joined from UNC Online has ended and the return is owed (ub_unc_return_pending). With
-- that and one of the game's own lobbies on top, the return is armed as an error's is and runs the same way. Not while
-- this console hosts (the host's lobby has its own watchers), never a UNC lobby or a matchmaking lobby, and not
-- while a friend join is leaving the lobby itself (M37).
-- A "1" left standing while the player is at UNC Online is cleared after 3 s there (6 ticks of it on top, taking input,
-- no session, no Find Game waiting for a mod to unload), so it cannot act on a lobby the game opens later for a reason
-- of its own. The match report is not touched: it is in UNC's profile and UNC Online opens a pending one (M54).
local homeTicks=0
local function sessionReturn(m,c,name)
 local d=UIExpression.DvarString
 if d(c,"ub_unc_return_pending")~="1" then homeTicks=0;return false end
 if name=="UnboundOnline" then
  if m.occludedBy or m.m_inputDisabled or d(c,"ub_dc_active")=="1" or d(c,"ub_mm_resume")=="1" then homeTicks=0;return false end
  homeTicks=homeTicks+1
  if homeTicks>=6 then homeTicks=0;Engine.SetDvar("ub_unc_return_pending","0");Engine.SetDvar("ub_ui_return","home") end
  return false
 end
 homeTicks=0
 if CoD.UnboundFriendJoin then return false end      -- a friend join in progress leaves the lobby itself (M37)
 if d(c,"ub_unc_host")=="1" or not string.find(name,"Lobby",1,true) or string.find(name,"^Unbound") then return false end
 if m.ubMatchmaking or m.ubUNCHost or m.ubUNCClient then return false end
 Engine.SetDvar("ub_unc_error_return","1");Engine.SetDvar("ub_ui_return","session "..name);CoD.UnboundErrorTicks=nil
 return true
end
local function errorReturn(m)
 local c=m.m_ownerController or 0
 local msg=UIExpression.DvarString(c,"ui_errorMessage")
 local seen=UIExpression.DvarString(c,"ub_unc_error_seen")
 local armed=UIExpression.DvarString(c,"ub_unc_error_return")=="1"
 if msg=="" then
  if seen~="" then Engine.SetDvar("ub_unc_error_seen","") end
 elseif msg~=seen and UIExpression.DvarString(c,"ub_unc_home")=="1" then
  Engine.SetDvar("ub_unc_error_seen",msg);Engine.SetDvar("ub_unc_error_return","1");armed=true;CoD.UnboundErrorTicks=nil
 end
 local name=tostring(m.menuName)
 if not armed and sessionReturn(m,c,name) then armed=true end      -- M69
 if not armed then return false end
 if string.find(name,"^Unbound") then
  if not m.occludedBy then Engine.SetDvar("ub_unc_error_return","0");CoD.UnboundErrorTicks=nil end
  return false
 end
 local globe=name=="SelectMapZM" or name=="SelectStartLocZM"
 local lobby=string.find(name,"Lobby",1,true) and not m.ubMatchmaking and not m.ubUNCHost and not m.ubUNCClient
 if m.occludedBy or not (name=="MainMenu" or globe or lobby) then return false end
 local ticks=(CoD.UnboundErrorTicks or 0)+1
 CoD.UnboundErrorTicks=ticks
 if m.m_inputDisabled and not (globe and ticks>=6) then return false end
 if UIExpression.DvarString(c,"ub_dc_active")=="1" then
  if ticks==16 then Engine.Exec(c,"dc_cancel") end
  if ticks<20 then return false end
 end
 Engine.SetDvar("ub_unc_error_return","0");CoD.UnboundErrorTicks=nil
 Engine.SetDvar("ub_ui_repair","error_return_"..name)
 if name=="MainMenu" then Engine.SetDvar("ub_unc_return_pending","1");return false end
 Engine.SetDvar("ub_unc_host","0");Engine.SetDvar("ub_unc_return_pending","0")
 Engine.Exec(c,"leaveAllParties");Engine.PartyHostClearUIState();Engine.SessionModeResetModes()
 local g=CoD.isZombie and CoD.GameGlobeZombie and CoD.GameGlobeZombie.gameGlobe
 if g and type(g.setAlpha)=="function" then g:setAlpha(1) end
 local front=m:openMenu("UnboundOnline",c)
 if front then m:close() end
 return front and true or false
end
-- M51: ub_unc_host is the menu's word to the RPL that this console hosts a UNC lobby, and the RPL's host paths follow
-- it (a hosted Zombies game's PC weapon order among them). Only the menu writes it, and the clears that act when a
-- stock menu is built ask the local uncHosting, which is false again in every new menu VM. A host whose lobby was
-- lost on the way back from a match (the game took the party's ownership away) stood on the stock main menu with the
-- dvar still "1", and a System Link game started from there ran as a UNC host. So, on each tick: the stock main menu
-- on top, taking input, nothing over it, not switching mode; this VM not starting a host; the dvar "1"; no owned UNC
-- party (ub_unc_owned_party, which the RPL keeps current); no direct session; no post-match return on offer
-- (ub_unc_pg_token). When all of that has held for 6 ticks in a row (3 s) the dvar goes back to "0". The wait covers
-- the frames in which the RPL has not yet said that the party is owned.
local staleHostTicks=0
local function staleHost(m)
 if m.menuName~="MainMenu" or m.occludedBy or m.m_inputDisabled or m.ubSwitching or uncHosting then staleHostTicks=0;return end
 local c,d=m.m_ownerController or 0,UIExpression.DvarString
 local token=d(c,"ub_unc_pg_token")
 if d(c,"ub_unc_host")~="1" or d(c,"ub_unc_owned_party")=="1" or d(c,"ub_dc_active")=="1" or (token~="" and token~="0") then staleHostTicks=0;return end
 staleHostTicks=staleHostTicks+1
 if staleHostTicks<6 then return end
 staleHostTicks=0
 Engine.SetDvar("ub_unc_host","0");Engine.SetDvar("ub_ui_repair","stale_host")
end
local function inputTick(self)
 local m=uiTop(self)
 if not m then return true end
 sweepLobbies(self,m)
 traceTop(m)
 pcall(staleHost,m) -- M51
 -- A Lua error in a timer handler is fatal on the Wii U (EXE_UI_ERROR): this one must never take the game down.
 pcall(friendJoin,m)
 do local ok,replaced=pcall(errorReturn,m);if ok and replaced then return true end end
 do local cm=CoD.UnboundCustomMaps;if cm then pcall(cm.install);pcall(cm.watch,m) end end -- M41/M42: the stock map and lobby screens, once their classes are loaded; a custom map's setting put back when it is left
 local b=CoD.UnboundZMBack
 if b then
  if m.menuName=="SelectStartLocZM" then
   CoD.UnboundZMBack=b+1
   if b==8 then
    CoD.UnboundZMBack=nil;Engine.SetDvar("ub_ui_repair","zm_back")
    CoD.GameGlobeZombie.gameGlobe:setAlpha(1);m:goBack(m:getOwner())
   end
   return true
  end
  CoD.UnboundZMBack=nil
 end
 local w=CoD.UnboundZMSelect
 if w and m.menuName=="SelectMapZM" then
  CoD.UnboundZMSelect=w+1
  local z=CoD.GameGlobeZombie;local g=z.gameGlobe
  if w==8 and not g.isGoToFirstMap then
   Engine.SetDvar("ub_ui_repair","zm_flight_"..tostring(UIExpression.SessionMode_IsSystemlinkGame()))
   g:setAlpha(1);z.isMoveToCenterDirect=true;z.MoveToCenter(m:getOwner())
  elseif w==8 or w==16 then
   Engine.SetDvar("ub_ui_repair","zm_map_"..w)
   CoD.SelectMapZombie.GoToFirstMap_MapInfo(m,m.currentMapIndex)
   g.isGoToFirstMap=nil;m.m_inputDisabled=false
  end
  return true
 end
 -- The stock main menu is watched too, more patiently (4 s), and is only ever re-enabled, never backed out of.
 local main=m.menuName=="MainMenu"
 if m.buttonPane or not (main or string.find(m.menuName,"^Unbound")) or (main and m.ubSwitching) then return true end
 local stale=m.occludedBy and not m.occludedBy:getParent()
 if stale or (m.m_inputDisabled and not m.occludedBy) then
  m.ubStuck=(m.ubStuck or 0)+1
  if stale or m.ubStuck>=(main and 8 or 3) then
   m.ubStuck=nil;Engine.SetDvar("ub_ui_repair",m.menuName)
   if stale or main or not m.occludedMenu then m:processEvent({name="occlusion_change",occluded=false,controller=m:getOwner()})
   else m:goBack(m:getOwner()) end
  end
 else m.ubStuck=nil end
 return true
end
local function install(root)
 if root.ubPostgameInstalled then return end
 root.ubPostgameInstalled=true
 local token,lastAttempt,attemptTicks,replaced
 local function tick(self)
  if CoD.UnboundPlayerActions then pcall(CoD.UnboundPlayerActions) end   -- M60: the stock player popup's kick, once its scripts are there
  if CoD.UnboundReadyRows then pcall(CoD.UnboundReadyRows) end
  if CoD.UnboundMatchUi then pcall(CoD.UnboundMatchUi) end        -- M54: the match's scoreboard and class menu, once their scripts are there
  local key=read(0,"ub_unc_pg_token")
  if key=="" or key=="0" then token=nil;replaced=nil;return true end
  if LUI.roots[self.name]~=self or read(0,"ub_unc_pg_root")~=self.name then return true end
  local c=tonumber(read(0,"ub_unc_pg_controller"))
  if not c or read(c,"ub_unc_host")~="1" or read(c,"ub_unc_pg_ack")==key then return true end
  if token~=key then token=key;lastAttempt=-4;attemptTicks=0;replaced=nil end
  local menu=topMenu(self)
  local owned=menu and (menu.ubUNCHost or menu.ubMatchmaking)
  if menu and (menu:getOwner()~=nil and menu:getOwner()~=c or menu.m_inputDisabled or menu.occludedBy or menu.occludedMenu) then return true end
  if menu and not owned and menu.menuName~="MainMenu" and menu.menuName~="UnboundOnline" and menu.menuName~="PrivateLocalGameLobby" then return true end
  if read(c,"ub_unc_pg_ready")~=key then Engine.SetDvar("ub_unc_pg_ready",key) end
  if read(c,"ub_unc_pg_wake")~=key then return true end
  if owned then
   if menu:getOwner()==c and menu:getParent()==self and focusedList(menu,c) then
    if replaced and replaced:getParent()==self then replaced:close() end
    replaced=nil;Engine.SetDvar("ub_unc_pg_ack",key)
   end
  else
   attemptTicks=attemptTicks+1
   if attemptTicks-lastAttempt>=4 then
    lastAttempt=attemptTicks;replaced=menu
    self:processEvent({name="addmenu",menu="UnboundUNCHostGameLobby",controller=c,immediate=true})
   end
  end
  return true
 end
 root:registerEventHandler("ub_unc_postgame_tick",tick)
 root:registerEventHandler("ub_unc_input_tick",inputTick)
 local function addTimer()
  root:addElement(LUI.UITimer.new(500,"ub_unc_postgame_tick",false,root))
  root:addElement(LUI.UITimer.new(500,"ub_unc_input_tick",false,root))
 end
 local closeAll=root.m_eventHandlers and root.m_eventHandlers.close_all
 if closeAll then root:registerEventHandler("close_all",function(self,event)
  local result=closeAll(self,event)
  token=nil;replaced=nil;addTimer()
  return result
 end) end
 addTimer()
end
if LUI.CoDRoot and LUI.CoDRoot.new and LUI.roots then
 local original=LUI.CoDRoot.new
 LUI.CoDRoot.new=function(...)
  local root=original(...);install(root);return root
 end
 for _,root in pairs(LUI.roots) do install(root) end
end
end
