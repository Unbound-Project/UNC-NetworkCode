	if isLocal and type(Engine.Exec) == "function" then
		-- O emblema do perfil sai de players\t6r_emblem.dat, lido no primeiro emblemGetProfile da
		-- sessao. Sem este comando a s_emblem fica com o lixo do hunk e o bloco desenha nada.
		pcall(Engine.Exec, controller or 0, "emblemGetProfile")
	end
