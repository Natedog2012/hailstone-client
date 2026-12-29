-- Chat frames keep their own fade settings, just like their position and lock, whichever tab is up.
local frames = {}
local ranges = {
  { key = "fadeOpacity", label = "Idle opacity (%)", default = 20, max = 100 },
  { key = "fadeDelay", label = "Stay visible (ms)", default = 3000, max = 30000 },
  { key = "fadeDuration", label = "Fade duration (ms)", default = 500, max = 3000 },
}
for _, field in ipairs(ranges) do field.id = "##" .. field.key end

return function(slot)
  local c = frames[slot]
  if not c then
    c = { keys = { fade = "hud.idleFade.Chat" .. slot }, ranges = ranges, revision = -1 }
    frames[slot] = c
  end
  local revision, owner = ui.StateRevision(true)
  if c.revision == revision and c.owner == owner then return c end
  c.revision, c.owner = revision, owner
  local keys = c.keys
  c.fade = ui.GetSetting(keys.fade) == "1"
  if not c.fade then return c end
  if not keys.fadeHover then
    for _, field in ipairs({ "fadeHover", "fadeChange", "fadeCombat", "fadeTarget", "fadePet" }) do
      keys[field] = "hud." .. field .. ".Chat" .. slot
    end
    for _, field in ipairs(ranges) do keys[field.key] = "hud." .. field.key .. ".Chat" .. slot end
  end
  c.fadeHover = ui.GetSetting(keys.fadeHover) ~= "0"
  c.fadeChange = ui.GetSetting(keys.fadeChange) ~= "0"
  c.fadeCombat = ui.GetSetting(keys.fadeCombat) == "1"
  c.fadeTarget = ui.GetSetting(keys.fadeTarget) == "1"
  c.fadePet = ui.GetSetting(keys.fadePet) == "1"
  for _, field in ipairs(ranges) do
    local value = math.tointeger(ui.GetSetting(keys[field.key]))
    c[field.key] = math.max(0, math.min(field.max, value or field.default))
  end
  return c
end
