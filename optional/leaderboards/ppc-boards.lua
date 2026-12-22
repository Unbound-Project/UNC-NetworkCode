LUI.createMenu.UnboundZombieBests=function(controller)
 local m=CoD.Menu.New("UnboundZombieBests")
 m:setOwner(controller);m:addLargePopupBackground();m:addTitle("LOCAL LEADERBOARDS");m:addBackButton()
 local maps={"Green Run","Nuketown","Great Leap Forward","Alcatraz Island","Resolution 1295","Excavation Site 64"}
 local titles={"Kills","Shots fired","Downs","Revives","Grenade kills","Headshots","Deaths","Gibs","Perks","Doors","Hits","Distance"}
 local modes={"ALL GAMES","SURVIVAL","CLASSIC","GRIEF"}
 local mode,count,stat=0,1,1
 local y=CoD.Menu.TitleHeight+18
 local l=CoD.ButtonList.new();l:setLeftRight(true,false,15,835);l:setTopBottom(true,false,y,y+108);m:addElement(l)
 local field=l:addButton("");local game=l:addButton("");local players=l:addButton("")
 local rows={}
 for i,map in ipairs(maps) do
  label(m,20,y+100+i*31,490,23,map)
  rows[i]=label(m,600,y+100+i*31,230,23,"-")
 end
 local note=label(m,20,y+328,816,20,"")
 local function refresh()
  local key=tostring(mode==0 and 0 or mode*10+count)
  local ready=uncRead("zm_loaded")==key
  note:setText(ready and "Personal bests from eligible games on this profile." or "Reading local records...")
  for i,row in ipairs(rows) do
   local result="-"
   if ready then
    local column=0
    for n in string.gmatch(uncRead("zm_best_"..i),"%d+") do
     column=column+1;if column==stat then result=n;break end
    end
   end
   row:setText(result)
  end
  return true
 end
 local function selectFilter()
  field:setLabel("STAT    /    "..titles[stat]);game:setLabel("MODE    /    "..modes[mode+1])
  players:setLabel(mode==0 and "PLAYERS    /    ALL" or "PLAYERS    /    "..count)
  Engine.SetDvar("ub_unc_zm_filter",tostring(mode==0 and 0 or mode*10+count))
  return refresh()
 end
 field:registerEventHandler("button_action",function() stat=stat==12 and 1 or stat+1;return selectFilter() end)
 game:registerEventHandler("button_action",function() mode=mode==3 and 0 or mode+1;return selectFilter() end)
 players:registerEventHandler("button_action",function()
  if mode==0 then mode=1 else count=count==8 and 1 or count+1 end
  return selectFilter()
 end)
 m:registerEventHandler("ub_unc_board",refresh)
 m:addElement(LUI.UITimer.new(500,"ub_unc_board",false,m))
 m:registerEventHandler("button_prompt_back",function(self) self:goBack(controller);return true end)
 selectFilter();field:processEvent({name="gain_focus",controller=controller})
 return m
end
