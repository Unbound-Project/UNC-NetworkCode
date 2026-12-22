-- O calling card e' a arte do fundo de emblema escolhido no perfil local (o mesmo material que a
-- tela de fundos desenha). Aqui so' a arte: quem desenha a placa e a borda e' o bloco da esquerda.
IX.cardCallingCard = function(parent, x, y, w, h, controller, isLocal)
	if not isLocal then
		log("IDENTITY: card calling card fora do perfil local")
		return
	end
	if type(UIExpression.EmblemBackgroundMaterial) ~= "function" or type(Engine.GetEmblemBackgroundId) ~= "function" then
		log("IDENTITY: card calling card sem as funcoes do engine")
		return
	end
	local okId, id = pcall(Engine.GetEmblemBackgroundId, controller or 0)
	if not okId or id == nil then
		log("IDENTITY: card calling card sem id")
		return
	end
	local okName, name = pcall(UIExpression.EmblemBackgroundMaterial, controller or 0, id)
	if not okName or type(name) ~= "string" or name == "" then
		log("IDENTITY: card calling card id=" .. tostring(id) .. " sem material")
		return
	end
	local material = materialOrNil(name)
	if material == nil then
		log("IDENTITY: card calling card id=" .. tostring(id) .. " material " .. name .. " nao registrou")
		return
	end
	log("IDENTITY: card calling card id=" .. tostring(id) .. " material=" .. name)
	local art = LUI.UIImage.new()
	art:setLeftRight(true, false, x, x + w)
	art:setTopBottom(true, false, y, y + h)
	art:setImage(material)
	parent:addElement(art)
end
