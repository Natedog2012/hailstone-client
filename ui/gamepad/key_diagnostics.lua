-- Step through findings with the shoulder buttons. Applying the draft is a separate action.
local API = hs.UI
local W = dofile("lib/window.lua")
local T, pad = W.T, W.pad
local C, px = T.C, T.px
local WINDOW = "KeyDiagnosticsWindow"
local TITLE = "Keybinding diagnostics"
local window = {
  w = 1140, h = 860, title = TITLE, alwaysFocus = true,
  hints = { { "a", "Choose" }, { "lb", "Previous" }, { "rb", "Next" }, { "b", "Close" } },
}
local primary = { primary = true }
local categories = { conflict = "Shortcut conflict", missing = "Missing action", broken = "Broken hotbutton" }
local keepLabels = { conflict = "Keep both", missing = "Leave unbound", broken = "Keep link" }
local view, choices, details = {}, { offset = 0, selected = 1 }, {}
local revision, row, message, category, title, keep

local function refresh()
  if revision == view.revision then return end
  revision, row = view.revision, view.rows[view.selected]
  window.subtitle = view.character .. "     " .. view.remaining .. " to review     " .. view.pending .. " pending"
  choices.offset, choices.selected = 0, 1
  if not row then return end
  category = categories[row.kind] .. "     " .. view.selected .. " of " .. #view.rows
  title = row.title
  if row.kind == "broken" then
    title = title .. "    /    Hotbar " .. row.bar .. "    Page " .. row.page .. "    Button " .. row.slot
  elseif row.key ~= "" then title = row.key .. "    /    " .. title end
  keep = row.kind == "conflict" and #row.choices > 2 and "Keep all" or keepLabels[row.kind]
  for i, item in ipairs(row.choices) do
    if row.kind == "conflict" then
      details[i] = "Primary   " .. (item.primary ~= "" and item.primary or "-")
          .. "      Alternate   " .. (item.alternate ~= "" and item.alternate or "-")
    else details[i] = item.detail end
  end
end

local function selectFinding(delta)
  if #view.rows < 2 then return end
  local i = (view.selected+delta-1) % #view.rows + 1
  message = API.settings.KeyDiagnosticAction("select", i, 0, view.revision)
end
local function stage(index)
  message = API.settings.KeyDiagnosticAction("stage", view.selected, index, view.revision)
end
local function drawChoice(i, x, y, x1, y1)
  x, x1 = x+px(18), x1-px(18)
  local mid = (y+y1)/2
  T.textIn(x, y, x1, mid, row.choices[i].label, choices.selected == i and C.accent or C.text)
  T.font(18)
  T.textIn(x, mid, x1, y1, details[i], C.dim)
  T.unfont()
end
local function choose(i)
  choices.selected, message = i, nil
  ui.Invalidate()
end
local function button(id, text, x, y, w, highlight, disabled)
  ui.SetCursorScreenPos(x, y)
  return T.button(id, text, w, px(56), highlight and primary or nil, pad, disabled)
end
local function review(x, y, right, bottom, w)
  local gap, nav = px(14), px(154)
  local previous = button("##previous", "Previous", x, y, nav, false, #view.rows < 2)
  local nextRow = button("##next", "Next", right-nav, y, nav, false, #view.rows < 2)
  if previous or W.pressed("lb") then selectFinding(-1)
  elseif nextRow or W.pressed("rb") then selectFinding(1) end
  T.textIn(x+nav+gap, y, right-nav-gap, y+px(56), category, C.accent, 0.5)
  T.font(26)
  T.textIn(x, y+px(64), right, y+px(103), title, C.text)
  T.unfont()
  T.textIn(x, y+px(103), right, y+px(136), row.reason, C.dim)
  local top, buttons = y+px(151), bottom-px(138)
  if row.staged >= 0 then
    local item = row.choices[row.staged]
    T.textIn(x, top, right, buttons, item and item.action or keep, C.accent, 0.5)
    if button("##undo", "Review again", x, buttons, w) then stage(-1) end
    return
  end
  local left = px(262)
  if #row.choices > 0 then
    local visible = math.max(1, math.floor((buttons-top-px(40))/px(84)))
    ui.SetCursorScreenPos(x, top)
    W.list("choices", choices, #row.choices, visible, 74, w, drawChoice, choose)
    local item = row.choices[choices.selected]
    T.font(19)
    T.textIn(x, buttons-px(42), right, buttons, item.hint, C.dim)
    T.unfont()
    if button("##stage", item.action, x+left+gap, buttons, w-left-gap, true) then stage(choices.selected) end
  else
    local why = row.kind == "broken" and "Unlock the hotbar to change the button." or "Assign a key in Options > Controls."
    T.textIn(x, top, right, buttons, why, C.dim, 0.5)
  end
  if button("##keep", keep, x, buttons, left) then stage(0) end
end

ui.window(TITLE, function()
  if not W.shown(WINDOW) or not API.settings.KeyDiagnostics(view) then
    if revision then revision, message, view, row, details = nil, nil, {}, nil, {} end
    return
  end
  refresh()
  if W.begin(TITLE, window) then
    local x, y, right, bottom, w = W.area()
    if row then review(x, y, right, bottom, w)
    else T.textIn(x, y, right, bottom-px(80), "No issues to review", C.accent, 0.5) end
    local gap, bw = px(14), (w-2*px(14))/3
    local by = bottom-px(56)
    if button("##rescan", "Rescan", x, by, bw, false, view.pending > 0) then
      message = API.settings.KeyDiagnosticAction("rescan")
    end
    if button("##revert", "Revert", x+bw+gap, by, bw, false, view.pending == 0) then
      message = API.settings.KeyDiagnosticAction("revert")
    end
    if button("##apply", "Apply changes", right-bw, by, bw, true, view.pending == 0) then
      message = API.settings.KeyDiagnosticAction("apply")
    end
    if message then
      T.rect(x, y+px(102), right, y+px(139), C.window, 1)
      T.textIn(x, y+px(102), right, y+px(139), message, C.accent, 0.5)
    end
  end
  if W.finish() then API.windows.Show(WINDOW, false) end
end)
