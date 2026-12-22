  -- M56: ACHIEVEMENTS, as PC's Barracks: the five Multiplayer ones, from ub_unc_ach_mp (RPL F125; five digits, 1 = earned)
  local flags=uncRead("ach_mp")
  if #flags==5 then
   local achievements=list:addCardCarousel("ACHIEVEMENTS")
   barracks.SetupCardCarouselTitleTextPosition(achievements,list)
   local titles={"Welcome to the Club","Welcome to the Penthouse","Big Leagues","Trained Up","Party Animal"}
   for i=1,5 do
    local earned=string.sub(flags,i,i)=="1"
    local medal=achievements:addNewCard()
    if earned then medal:setupCenterImage("menu_prestige_icon_awards",100,100,1.5,true) elseif barracks.SetupLockedImage then barracks.SetupLockedImage(medal) end
    barracks.SetupCarouselCard(medal,titles[i])
    medal.hintText=earned and "Earned" or "Locked"
    medal.popup=menu
   end
  end
