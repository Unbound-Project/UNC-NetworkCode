-- UI2. The Zombies branch of MainLobby.OpenBarracks opens LeaderboardCarouselZM.
-- Retain the native screen stack, card catalogue, filters and leaderboard views.
local function openZombieBarracks(home,c)
 if not CoD.isZombie or home.m_inputDisabled then return true end
 local function report(err) Engine.SetDvar("ub_ui_lobby_error","ZM barracks: "..tostring(err)) end
 local function back(m)
  if not m.ubBoardClosed and not m.m_inputDisabled then m.ubBoardClosed=true;m:goBack(c) end
  return true
 end
 local function clone(t)
  local out={}
  for k,v in pairs(t) do out[k]=v end
  return out
 end
 -- A constructor registers references to the current callbacks. Its delayed
 -- events also need their own state, including after a zone reload. Restore
 -- all three stock tables and every data binding before returning to LUI.
 local function call(s,fn,...)
  local z,a,f=CoD.LeaderboardZombie,CoD.LeaderboardCarouselZombie,CoD.LBFilter
  local old={}
  for k,v in pairs(s.engine) do old[k]=Engine[k];Engine[k]=v end
  CoD.LeaderboardZombie,CoD.LeaderboardCarouselZombie,CoD.LBFilter=s.z,s.a,s.f
  local ok,result=pcall(fn,...)
  CoD.LeaderboardZombie,CoD.LeaderboardCarouselZombie,CoD.LBFilter=z,a,f
  for k in pairs(s.engine) do Engine[k]=old[k] end
  if not ok then error(result,0) end
  return result
 end
 local function bind(s,fn)
  return function(...) return call(s,fn,...) end
 end
 local function popup(s,parent,name)
  local m=call(s,parent.openPopup,parent,name,c)
  if not m then error(name.." unavailable") end
  m:registerEventHandler("button_prompt_back",back)
  return m
 end
 local maps={"Green Run","Nuketown","Great Leap Forward","Alcatraz Island","Resolution 1295","Excavation Site 64"}
 local stats={"Kills","Shots","Downs","Revives","Grenade kills","Headshots","Deaths","Gibs","Perks","Doors","Hits","Distance"}
 local fields={{1,3,4,6},{2,11,5,8},{7,9,10,12}}
 local saved={4,false,6,9,false,8,7}
 local rules="Only the primary player earns UNC stats. Use an earned profile, no PIN and no mods."
 local function numbers(key,count)
  local s=uncRead(key)
  if not string.match(s,"^%d[%d,]*%d$") or string.find(s,",,",1,true) then return end
  local t={}
  for n in string.gmatch(s,"%d+") do t[#t+1]=n end
  if #t==count then return t end
 end
 local function career(i)
  local source=uncRead("zm_source")
  local t=numbers("zm_career",11)
  if t and saved[i] and (source=="stock" or source=="earned") then
   return t[saved[i]],source=="stock" and "Stock" or "Career"
  end
 end
 local function last(i)
  local t=numbers("zm_row",13)
  if t and tonumber(t[1])<18 then return t[i+1] end
 end
 local function best(i,group)
  local value=nil
  for j=1,6 do
   if group==0 or group==j then
    local t=numbers("zm_best_"..j,12)
    if t and (not value or tonumber(t[i])>tonumber(value)) then value=t[i] end
   end
  end
  return value
 end
 local function nameOf(controller)
  local ok,name=pcall(Engine.GetGamertagForController,controller)
  if ok and name and name~="" then return name end
  return "You"
 end
 local function detail(parent,event)
  local b=event and event.button
  if not b or parent.m_inputDisabled or parent.ubBoardClosed then return true end
  local Z,F=CoD.LeaderboardZombie,CoD.LBFilter
  local g,i=b.lbGroupIndex,b.lbIndex
  local card=Z.Leaderboards[g] and Z.Leaderboards[g][i]
  if not card then return true end
  local global=g==Z.LEADERBOARD_GROUP_GLOBAL
  local group=g-1
  local keys=card[Z.LB_LIST_CORE]
  local key=keys and keys[1] or ""
  local mode=string.find(key,"_ZSTANDARD_",1,true) and 1 or string.find(key,"_ZCLASSIC_",1,true) and 2 or string.find(key,"_ZGRIEF_",1,true) and 3
  local players=tonumber(string.match(key,"_(%d+)PLAYER")) or 1
  local s={z=clone(Z),a=CoD.LeaderboardCarouselZombie,f=clone(F),engine={},choice=global and 1 or players,page=1}
  local z,f,e=s.z,s.f,s.engine
  z.CURR_LB_GROUP_INDEX=g;z.CURR_LB_INDEX=i
  z.CURR_FILTER_DURATION=z.FILTER_DURATION_ALLTIME;z.CURR_FILTER_PLAYLIST=z.FILTER_PLAYLIST_CORE
  z.CURR_FILTER_PLAYER=z.FILTER_PLAYER_NONE
  z.FILTER_PLAYER_TEXT={[z.FILTER_PLAYER_NONE]=Engine.Localize("MENU_LB_PFILTER_ALL")}
  z.FILTER_DURATION_TEXT={[z.FILTER_DURATION_ALLTIME]=Engine.Localize("MENU_LB_DFILTER_ALL_TIME")}
  -- Header indices and row positions follow LeaderboardZombie's native
  -- GetNumDataCols, ShowHeaders and LButtonData. No remote rank is known.
  e.GetLeaderboardHeaders=function() return {lbheaders=s.headers} end
  e.GetLeaderboardRow=function(_,n) if n==1 and s.row then return {lbrow=s.row} end end
  e.GetLeaderboardToolTipText=function() return rules end
  e.LoadLeaderboard=function(id) s.id=id end
  e.RequestLeaderboardData=function(controller)
   if controller~=c or s.id~=key then error("Unexpected board request") end
   s.requested=true
  end
  local function update(m)
   if m.ubBoardClosed or m.m_inputDisabled or not s.requested then return true end
   local ready=uncRead("zm_loaded")==s.filter
   local controller=tonumber(uncRead("zm_owner")) or c
   local row={[1]="-",[5]=nameOf(controller),xuid=UIExpression.GetXUID(controller)}
   local h={count=z.NUMFIXEDCOLS}
   local any=false
   local function col(title,n)
    local k=h.count-z.NUMFIXEDCOLS+6
    h.count=h.count+1;h[k]=title;row[k]=n or "-"
    if n then any=true end
   end
   if global then
    local n,title=career(i)
    if saved[i] then col(title or "Career",n) end
    col("Last game",last(i))
    col("Personal best",ready and best(i,s.choice-1))
   elseif mode then
    local t=ready and numbers("zm_best_"..group,12)
    for _,k in ipairs(fields[s.page]) do col(stats[k],t and t[k]) end
   end
   local stamp=table.concat({row[5],h[6] or "",row[6] or "",row[7] or "",row[8] or "",row[9] or "",tostring(ready),tostring(row.xuid)},"|")
   if s.stamp==stamp then return true end
   s.row=any and row or nil;s.headers=h
   z.CURR_XUID=row.xuid
   if m.headerRow then m:removeElement(m.headerRow);m.headerRow=nil end
   m.m_initialLoad=false
   call(s,Z.ResultAvailable,m,{totalresults=any and 1 or 0,pivot=1})
   s.stamp=stamp
   if not any then
    m.listBox:showMessage(not global and not mode and "Turned does not record stats." or
     not ready and "Reading saved records..." or Engine.Localize("MENU_LB_NO_RESULTS"))
   end
   return true
  end
  local function load(m,ev)
   s.stamp=nil;s.requested=false
   s.filter=tostring(global and 0 or mode and mode*10+s.choice or 0)
   if global or mode then Engine.SetDvar("ub_unc_zm_filter",s.filter) end
   local label=global and (maps[s.choice-1] or "All maps") or mode and
    (maps[group].."  /  "..s.choice..(s.choice==1 and " player" or " players").."  /  Personal bests") or "Turned"
   z.FILTER_PLAYER_TEXT={[z.FILTER_PLAYER_NONE]=label}
   call(s,Z.LoadNew,m,ev)
   return update(m)
  end
  -- Use the original filter popup and selector controls. Expose only
  -- combinations for which the saved data has an actual bucket.
  local function selectors(p,controller)
   local list=CoD.ButtonList.new()
   list:setLeftRight(true,false,10,440);list:setTopBottom(true,true,75,0);p:addElement(list)
   local function add(label,values,k)
    local item=list:addDvarLeftRightSelector(controller,label,nil,nil,125)
    p[k]=s[k]
    for j=1,#values do
     local v=(j+s[k]-2)%#values+1
     item:addChoice(controller,values[v],v,nil,function(o) p[k]=o.value end)
    end
    return item
   end
   local first
   if global then
    local values={"All maps"}
    for _,name in ipairs(maps) do values[#values+1]=name end
    first=add("Personal best",values,"choice")
   else
    first=add(Engine.Localize("MENU_LB_FILTER_PLAYERS"),{"1","2","3","4","5","6","7","8"},"choice")
    add("Stats",{"Combat","Weapons","Survival"},"page")
   end
   first:processEvent({name="gain_focus",controller=c})
  end
  f.CreateSelectors=selectors
  f.Back=back
  f.Apply=function(p)
   if p.ubBoardClosed or p.m_inputDisabled then return true end
   s.choice=p.choice;s.page=p.page or 1
   back(p)
   s.menu:processEvent({name="leaderboard_filterChanged",controller=c})
   return true
  end
  z.OpenFilter=function(m,ev)
   if global or mode then call(s,Z.OpenFilter,m,ev) end
   return true
  end
  z.FilterChanged=bind(s,Z.FilterChanged)
  z.LoadNew=load
  z.ResultAvailable=update
  z.ButtonCreator=function(controller,button)
   call(s,Z.ButtonCreator,controller,button)
   button.ubHeaders=s.headers
  end
  z.LButtonData=function(controller,index,button,...)
   -- ListBox reuses mutables when a new set of headers changes widths.
   if button.ubHeaders~=s.headers then
    button:removeAllChildren()
    z.ButtonCreator(controller,button)
   end
   local result=call(s,Z.LButtonData,controller,index,button,...)
   -- Some builds clear a populated data cell at the end of LButtonData.
   -- Keep the native cells and colours, and commit the actual row values.
   if s.row and index==1 then
    for j,cell in ipairs(button.dataCols) do cell:setText(s.row[5+j]) end
   end
   return result
  end
  z.ButtonClicked=function(m,ev)
   if ev and ev.mutables and ev.mutables.xuid and tostring(ev.mutables.xuid)~="0" then
    return Z.ButtonClicked(m,ev)
   end
   return z.OpenFilter(m,{controller=c})
  end
  local m=popup(s,parent,"LeaderboardZM");s.menu=m
  m:registerEventHandler("ub_read_records",update)
  m:processEvent({name="leaderboard_loadnew",controller=c,lbIndex=i,lbGroupIndex=g})
  m:addElement(LUI.UITimer.new(750,"ub_read_records",false,m))
  return true
 end
 local function launch()
  for _,name in ipairs({"LeaderboardZombie","LeaderboardCarouselZombie"}) do
   if not CoD[name] then pcall(require,"T6.Zombie."..name) end
   if not CoD[name] then pcall(require,"T6."..name) end
  end
  local Z,A=CoD.LeaderboardZombie,CoD.LeaderboardCarouselZombie
  if not Z or not A then error("native menus unavailable") end
  local s={z=clone(Z),a=clone(A),f=CoD.LBFilter,engine={}}
  local z,a=s.z,s.a
  a.CurrentCarouselInfo=nil;a.GoBack=CoD.Menu.goBack
  a.OpenLeaderboard=function(m,ev)
   local ok,err=pcall(detail,m,ev)
   if not ok then report(err) end
   return true
  end
  -- The local preview comes from the same snapshot as the detail page.
  -- Do not submit a parallel friends-service request from the constructor.
  z.MINI_LEADERBOARD_CACHE_A=nil;z.MINI_LEADERBOARD_CACHE_B=nil
  a.MiniLeaderboardUpdate=bind(s,A.MiniLeaderboardUpdate)
  a.LeaderboardCard_GainFocus=bind(s,A.LeaderboardCard_GainFocus)
  a.LeaderboardCardSetupHintTextArea=function(i,g,carousel)
   A.LeaderboardCardSetupHintTextArea(i,g,carousel)
   local h=carousel.hintTextContainer
   local t=h and h.hintTextList and h.hintTextList.leaderboardDesc
   if t and t.textElem then
    local n,source=career(i)
    local latest=last(i)
    if g==z.LEADERBOARD_GROUP_GLOBAL and (n or latest) then
     t.textElem:setText((n and (source.."  "..n.."    ") or "")..(latest and "Last game  "..latest or ""))
    else t.textElem:setText("Earned UNC games only. No PIN or mods.") end
   end
  end
  popup(s,home,"LeaderboardCarouselZM")
 end
 local ok,err=pcall(launch)
 if not ok then report(err) end
 return true
end
