-- Namespaced native mode integration. Only load references into private globals.
CoD.Kennel = CoD.Kennel or {}
local K = CoD.Kennel
function K.IsActive(loading)
    local mod=UIExpression.DvarString(nil,"fs_game")
    if mod ~= nil and mod ~= "" then return false end
    -- Set by native host/remote preload, refreshed at the map dependency
    -- boundary and cleared on frontend teardown. g_gametype is host-owned;
    -- ui_gametype alone can retain the previous menu selection on clients.
    return UIExpression.DvarString(nil, "ui_project_kennel") == "1"
end
local function clone(base)
    return setmetatable({}, {__index=base})
end
function K.Reference(module)
    K.references = K.references or {}
    if K.references[module] then return K.references[module] end
    local env = clone(_G)
    env._G = env
    env.CoD = clone(CoD)
    -- Reference chunks may extend these tables rather than replace them.
    for _,name in ipairs({"ScoreBottomLeft","Loading","HUDDigit"}) do
        if type(CoD[name]) == "table" then env.CoD[name]=clone(CoD[name]) end
    end
    env.LUI = clone(LUI)
    env.LUI.createMenu = clone(LUI.createMenu)
    if env.CoD.ScoreBottomLeft then env.CoD.ScoreBottomLeft.new=K.stockScore end
    env.LUI.createMenu.ScoreBottomLeft=K.stockScoreMenu
    env.LUI.createMenu.Loading=K.stockLoading
    -- Keep an existing target selector; this fallback is PRIVATE to the reference.
    env.CoD.XBOXPCPS3_WIIU = CoD.XBOXPCPS3_WIIU or function(pc, console) return console or pc end
    local loader
    for _, search in ipairs(package.loaders) do
        local candidate = search(module)
        if type(candidate) == "function" then loader=candidate break end
    end
    if not loader then
        print("[kennel-ui] missing native reference: " .. tostring(module))
        return nil
    end
    setfenv(loader,env)
    local ok, err = pcall(loader, module)
    if not ok then
        print("[kennel-ui] reference failed: " .. tostring(module) .. ": " .. tostring(err))
        return nil
    end
    if module == "T6.Kennel.ScoreBottomLeftReference" then
        env.CoD.ScoreBottomLeft.IsProjectKennel=function() return K.IsActive() end
    end
    K.references[module]=env
    return env
end
local function kennelScore(...)
    local private=K.Reference("T6.Kennel.ScoreBottomLeftReference")
    if not private then return nil end
    local table=private.CoD.ScoreBottomLeft
    local factory=rawget(table,"CreateProjectKennel") or rawget(private.LUI.createMenu,"ScoreBottomLeft") or rawget(table,"new")
    if type(factory) ~= "function" then
        print("[kennel-ui] score factory missing")
        return nil
    end
    print("[nx-kennel-ui] bottom-left factory: native=" .. tostring(UIExpression.DvarString(nil,"ui_project_kennel")) ..
          " ui=" .. tostring(UIExpression.DvarString(nil,"ui_gametype")) ..
          " host=" .. tostring(UIExpression.DvarString(nil,"g_gametype")))
    return factory(...)
end
function K.HasScore()
    local private=K.Reference("T6.Kennel.ScoreBottomLeftReference")
    if not private then return false end
    local table=private.CoD.ScoreBottomLeft
    local factory=rawget(table,"CreateProjectKennel") or rawget(private.LUI.createMenu,"ScoreBottomLeft") or rawget(table,"new")
    return type(factory) == "function"
end
function K.InstallScore()
    if not CoD.ScoreBottomLeft then return end
    local stock=CoD.ScoreBottomLeft.new
    if stock and stock ~= K.scoreWrapper then
        K.stockScore=stock
        K.scoreWrapper=function(...)
            if K.IsActive() and K.HasScore() then return kennelScore(...) end
            return stock(...)
        end
        CoD.ScoreBottomLeft.new=K.scoreWrapper
    end
    local stockMenu=LUI.createMenu.ScoreBottomLeft
    if stockMenu and stockMenu ~= K.scoreMenuWrapper then
        K.stockScoreMenu=stockMenu
        K.scoreMenuWrapper=function(...)
            if K.IsActive() and K.HasScore() then return kennelScore(...) end
            return stockMenu(...)
        end
        LUI.createMenu.ScoreBottomLeft=K.scoreMenuWrapper
    end
end
function K.InstallLoading()
    local stock=LUI.createMenu.Loading
    if not stock or stock == K.loadingWrapper then return end
    K.stockLoading=stock
    K.loadingWrapper=function(...)
        if K.IsActive(true) then
            local private=K.Reference("T6.Kennel.LoadingReference")
            if private then return private.LUI.createMenu.Loading(...) end
        end
        return stock(...)
    end
    LUI.createMenu.Loading=K.loadingWrapper
end
