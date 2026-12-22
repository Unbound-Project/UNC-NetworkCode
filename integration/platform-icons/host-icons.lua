-- The directory's legacy "nx" can mean either Android or Switch.
-- Only map unambiguous host IDs. Never turn arbitrary host text into a font token.
IX.hostIcons = {
    pc="pc", switch="nx", nx2="nx2", android="apk", apk="apk", wiiu="wiiu",
    xbox="xbox", x360="x360", ps3="ps3", vita="vita", ios="ios",
    mac="macos", macos="macos", linux="linux", lin="linux", lhh="linux_handheld"
}
function IX.hostPrefix(s)
    local key = IX.hostIcons[string.lower(s.plat or "")]
    return key and ("^Bunc_" .. key .. "^ ") or ""
end
