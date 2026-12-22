-- Zombies (2026-12-12): the stock menu there stops on modules that only ui_mp provides --
-- `CoD.LeaderboardMP.MINI_LEADERBOARD_CACHE_A` and `CoD.CRCommon.OtherPlayerCRMode` (the traceback and
-- the nil-global log showed both). `loadzone ui_mp` inside the ZM frontend crashes DB_LoadZone_f, and
-- requiring the two modules fails ("unable to load module"), so the stock screen cannot be built in
-- Zombies. Its card set is Multiplayer-only anyway; Zombies gets its own LEADERBOARDS screen, the
-- name the original Zombies menu uses.
--
-- NOT RETAIL (2026-12-12): leaderboards locais. O fim de cada partida (o AAR, Engine.GetAARScoreboard)
-- entrega o nome e as colunas do placar de cada jogador; a lista junta esses numeros por nome, guarda
-- em <exe>\players\t6r_leaders_<mp|zm>.dat (cl_identity_file.cpp, T6Index.LeaderboardSave) e a tela
-- LEADERBOARDS desenha uma tabela por estatistica. Mesmo nome: cada coluna guarda o maior valor e o
-- carimbo da partida mais recente. O limite e' LB_LIMIT linhas; quando passa, saem primeiro os
-- usuarios mais antigos (LB_OLD_MATCHES partidas sem atualizar) com o score mais baixo.
-- NOT RETAIL (2026-12-12): este trecho fica dentro de um bloco (do ... end) de proposito. O compilador
-- do LUI aceita 200 variaveis locais por funcao; este arquivo e' o main chunk inteiro e chegou a 196, o
-- que fazia o "require" falhar com "main function has more than 200 local variables" (o ONLINE caia no
-- aviso). As 26 locais das leaderboards ficam so' no bloco; apenas openLeaderboards sai dele.
local openLeaderboards
do
local LB_LIMIT = 50
local LB_OLD_MATCHES = 25
local lbCache = {}
local lbProfileCache = {}

-- Os 12 blocos da tela original de Zombies, na mesma ordem e com os mesmos icones.
local LB_STATS = {
	{key = "KILLS", label = "Kills", icon = "menu_zm_lobby_lb_icons_kills"},
	{key = "TOTAL_SHOTS", label = "Bullets Fired", icon = "menu_zm_lobby_lb_icons_bulletsfired"},
	{key = "DOWNS", label = "Downs", icon = "menu_zm_lobby_lb_icons_downs"},
	{key = "REVIVES", label = "Revives", icon = "menu_zm_lobby_lb_icons_revives"},
	{key = "GRENADE_KILLS", label = "Grenade Kills", icon = "menu_zm_lobby_lb_icons_grenadekills"},
	{key = "HEADSHOTS", label = "Headshots", icon = "menu_zm_lobby_lb_icons_headshots"},
	{key = "DEATHS", label = "Deaths", icon = "menu_zm_lobby_lb_icons_deaths"},
	{key = "GIBS", label = "Gibs", icon = "menu_zm_lobby_lb_icons_gibs"},
	{key = "PERKS_DRANK", label = "Perks Drank", icon = "menu_zm_lobby_lb_icons_perksdrank"},
	{key = "DOORS_PURCHASED", label = "Doors Purchased", icon = "menu_zm_lobby_lb_icons_doorspurchased"},
	{key = "HITS", label = "Hits", icon = "menu_zm_lobby_lb_icons_accuracy"},
	{key = "DISTANCE_TRAVELED", label = "Distance Traveled", icon = "menu_zm_lobby_lb_icons_distancetraveled"},
}
local LB_STAT_COUNT = #LB_STATS

