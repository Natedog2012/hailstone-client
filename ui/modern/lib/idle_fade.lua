-- Managed HUD elements share settings, never timers. The native renderers read
-- these same per-character keys in UiHost::global_idle_fade.
if modernIdleFade then return modernIdleFade end
local Fade = {
  modes = { "Use global", "Custom", "Off" },
  fields = {
    { "fade", false }, { "fadeOpacity", 20, 0, 100 }, { "fadeDelay", 3000, 0, 30000 },
    { "fadeHover", true }, { "fadeChange", true }, { "fadeDuration", 500, 0, 3000 },
    { "fadeCombat", false }, { "fadeTarget", false }, { "fadePet", false },
  },
  keys = {},
}
for _, field in ipairs(Fade.fields) do Fade.keys[field[1]] = "hud.idleFade." .. field[1] end

local global = { uiGlobal = true }
local lastRevision, lastOwner
function Fade.global()
  local revision, owner = ui.StateRevision(true)
  if revision == lastRevision and owner == lastOwner then return global end
  lastRevision, lastOwner = revision, owner
  for _, field in ipairs(Fade.fields) do
    local key, default, low, high = table.unpack(field)
    local raw = ui.GetSetting(Fade.keys[key])
    if low then
      global[key] = math.max(low, math.min(high, math.tointeger(raw) or default))
    elseif default then global[key] = raw ~= "0"
    else global[key] = raw == "1" end
  end
  return global
end

-- An absent parent means the UI default. False is a disabled intermediate
-- level, so bars following it cannot fall through to an enabled UI default.
function Fade.resolve(config, parent, legacy)
  local mode = config and config.fadeMode
  if mode == "Off" then return nil end
  if mode == "Custom" or (not mode and config and config.fade) then return config end
  if legacy then return nil end
  if parent ~= nil then return parent or nil end
  local defaults = Fade.global()
  return defaults.fade and defaults or nil
end

modernIdleFade = Fade
return Fade
