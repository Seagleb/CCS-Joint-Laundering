-- Cash Cleaner Co-op: loads the native part and runs it once per frame.
local here = CCSCOOP_DIR or debug.getinfo(1, "S").source:gsub("^@", ""):gsub("\\", "/"):match("^(.*)/[^/]*$")
local DLL = CCSCOOP_DLL or (here .. "/../native/ccscoop.dll")          -- not in a folder "dlls": UE4SS would take that for a C++ mod
if CCSCOOP and CCSCOOP.stop then CCSCOOP.stop() end          -- reloading during development

local M = {}                                                   -- becomes CCSCOOP only when everything works
for _, n in ipairs { "init", "tick", "host", "join", "leave", "status", "notice", "unload", "debug",
    "steam", "friends", "join_steam", "invite", "players", "kick", "option", "at_menu" } do
    local f, err = package.loadlib(DLL, "coop_" .. n)
    if not f then print("[CashCleanerCoop] cannot load " .. n .. ": " .. tostring(err) .. "\n") return end
    M[n] = f
end
local ok, err = M.init()
if not ok then print("[CashCleanerCoop] could not start: " .. tostring(err) .. "\n") return end
function M.stop() M.unload() CCSCOOP = nil end
CCSCOOP = M

LoopInGameThreadAfterFrames(1, function()
    if CCSCOOP ~= M then return true end
    M.tick()
end)
print("[CashCleanerCoop] ready\n")