-- As categorias da tela original: o GLOBAL e um grupo por mapa (o mapa e' a chave do perfil).
-- NOT RETAIL (2026-12-12): `maps` lista os nomes de mapa que caem na categoria. Green Run tem cinco:
-- Tranzit e os quatro mapas de Survival (bus depot, town, farm, diner); sem eles a partida de Survival
-- ficava sem categoria e so' aparecia no GLOBAL.
local LB_GROUPS_ZM = {
	{key = "", title = "GLOBAL"},
	{key = "zm_transit", title = "GREEN RUN",
		maps = {"zm_transit", "zm_busdepot", "zm_town", "zm_farm", "zm_diner"}},
	{key = "zm_nuked", title = "NUKETOWN", maps = {"zm_nuked"}},
	{key = "zm_highrise", title = "GREAT LEAP FORWARD", maps = {"zm_highrise"}},
	{key = "zm_prison", title = "ALCATRAZ ISLAND", maps = {"zm_prison"}},
	{key = "zm_buried", title = "RESOLUTION 1295", maps = {"zm_buried"}},
	{key = "zm_tomb", title = "EXCAVATION SITE 64", maps = {"zm_tomb"}},
}
local LB_GROUPS_MP = {{key = "", title = "GLOBAL"}}

local function lbMode()
	return CoD.isZombie and "zm" or "mp"
end

-- NOT RETAIL (2026-12-12): a partida so' entra na lista nos modos que tem estatistica de zumbi:
-- Survival (zstandard), Tranzit (zclassic) e Grief (zgrief). No Turned (zcleansed) os zumbis sao
-- jogadores, entao o placar da partida nao e' estatistica de zumbi e nada e' guardado.
local function lbGametype()
	if type(UIExpression.DvarString) == "function" then
		local ok, text = pcall(UIExpression.DvarString, nil, "ui_gametype")
		if ok and type(text) == "string" then return string.lower(text) end
	end
	return ""
end

local function lbRecordMode(gametype)
	for _, mode in ipairs({"zstandard", "zclassic", "zgrief"}) do
		if gametype == mode or string.find(gametype, mode, 1, true) == 1 then return mode end
	end
	return nil
end

-- NOT RETAIL (2026-12-12): lbClean fica antes de quem a usa. Ela estava depois de lbRowKey, que a
-- lia como global (nil): "function expected instead of nil" em toda tabela aberta, e a tela ficava
-- em Loading... porque o LoadNew parava no meio.
local function lbClean(text)
	return string.gsub(tostring(text or ""), "[\t\r\n|]", " ")
end

-- A linha e' de um jogador num modo e num numero de jogadores: Grief e Tranzit no mesmo mapa
-- ficavam na mesma linha e um sobrescrevia o outro.
local function lbRowKey(name, mode, players)
	return string.lower(lbClean(name)) .. "|" .. tostring(mode or "") .. "|" .. tostring(players or "")
end

local function lbGroups()
	if CoD.isZombie then return LB_GROUPS_ZM end
	return LB_GROUPS_MP
end

-- NOT RETAIL (2026-12-12): o perfil do Zombies so' responde ao GLOBAL (PlayerStatsList) e os nomes
-- do DDL sao minusculos ("kills", "downs", ...). "PlayerStatsByMap" nao tem os nomes dos 12 blocos
-- ("Could not find 'KILLS' in 'mapstats_s'"), entao a tabela de cada mapa le so' as partidas.
local LB_PROFILE_NAMES = {
	KILLS = "kills", DOWNS = "downs", REVIVES = "revives", HEADSHOTS = "headshots",
	DEATHS = "deaths",
}

local function lbProfileValue(controller, groupKey, stat)
	if groupKey ~= "" then return 0 end
	local name = LB_PROFILE_NAMES[stat.key]
	if name == nil then return 0 end
	local cacheKey = tostring(controller) .. "|" .. groupKey .. "|" .. stat.key
	local cached = lbProfileCache[cacheKey]
	if cached ~= nil then return cached end
	local value = 0
	if type(UIExpression.GetDStat) == "function" then
		local ok, result = pcall(UIExpression.GetDStat, controller or 0, "PlayerStatsList", name,
			"StatValue")
		if ok then value = tonumber(result) or 0 end
	end
	lbProfileCache[cacheKey] = value
	return value
end

local function lbNewData(mode)
	-- `me` guarda o nome do proprio jogador no arquivo, para a linha YOU usar o maior valor entre o
	-- perfil e o registro da partida.
	return {mode = mode, seq = 0, groups = {}, me = ""}
end

local function lbGroupEntry(data, key)
	local entry = data.groups[key]
	if entry == nil then
		entry = {key = key, rows = {}}
		data.groups[key] = entry
	end
	return entry
end

-- Formato do arquivo: seq<TAB>N e uma linha row<TAB>grupo<TAB>nome<TAB>carimbo<TAB>12 valores.
-- Valor negativo quer dizer "esta partida nao informou essa estatistica".
local function lbParse(text, mode)
	local data = lbNewData(mode)
	local legacy = false
	for line in string.gmatch(text or "", "[^\n]+") do
		local kind, rest = string.match(line, "^(%a+)\t(.*)$")
		if kind == "seq" then
			data.seq = tonumber(rest) or 0
		elseif kind == "col" then
			-- Formato antigo (uma tabela so', sem categorias): comeca do zero.
			legacy = true
		elseif kind == "me" then
			data.me = lbClean(rest)
		elseif kind == "row" then
			local fields = {}
			for field in string.gmatch(rest .. "\t", "([^\t]*)\t") do fields[#fields + 1] = field end
			if #fields >= 3 then
				local entry = lbGroupEntry(data, fields[1])
				local row = {name = fields[2], stamp = tonumber(fields[3]) or 0, values = {}}
				for index = 4, math.min(#fields, LB_STAT_COUNT + 3) do
					row.values[index - 3] = tonumber(fields[index]) or -1
				end
				-- Depois dos 12 valores: o modo e o numero de jogadores da partida (formato antigo: vazio).
				local mode = fields[LB_STAT_COUNT + 4]
				if mode ~= nil and mode ~= "" then row.mode = mode end
				local players = tonumber(fields[LB_STAT_COUNT + 5])
				if players ~= nil then row.players = players end
				entry.rows[#entry.rows + 1] = row
			end
		end
	end
	if legacy then return lbNewData(mode) end
	return data
end

local function lbSerialize(data)
	local out = {"seq\t" .. tostring(data.seq)}
	if data.me ~= nil and data.me ~= "" then out[#out + 1] = "me\t" .. lbClean(data.me) end
	for key, entry in pairs(data.groups) do
		for _, row in ipairs(entry.rows) do
			local fields = {"row", lbClean(key), lbClean(row.name), tostring(row.stamp or 0)}
			for index = 1, LB_STAT_COUNT do fields[#fields + 1] = tostring(row.values[index] or -1) end
			fields[#fields + 1] = tostring(row.mode or "")
			fields[#fields + 1] = tostring(row.players or "")
			out[#out + 1] = table.concat(fields, "\t")
		end
	end
	return table.concat(out, "\n") .. "\n"
end

local function lbLoad(mode)
	local cached = lbCache[mode]
	if cached ~= nil then return cached end
	local text = ""
	if T6Index.LeaderboardLoad ~= nil then
		local ok, value = pcall(T6Index.LeaderboardLoad, mode)
		if ok and type(value) == "string" then text = value end
	end
	lbCache[mode] = lbParse(text, mode)
	return lbCache[mode]
end

local function lbSave(data)
	if T6Index.LeaderboardSave == nil then return end
	local ok = pcall(T6Index.LeaderboardSave, data.mode, lbSerialize(data))
	if not ok then log("LEADERBOARDS: could not save the " .. data.mode .. " list") end
end

-- Sai da lista o usuario mais antigo com o score mais baixo, ate' caber no limite.
local function lbTrim(entry, seq)
	while #entry.rows > LB_LIMIT do
		local pick
		for index, row in ipairs(entry.rows) do
			local old = (seq - (row.stamp or 0)) >= LB_OLD_MATCHES
			local score = row.values[1] or 0
			if old and (pick == nil or score < (entry.rows[pick].values[1] or 0)
				or (score == (entry.rows[pick].values[1] or 0)
					and (row.stamp or 0) < (entry.rows[pick].stamp or 0))) then
				pick = index
			end
		end
		if pick == nil then
			for index, row in ipairs(entry.rows) do
				if pick == nil or (row.values[1] or 0) < (entry.rows[pick].values[1] or 0) then pick = index end
			end
		end
		if pick == nil then break end
		table.remove(entry.rows, pick)
	end
end

-- O titulo da coluna do placar diz de qual bloco ela e': "Kills" vira o bloco 1, "Downs" o 3, e assim
-- por diante. Colunas sem relacao com nenhum bloco ficam de fora.
local LB_HEADER_ORDER = {
	{"GRENADE", 5}, {"REVIV", 4}, {"HEADSHOT", 6}, {"DOWN", 3}, {"KILL", 1},
	{"DEATH", 7}, {"GIB", 8}, {"PERK", 9}, {"DOOR", 10}, {"DIST", 12},
	{"HIT", 11}, {"SHOT", 2}, {"FIRE", 2},
}

local function lbHeaderStat(header)
	local text = string.upper(tostring(header or ""))
	if text == "" then return nil end
	for _, entry in ipairs(LB_HEADER_ORDER) do
		if string.find(text, entry[1], 1, true) ~= nil then return entry[2] end
	end
	return nil
end

local function lbMatchGroup(mapName)
	local name = string.lower(tostring(mapName or ""))
	local groups = lbGroups()
	for _, group in ipairs(groups) do
		if group.key ~= "" then
			local maps = group.maps or {group.key}
			for _, map in ipairs(maps) do
				if name == map or string.find(name, map, 1, true) ~= nil then return group.key end
			end
		end
	end
	return ""
end

-- NOT RETAIL (2026-12-12): a assinatura do placar diz se esta partida ja' entrou na lista. O mesmo
-- placar chega por dois caminhos (o retorno ao frontend e o AAR), e sem isso a partida seria gravada
-- duas vezes.
local function lbBoardSignature(board, groupKey)
	local parts = {tostring(groupKey), tostring(#board.members)}
	for _, member in ipairs(board.members) do
		parts[#parts + 1] = tostring(member.playerName or "")
		for index = 1, 6 do
			parts[#parts + 1] = tostring(tonumber(member["scoreBoardColumn" .. index]) or 0)
		end
	end
	return table.concat(parts, "|")
end

-- Le o placar da partida que terminou (Engine.GetAARScoreboard) e cataloga cada coluna no bloco dela,
-- dentro da categoria do mapa jogado. Chamado ao abrir o AAR e ao voltar ao frontend.
IX.recordLeaderboard = function(controller)
	if not CoD.isZombie then return end
	if type(Engine.GetAARScoreboard) ~= "function" then return end
	local ok, board = pcall(Engine.GetAARScoreboard, controller or 0)
	if not ok or type(board) ~= "table" or type(board.members) ~= "table" or #board.members == 0 then return end
	-- O placar da partida manda o mapa dele: no frontend o dvar do mapa pode ja' ter sido trocado.
	local mapName = ""
	for _, field in ipairs({"mapName", "mapname", "map"}) do
		if type(board[field]) == "string" and board[field] ~= "" then mapName = board[field]; break end
	end
	if mapName == "" and type(UIExpression.DvarString) == "function" then
		local nameOk, value = pcall(UIExpression.DvarString, nil, "ui_mapname")
		if nameOk and type(value) == "string" then mapName = value end
	end
	local groupKey = lbMatchGroup(mapName)
	-- NOT RETAIL (2026-12-12): so' Survival, Tranzit e Grief guardam partida. O placar do Turned
	-- nao entra na lista (no Turned os zumbis sao jogadores).
	local gametype = ""
	if type(board.gametype) == "string" and board.gametype ~= "" then
		gametype = string.lower(board.gametype)
	else
		gametype = lbGametype()
	end
	local mode = lbRecordMode(gametype)
	if mode == nil then
		log("LEADERBOARDS: no Zombies statistics for gametype " .. (gametype ~= "" and gametype or "?"))
		return
	end
	local players = #board.members
	local signature = lbBoardSignature(board, groupKey)
	if IX.lbLastSignature == signature then return end
	IX.lbLastSignature = signature
	local columns = 5
	if type(CoD.AfterActionReport) == "table" then
		columns = tonumber(CoD.AfterActionReport.NumScoreboardDataColumns) or 5
	end
	local statOf = {}
	for index = 1, columns do
		local headerOk, header = pcall(UIExpression.GetScoreboardColumnHeader, controller or 0, index - 1)
		if headerOk then statOf[index] = lbHeaderStat(header) end
	end
	local data = lbLoad(lbMode())
	local entry = lbGroupEntry(data, groupKey)
	data.seq = data.seq + 1
	local added = 0
	for _, member in ipairs(board.members) do
		local name = string.gsub(tostring(member.playerName or ""), "^%s*(.-)%s*$", "%1")
		if name ~= "" then
			-- NOT RETAIL (2026-12-12): o proprio jogador tambem entra no arquivo. A linha YOU le o
			-- perfil, que no Zombies fica zerado no GLOBAL; sem esta linha nada da partida era salvo.
			if member.isSelf then data.me = name end
			local values = {}
			local known = false
			for index = 1, columns do
				local stat = statOf[index]
				local value = tonumber(member["scoreBoardColumn" .. index]) or 0
				if stat ~= nil and value > 0 then
					values[stat] = value
					known = true
				end
			end
			-- NOT RETAIL (2026-12-12): as estatisticas que o placar nao tem (tiros, granadas, mortes,
			-- gibs, perks, portas, acertos, distancia) chegam do quadro da partida soma'do no cliente.
			for stat = 1, LB_STAT_COUNT do
				local extra = tonumber(member["uncStat" .. stat]) or 0
				if extra > 0 then
					values[stat] = math.max(values[stat] or 0, extra)
					known = true
				end
			end
			if known then
				local key = lbRowKey(name, mode, players)
				local found
				for _, row in ipairs(entry.rows) do
					if lbRowKey(row.name, row.mode, row.players) == key then found = row; break end
				end
				if found == nil then
					found = {name = name, stamp = data.seq, values = {}, mode = mode, players = players}
					entry.rows[#entry.rows + 1] = found
				end
				found.name = name
				found.mode = mode
				found.players = players
				found.stamp = data.seq
				for stat, value in pairs(values) do
					found.values[stat] = math.max(found.values[stat] or 0, value)
				end
				added = added + 1
			end
		end
	end
	lbTrim(entry, data.seq)
	lbSave(data)
	log("LEADERBOARDS: " .. added .. " player(s) recorded in " .. groupKey .. " (" .. data.mode ..
		") mode=" .. mode .. " players=" .. players)
end

-- NOT RETAIL (2026-12-12): a partida entra na lista quando o cliente volta ao frontend, sem depender do
-- AAR. No Zombies a fabrica do relatorio nao existe ("AAR: report factory missing") e um fim de partida
-- por queda do host chega como EXE_DISCONNECTED, sem `ui_display_aar`: nos dois casos nada era gravado.
IX.recordFinishedMatch = function(controller)
	if type(IX.recordLeaderboard) ~= "function" or type(Engine.GetAARScoreboard) ~= "function" then return end
	local ok, board = pcall(Engine.GetAARScoreboard, controller or 0)
	if not ok or type(board) ~= "table" or type(board.members) ~= "table" then return end
	local scored = false
	for _, member in ipairs(board.members) do
		for index = 1, 6 do
			if (tonumber(member["scoreBoardColumn" .. index]) or 0) > 0 then scored = true; break end
		end
		if scored then break end
	end
	if not scored then return end
	local saved, err = pcall(IX.recordLeaderboard, controller)
	if not saved then log("LEADERBOARDS: record failed (" .. tostring(err) .. ")") end
end

-- NOT RETAIL (2026-12-12): a tela LEADERBOARDS do Zombies e' a do proprio jogo.
-- Os arquivos originais estao copiados em server_browser/unc_leaderboards/
-- (leaderboardcarouselzombie.lua e leaderboardzombie.lua, tirados do T6-Modding-Resources) e sao os
-- mesmos que a zona ui_zm carrega com require abaixo. O menu ja' abria; o que travava em "loading" era
-- o pedido ao servidor mestre (Engine.RequestMultiLeaderboardData, Engine.LoadLeaderboard). Este bloco
-- troca so' a fonte dos dados: as funcoes do jogo passam a ler o perfil (UIExpression.GetDStat) e as
-- partidas gravadas no AAR (t6r_leaders_zm.dat). Nada do desenho da tela foi refeito.
local function lbGroupKey(index)
	local group = LB_GROUPS_ZM[index]
	if group == nil then return "" end
	return group.key
end

local function lbGroupTitle(index)
	local group = LB_GROUPS_ZM[index]
	if group == nil then return "GLOBAL" end
	return group.title
end

-- O nome do bloco vem do catalogo do proprio jogo (grupo GLOBAL); o texto de reserva e' o ingles.
local function lbStatTitle(index)
	local stat = LB_STATS[index]
	if stat == nil then return "" end
	local catalog = CoD.LeaderboardZombie and CoD.LeaderboardZombie.Leaderboards
	local entry = catalog and catalog[1] and catalog[1][index]
	if entry ~= nil and entry[4] ~= nil and type(Engine.Localize) == "function" then
		local ok, value = pcall(Engine.Localize, entry[4])
		-- O texto localizado carrega as marcas de cor do jogo (0x15/0x14); a tabela nao as quer.
		if ok and type(value) == "string" and value ~= "" and value ~= entry[4] then return lbClean(value) end
	end
	return stat.label
end

-- NOT RETAIL (2026-12-12): cada cartao dos mapas e' um placar proprio do jogo: o nome da lista diz
-- o modo (zclassic, zstandard, zgrief, zcleansed) e o numero de jogadores ("..._2PLAYERS"). O
-- cartao mostra so' as partidas daquele modo e daquele numero de jogadores, no mapa da categoria.
-- O cartao do Turned (zcleansed) fica sem partidas: o modo nao guarda estatistica.
local LB_CARD_MODES = {
	ZCLASSIC = "zclassic",
	ZSTANDARD = "zstandard",
	ZGRIEF = "zgrief",
	ZCLEANSED = "zcleansed",
}

local function lbListName(groupIndex, cardIndex)
	local catalog = CoD.LeaderboardZombie and CoD.LeaderboardZombie.Leaderboards
	local group = catalog and catalog[tonumber(groupIndex) or 0]
	local entry = group and group[tonumber(cardIndex) or 0]
	local lists = entry and entry[CoD.LeaderboardZombie.LB_LIST_CORE]
	local name = lists and lists[1]
	if type(name) ~= "string" then return "" end
	return string.upper(name)
end

-- No GLOBAL o cartao ja' e' o bloco; nos mapas o cartao e' o modo / numero de jogadores e a tabela
-- mostra o bloco de kills daquele placar.
local function lbCardInfo(groupIndex, cardIndex)
	local group = tonumber(groupIndex) or 1
	local card = tonumber(cardIndex) or 1
	local info = {stat = 1, mode = nil, players = nil}
	if group == 1 then
		info.stat = math.min(card, LB_STAT_COUNT)
		return info
	end
	local name = lbListName(group, card)
	for token, mode in pairs(LB_CARD_MODES) do
		if string.find(name, token, 1, true) ~= nil then info.mode = mode end
	end
	-- O catalogo escreve "1PLAYER" e "2PLAYERS".
	local players = string.match(name, "(%d+)PLAYERS?")
	if players ~= nil then info.players = tonumber(players) end
	return info
end

local function lbCardStat(groupIndex, cardIndex)
	return lbCardInfo(groupIndex, cardIndex).stat
end

-- As linhas da tabela: o jogador local (perfil) mais os registros das partidas, do maior para o menor.
local function lbEntries(controller, groupIndex, cardIndex)
	local info = lbCardInfo(groupIndex, cardIndex)
	local stat = LB_STATS[info.stat]
	local list = {}
	if stat == nil then return list end
	-- O Turned nao tem estatistica (os zumbis sao jogadores): o cartao dele fica sem partidas.
	if info.mode == "zcleansed" then return list end
	local groupKey = lbGroupKey(groupIndex)
	local data = lbLoad(lbMode())
	local meName = data.me ~= nil and data.me ~= "" and string.lower(data.me) or ""
	local mine = 0
	if CoD.isZombie then mine = lbProfileValue(controller or 0, groupKey, stat) end
	-- NOT RETAIL (2026-12-12): o GLOBAL junta as partidas de todos os mapas. Antes ele so' olhava o
	-- grupo vazio, onde nenhuma partida e' gravada (o registro vai para o grupo do mapa), entao a
	-- tabela GLOBAL ficava so' com YOU 0 mesmo com partidas na lista.
	local groups = {}
	if groupKey == "" then
		for _, entry in pairs(data.groups) do groups[#groups + 1] = entry end
	else
		groups[1] = data.groups[groupKey]
	end
	local best = {}
	for _, entry in ipairs(groups) do
		for _, row in ipairs(entry.rows) do
			local value = row.values[info.stat]
			-- O cartao mostra so' o modo dele e o numero de jogadores do nome do placar. O Turned nao
			-- tem partida gravada, entao o cartao dele sai vazio.
			-- NOT RETAIL (2026-12-12): a linha do formato antigo (sem modo) nao sabe de que modo veio;
			-- ela aparece so' no GLOBAL, nunca num cartao de modo.
			local matches = (info.mode == nil or row.mode == info.mode)
				and (info.players == nil or row.players == nil or row.players == info.players)
			if matches and value ~= nil and value > 0 then
				local key = lbRowKey(row.name, row.mode, row.players)
				if best[key] == nil or value > best[key].value then
					best[key] = {name = row.name, value = value}
				end
			end
		end
	end
	list[1] = {name = "YOU", value = 0, mine = true}
	for _, row in pairs(best) do
		if meName ~= "" and string.lower(row.name) == meName then
			-- O proprio jogador: vale o maior entre o perfil e o registro da partida.
			if row.value > mine then mine = row.value end
		else
			list[#list + 1] = row
		end
	end
	list[1].value = mine
	table.sort(list, function(left, right)
		if left.value ~= right.value then return left.value > right.value end
		return string.lower(left.name) < string.lower(right.name)
	end)
	return list
end

-- NOT RETAIL (2026-12-12): ao voltar de uma partida a zona ui_zm e' recarregada e as tabelas
-- CoD.LeaderboardZombie / CoD.LeaderboardCarouselZombie voltam ao stock, com o `LoadNew` original, que
-- fica em "Loading..." esperando o servidor mestre. A marca diz se as tabelas de agora ja' tem as
-- funcoes locais; sem ela o `IX.uncLeadersInstalled` antigo fazia o install sair sem reinstalar nada.
local LB_LOCAL_MARK = 2

IX.installZombieLeaderboards = function()
	if not CoD.isZombie then return false end
	if IX.uncLeadersInstalled and CoD.LeaderboardZombie ~= nil and
		CoD.LeaderboardCarouselZombie ~= nil and
		CoD.LeaderboardZombie.UNC_LOCAL_MARK == LB_LOCAL_MARK then
		return true
	end
	if type(require) == "function" then
		pcall(require, "T6.LeaderboardZombie")
		pcall(require, "T6.LeaderboardCarouselZombie")
	end
	local LZ = CoD.LeaderboardZombie
	local LC = CoD.LeaderboardCarouselZombie
	if LZ == nil or LC == nil then
		log("LEADERBOARDS: the Zombies leaderboard modules did not load")
		return false
	end
	IX.uncLeadersInstalled = true
	LZ.UNC_LOCAL_MARK = LB_LOCAL_MARK

	-- O carrossel e' o original do jogo (LC.AddCarousels, da zona ui_zm): os cartoes, os icones de giz
	-- dos mapas e a lista de titulos ja' vem prontos. Nada do desenho da tela e' recriado aqui.
	LZ.UNC_CONTROLLER = LZ.UNC_CONTROLLER or 0

	-- Sem dados do servidor: nada de pedir mini leaderboards.
	LC.MiniRead = function() end
	LC.MiniLeaderboardUpdate = function() end
	LC.AddMiniLeaderboard = function() return LZ.AddUIElement(true, false, 0, 350, true, false, 0, 80) end

	-- O texto de ajuda do cartao focado, no formato do original: uma lista vertical com a descricao
	-- em fonte ExtraSmall. O `hintText` do container NAO pode sair: `ui/t6/cardcarousel.lua` (o handler
	-- `hint_text_fade_in`) faz `hintTextContainer.hintText:updateText(...)` a cada cartao focado, e com o
	-- campo apagado a tela morria em "attempt to index a nil value" (o LEADERBOARDS nao abria).
	LC.LeaderboardCardSetupHintTextArea = function(lbIndex, lbGroupIndex, carousel)
		if carousel == nil or carousel.hintTextContainer == nil then return end
		local container = carousel.hintTextContainer
		if container.hintText == nil then
			local ok, element = pcall(function()
				local hint = CoD.HintText.new()
				hint:setLeftRight(true, true, 0, 0)
				hint:setTopBottom(true, false, 0, CoD.textSize.Default)
				hint:setAlignment(LUI.Alignment.Left)
				hint:setAlpha(0)
				container:addElement(hint)
				return hint
			end)
			if ok then container.hintText = element end
		end
		if container.hintText ~= nil then
			pcall(function() container.hintText:setAlpha(0) end)
		end
		for _, name in ipairs({"hintTextList", "spinner", "uncHint"}) do
			if container[name] ~= nil then
				pcall(function() container[name]:close() end)
				container[name] = nil
			end
		end
		local size = tonumber(CoD.textSize.ExtraSmall) or CoD.textSize.Default
		local list = LUI.UIVerticalList.new()
		list:setLeftRight(true, false, 0, 510)
		list:setTopBottom(true, true, -19, 0)
		local desc = LUI.UIText.new()
		desc:setLeftRight(true, false, 0, 510)
		desc:setTopBottom(true, false, 0, size)
		desc:setFont(CoD.fonts.ExtraSmall)
		desc:setAlignment(LUI.Alignment.Left)
		desc:setText(lbStatTitle(lbCardStat(lbGroupIndex, lbIndex)) .. " - " ..
			lbGroupTitle(lbGroupIndex) .. ": local matches saved on this PC.")
		list:addElement(desc)
		container.uncHint = list
		container:addElement(list)
		container:setAlpha(1)
	end

	-- A tabela so' mostra a coluna do bloco: o jogo nao carrega cabecalho de leaderboard do servidor.
	local baseButtonCreator = LZ.ButtonCreator
	LZ.ButtonCreator = function(controller, button)
		baseButtonCreator(controller, button)
		if button.dataCols == nil or #button.dataCols == 0 then
			button.dataColCount = 1
			button.dataCols = {LZ.AddUIText(true, false, LZ.DATACOLS_XRIGHT - 240, LZ.DATACOLS_XRIGHT,
				true, false, 0, CoD.textSize.Default * 0.9, LUI.Alignment.Right)}
			button:addElement(button.dataCols[1])
		end
	end

	-- O cartao abre a tabela do jogo (LeaderboardZM); o catalogo stock nao e' indexado.
	LC.OpenLeaderboard = function(menu, event)
		if event == nil or event.button == nil or event.button.lbIndex == nil then return end
		local detail = menu:openMenu("LeaderboardZM", event.controller)
		LC.CurrentCarouselInfo = CoD.CardCarousel.GetCurrentCarouselInfo(event.button)
		if detail ~= nil then
			detail:processEvent({name = "leaderboard_loadnew", controller = event.controller,
				lbIndex = event.button.lbIndex, lbGroupIndex = event.button.lbGroupIndex})
		end
		pcall(function() menu:close() end)
	end

	-- Cabecalho da tabela: posicao, jogador e o valor do bloco.
	LZ.ShowHeaders = function(menu)
		if menu.headerRow ~= nil then
			pcall(function() menu:removeElement(menu.headerRow) end)
			menu.headerRow = nil
		end
		local header = LZ.AddUIElement(true, true, 0, 0, true, true, LZ.LBTOP, 0)
		local rank = LZ.AddUIText(true, false, LZ.LBRANK_XLEFT, LZ.LBRANK_XRIGHT, true, false, 0,
			CoD.textSize.Default * 0.9, LUI.Alignment.Center, CoD.fonts.Default, 0.4)
		rank:setText(Engine.Localize("MENU_LB_RANK"))
		header:addElement(rank)
		local name = LZ.AddUIText(true, false, LZ.NAME_XLEFT, LZ.NAME_XRIGHT + 300, true, false, 0,
			CoD.textSize.Default * 0.9, LUI.Alignment.Left, CoD.fonts.Default, 0.4)
		name:setText(Engine.Localize("XBOXLIVE_PLAYER"))
		header:addElement(name)
		local value = LZ.AddUIText(true, false, LZ.DATACOLS_XRIGHT - 160, LZ.DATACOLS_XRIGHT, true, false,
			0, CoD.textSize.Default * 0.9, LUI.Alignment.Right, CoD.fonts.Default, 0.4)
		value:setText(lbStatTitle(LZ.CURR_LB_INDEX))
		header:addElement(value)
		menu.headerRow = header
		menu:addElement(header)
	end

	-- O filtro do servidor nao existe aqui: a lista e' sempre ALL TIME do que esta gravado.
	LZ.UpdateFilterText = function(menu)
		if menu.filterText == nil then return end
		menu.filterText:setLeftRight(true, false, 0, 600)
		menu.filterText:setTopBottom(true, false, CoD.textSize.Big, CoD.textSize.Big + CoD.textSize.Default)
		menu.filterText:setText(lbGroupTitle(LZ.CURR_LB_GROUP_INDEX) .. " / ALL TIME")
	end

	LZ.OpenFilter = function() end
	LZ.FilterChanged = function() end
	LZ.ResultAvailable = function() end

	-- Abrir a tabela monta as linhas locais e entrega ao ListBox do jogo.
	LZ.LoadNew = function(menu, event)
		if menu == nil or event == nil then
			log("LEADERBOARDS: loadnew without " .. (menu == nil and "menu" or "event"))
			return
		end
		LZ.CURR_LB_GROUP_INDEX = tonumber(event.lbGroupIndex) or 1
		local card = lbCardInfo(LZ.CURR_LB_GROUP_INDEX, event.lbIndex)
		LZ.CURR_LB_INDEX = card.stat
		local controller = event.controller or menu.m_ownerController or LZ.UNC_CONTROLLER or 0
		-- O perfil pode ter mudado desde a ultima tabela aberta (fim de partida).
		lbProfileCache = {}
		-- NOT RETAIL (2026-12-12): a tabela e' montada dentro de um pcall. Um erro aqui deixava o
		-- ListBox em "Loading..." e a tela travada; agora a linha do erro sai no log e a tabela abre
		-- vazia.
		local rowsOk, rows = pcall(lbEntries, controller, LZ.CURR_LB_GROUP_INDEX, event.lbIndex)
		if not rowsOk then
			log("LEADERBOARDS: the table failed (" .. tostring(rows) .. ")")
			rows = {}
		end
		LZ.UNC_ROWS = rows
		if menu.title ~= nil then menu.title:setText(lbStatTitle(LZ.CURR_LB_INDEX)) end
		LZ.UpdateFilterText(menu)
		LZ.ShowHeaders(menu)
		menu.m_initialLoad = true
		if menu.listBox ~= nil then
			pcall(function() menu.listBox:clearError() end)
			if LZ.UNC_ROWS == nil or #LZ.UNC_ROWS == 0 then
				pcall(function() menu.listBox:showMessage(Engine.Localize("MENU_LB_NO_RESULTS")) end)
			else
				pcall(function() menu.listBox:showMessage("") end)
				pcall(function() menu.listBox:setTotalItems(#LZ.UNC_ROWS, 1) end)
			end
		end
		log("LEADERBOARDS: " .. #LZ.UNC_ROWS .. " row(s) in " .. lbGroupTitle(LZ.CURR_LB_GROUP_INDEX) ..
			" / " .. lbStatTitle(LZ.CURR_LB_INDEX) .. " (mode=" .. tostring(card.mode or "any") ..
			", players=" .. tostring(card.players or "any") .. ")")
	end

	-- Cada linha do ListBox le a tabela local; nada de Engine.GetLeaderboardRow.
	LZ.LButtonData = function(controller, index, button)
		if button == nil then return end
		local row = LZ.UNC_ROWS and LZ.UNC_ROWS[index]
		if button.loading ~= nil then button.loading:setText("") end
		if row == nil then
			if button.lbrank ~= nil then button.lbrank:setText("") end
			if button.name ~= nil then button.name:setText("") end
		else
			local color = row.mine and CoD.BOIIOrange or CoD.white
			button.lbrank:setText(tostring(index))
			button.name:setText(lbClean(row.name))
			button.lbrank:setRGB(color.r, color.g, color.b)
			button.name:setRGB(color.r, color.g, color.b)
		end
		if button.dataCols ~= nil then
			for i = 1, #button.dataCols do
				if button.dataCols[i] ~= nil then button.dataCols[i]:setText("") end
			end
			local slot = button.dataCols[button.dataColCount or 0]
			if slot ~= nil and row ~= nil then
				local color = row.mine and CoD.BOIIOrange or CoD.white
				slot:setText(tostring(row.value))
				slot:setRGB(color.r, color.g, color.b)
			end
		end
		button.xuid = nil
	end

	log("LEADERBOARDS: the game's Zombies screens now read the local records")
	return true
end

-- O botao do lobby abre o carrossel do proprio jogo. A tabela (LeaderboardZM) e' aberta pelo cartao.
function openLeaderboards(menu, controller)
	if not IX.installZombieLeaderboards() then
		log("LEADERBOARDS: the Zombies Leaderboards screen is not available")
		return nil
	end
	local opened, popup = pcall(function()
		return menu:openPopup("LeaderboardCarouselZM", controller)
	end)
	if not opened then
		log("LEADERBOARDS: " .. tostring(popup))
		return nil
	end
	log("LEADERBOARDS: original screen opened from " .. tostring(menu.menuName))
	return popup
end

IX.openLeaderboards = openLeaderboards
end
