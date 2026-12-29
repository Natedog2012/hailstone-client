-- Chat frames keep their own fade settings, just like their position and lock, whichever tab is up.
local Fade = dofile("lib/idle_fade.lua")
local frames = {}
local ranges = {
  { key = "fadeOpacity", label = "Idle opacity (%)", max = 100 },
  { key = "fadeDelay", label = "Stay visible (ms)", max = 30000 },
  { key = "fadeDuration", label = "Fade duration (ms)", max = 3000 },
}
for _, field in ipairs(ranges) do field.id = "##" .. field.key end

return function(slot)
  local c = frames[slot]
  if not c then
    c = Fade.frame("Chat" .. slot)
    c.ranges = ranges
    frames[slot] = c
  end
  return c:read()
end
