-- Review the native settings draft. Only Apply changes commits a decision.
local API = hs.UI
local T = dofile("lib/theme.lua")
local style = dofile("lib/style.lua")
local icons = dofile("lib/menuicons.lua")
local esc = dofile("lib/escape.lua")
local C = T.color
local WINDOW = "KeyDiagnosticsWindow"
local POSITION = "hud.pos." .. WINDOW
local TITLE = "Keybinding diagnostics"
local view = {}
local groups = {
  { kind = "conflict", title = "Shortcut conflicts", color = C.bad, keep = "Keep both" },
  { kind = "missing", title = "Missing actions", color = C.gold, keep = "Leave unbound" },
  { kind = "broken", title = "Broken hotbuttons", color = C.xp, keep = "Keep link" },
}
local byKind = {}
for _, g in ipairs(groups) do byKind[g.kind] = g end

-- Positions on the keyboard use the scan code, independent of the character's key names and modifiers.
local keyboard = {
  { {41,"~"}, {2,"1"}, {3,"2"}, {4,"3"}, {5,"4"}, {6,"5"}, {7,"6"}, {8,"7"}, {9,"8"},
    {10,"9"}, {11,"0"}, {12,"-"}, {13,"="}, {14,"Backspace",2} },
  { {15,"Tab",1.5}, {16,"Q"}, {17,"W"}, {18,"E"}, {19,"R"}, {20,"T"}, {21,"Y"}, {22,"U"}, {23,"I"},
    {24,"O"}, {25,"P"}, {26,"["}, {27,"]"}, {43,"|",1.5} },
  { {58,"Caps",1.75}, {30,"A"}, {31,"S"}, {32,"D"}, {33,"F"}, {34,"G"}, {35,"H"}, {36,"J"}, {37,"K"},
    {38,"L"}, {39,";"}, {40,"'"}, {28,"Enter",2.25} },
  { {42,"Shift",2.25}, {44,"Z"}, {45,"X"}, {46,"C"}, {47,"V"}, {48,"B"}, {49,"N"}, {50,"M"},
    {51,","}, {52,"."}, {53,"/"}, {54,"Shift",2.75} },
  { {29,"Ctrl",1.25}, {219,"Win",1.25}, {56,"Alt",1.25}, {57,"Space",6.25}, {184,"Alt",1.25},
    {220,"Win",1.25}, {221,"Menu",1.25}, {157,"Ctrl",1.25} },
}
local functionKeys = { {1,"Esc",1.5}, {59,"F1"}, {60,"F2"}, {61,"F3"}, {62,"F4"}, {63,"F5"}, {64,"F6"},
  {65,"F7"}, {66,"F8"}, {67,"F9"}, {68,"F10"}, {87,"F11"}, {88,"F12"}, {211,"Del",1.5} }
local numbers, gemIds, slots = {}, {}, {}
for i = 1, 12 do
  numbers[i], gemIds[i], slots[i] = tostring(i), "CSPW_Spell" .. (i - 1), "Slot " .. i
end

local X, Y, W, H, S, fontScale
local function fill(x, y, w, h, c, radius, a)
  ui.DrawRectFilled(X + x*S, Y + y*S, X + (x+w)*S, Y + (y+h)*S, c[1], c[2], c[3], a or 1, (radius or 0)*S)
end
local function rim(x, y, w, h, c, radius, a, weight)
  ui.DrawRect(X + x*S, Y + y*S, X + (x+w)*S, Y + (y+h)*S, c[1], c[2], c[3], a or 1, radius*S, (weight or 1)*S)
end
local function line(x, y, x1, y1, c, weight)
  ui.DrawLine(X + x*S, Y + y*S, X + x1*S, Y + y1*S, c[1], c[2], c[3], 1, (weight or 1.5)*S)
end
local function disc(x, y, radius, c)
  ui.DrawCircleFilled(X + x*S, Y + y*S, radius*S, c[1], c[2], c[3], 1)
end
local function circle(x, y, radius, c)
  ui.DrawCircle(X + x*S, Y + y*S, radius*S, c[1], c[2], c[3], 1, 1.5*S)
end
local function icon(x, y, name, c, size)
  icons.Draw(name, X + x*S, Y + y*S, size*S, c, 1)
end
local function hit(id, x, y, w, h)
  return T.Hit(id, X + x*S, Y + y*S, X + (x+w)*S, Y + (y+h)*S, false)
end
local function width(text, size)
  ui.PushFont(5, size*fontScale)
  local w = ui.CalcTextSize(text)
  ui.PopFont()
  return w/S
end

-- Cache cuts only for labels which need one. Long command names and chords remain readable on hover.
local cuts, font = {}, { 5, 15 }
local function label(x, y, text, color, size, align, room)
  if text == "" then return 0 end
  ui.PushFont(5, size*fontScale)
  local w, h = ui.CalcTextSize(text)
  local full = text
  if room and w > room*S then
    local sizes = cuts[text]
    if not sizes then sizes = {} cuts[text] = sizes end
    local key = size*10000 + math.floor(room*S)
    if not sizes[key] then
      font[2] = size*fontScale
      sizes[key] = T.Fit(text, room*S, font)
    end
    text = sizes[key]
    w = ui.CalcTextSize(text)
  end
  x, y = X + x*S - (align or 0)*w, Y + y*S - h/2
  ui.DrawText(math.floor(x+0.5), math.floor(y+0.5), color[1], color[2], color[3], 1, text)
  ui.PopFont()
  if text ~= full and ui.IsWindowHovered() and ui.IsMouseHoveringRect(x, y, x+w, y+h) then ui.SetTooltip(full) end
  return w/S
end

local function button(id, x, y, w, text, primary, disabled)
  local clicked = hit(id, x, y, w, 34)
  local hover = not disabled and ui.IsItemHovered()
  fill(x, y, w, 34, hover and C.frameHover or C.frame, 6)
  if primary then fill(x, y, w, 34, C.accent, 6, disabled and 0.45 or hover and 0.85 or 1) end
  rim(x, y, w, 34, (hover or primary) and C.accent or C.frameBorder, 6, disabled and 0.4 or 1)
  label(x+w/2, y+17, text, primary and C.onAccent or disabled and C.faint or C.text, 15, 0.5, w-12)
  return clicked and not disabled
end
local function cap(x, y, w, text, c)
  fill(x, y, w, 22, C.frame, 4)
  if c then fill(x, y, w, 22, c, 4, 0.11) end
  rim(x, y, w, 22, c or C.frameBorder, 4, 0.7)
  label(x+w/2, y+11, text, c or C.text, 13, 0.5, w-5)
end
local function arrow(x, y, c)
  line(x-2, y-4, x+2, y, c)
  line(x+2, y, x-2, y+4, c)
end

local revision, selectedId, choice, message, advance
local showSelected, resetChoices, selectedTop, totalHeight
local keyRows, showFunctions = {}, false
local remaining, pending, heading, bar, page, slot, keep, hoverRow, hoverText
local function action(op, i, index)
  if i then message = API.settings.KeyDiagnosticAction(op, i, index, view.revision)
  else message = API.settings.KeyDiagnosticAction(op) end
  if not message and op == "stage" and index >= 0 then advance = selectedId end
  ui.Invalidate()
end
local function selectRow(i)
  if i ~= view.selected then action("select", i, 0) end
end
local function refresh()
  if advance then
    local row = view.rows[view.selected]
    if row and row.id == advance and row.staged >= 0 and view.remaining > 0 then
      for offset = 1, #view.rows-1 do
        local i = (view.selected + offset - 1) % #view.rows + 1
        if view.rows[i].staged < 0 then
          selectRow(i)
          API.settings.KeyDiagnostics(view)
          break
        end
      end
    end
    advance = nil
  end
  if revision == view.revision then return end
  revision = view.revision
  local row = view.rows[view.selected]
  if not row or row.id ~= selectedId then
    selectedId, choice, resetChoices, showSelected = row and row.id, 1, true, true
  end
  remaining = view.remaining == 0 and "Review complete" or view.remaining .. " to review"
  pending = view.pending > 0 and view.pending .. " pending" or ""
  if row then
    choice = math.min(choice, math.max(1, #row.choices))
    heading, keep = row.title, byKind[row.kind].keep
    if row.kind == "conflict" then
      heading = (#row.choices == 2 and "Two actions share " or "Actions share ") .. row.key
      if #row.choices > 2 then keep = "Keep all" end
    elseif row.kind == "broken" then
      bar, page, slot = "Hotbar " .. row.bar, "Page " .. row.page, "Button " .. row.slot
    end
  end

  -- Index the groups and key caps once per revision, not once per painted row.
  for _, g in ipairs(groups) do g.count, g.left = 0, 0 end
  for code in pairs(keyRows) do keyRows[code] = nil end
  for i, item in ipairs(view.rows) do
    local g = byKind[item.kind]
    g.count = g.count + 1
    g[g.count] = i
    if item.staged < 0 then g.left = g.left + 1 end
    local code = item.keyCode
    local previous = keyRows[code]
    if not previous or i == view.selected or
        (previous ~= view.selected and view.rows[previous].staged >= 0 and item.staged < 0) then
      keyRows[code] = i
    end
  end
  showFunctions = false
  for _, key in ipairs(functionKeys) do
    if keyRows[key[1]] then showFunctions = true break end
  end
  totalHeight, selectedTop = 0, nil
  for _, g in ipairs(groups) do
    g.top, g.number = totalHeight, tostring(g.left)
    for i = 1, g.count do
      if g[i] == view.selected then selectedTop = g.top + 24 + (i-1)*37 end
    end
    totalHeight = totalHeight + 34 + g.count*37
  end
  totalHeight = totalHeight - 14
end
local function tone(row)
  return row.staged >= 0 and C.pet or byKind[row.kind].color
end
local function keyRow(keys, y, h)
  local x = 28
  for _, key in ipairs(keys) do
    local code, name, units = key[1], key[2], key[3] or 1
    local w = (W-51)*units/15 - 5
    local i = keyRows[code]
    local row = i and view.rows[i]
    local active = i == view.selected
    local c = row and tone(row)
    if row then
      ui.PushID(code)
      if hit("##key", x, y, w, h) then
        -- A base key may have findings for several chords. Clicking it again cycles through them.
        if active then
          for n = 1, #view.rows-1 do
            local j = (i+n-1) % #view.rows + 1
            if view.rows[j].keyCode == code then selectRow(j) break end
          end
        else selectRow(i) end
      end
      if ui.IsItemHovered() then
        if hoverRow ~= row then hoverRow, hoverText = row, row.key .. "   " .. row.title end
        ui.SetTooltip(hoverText)
      end
      ui.PopID()
      if active then rim(x-2, y-2, w+4, h+4, c, 6, 0.5, 1.6) end
    end
    fill(x, y+2, w, h, c or C.inset, 5, c and 0.55 or 1)
    fill(x, y, w, h, C.frame, 5)
    fill(x, y, w, h, c or C.accent, 5, active and 1 or c and 0.17 or 0.055)
    rim(x, y, w, h, c or C.frameBorder, 5, c and 1 or 0.5)
    if row and row.kind == "missing" and not active and row.staged < 0 then
      for n = 5, w-7, 7 do
        fill(x+n, y, 3, 1, C.inset)
        fill(x+n, y+h-1, 3, 1, C.inset)
      end
    end
    label(x+w/2, y+h/2, name, active and C.onAccent or c or C.muted, i and 15 or units > 1 and 12 or 13, 0.5, w-2)
    x = x + w + 5
  end
end
local function board(height)
  fill(18, 80, W-36, height, C.inset, 8)
  rim(18, 80, W-36, height, C.frameBorder, 8, 0.45)
  local pitch = (height-15)/(showFunctions and 6 or 5)
  local y = 90
  if showFunctions then keyRow(functionKeys, y, pitch-5) y = y+pitch end
  for _, keys in ipairs(keyboard) do
    keyRow(keys, y, pitch-5)
    y = y + pitch
  end
end

local function sectionIcon(x, y, g)
  local c = g.color
  if g.kind == "conflict" then
    line(x-8, y-5, x-4, y-5, c)
    line(x-4, y-5, x+4, y+5, c)
    line(x+4, y+5, x+8, y+5, c)
    line(x-8, y+5, x-4, y+5, c)
    line(x-4, y+5, x-2, y+2, c)
    line(x+2, y-2, x+4, y-5, c)
    arrow(x+6, y+5, c)
    arrow(x+6, y-5, c)
  elseif g.kind == "missing" then
    rim(x-8, y-7, 16, 14, c, 3, 1, 1.5)
    line(x, y-4, x, y+1, c)
    disc(x, y+4, 1, c)
  else
    line(x-7, y-6, x-4, y-3, c)
    line(x+4, y+3, x+7, y+6, c)
    circle(x+4, y-4, 4.5, c)
    circle(x-4, y+4, 4.5, c)
  end
end
local function finding(i, y, w)
  local row = view.rows[i]
  local c = tone(row)
  ui.PushID(i)
  if hit("##finding", 18, y, w, 34) then selectRow(i) end
  if view.selected == i then
    fill(18, y, w, 34, c, 5, 0.12)
    rim(18, y, w, 34, c, 5, 0.6)
    arrow(w+4, y+17, c)
  elseif ui.IsItemHovered() then fill(18, y, w, 34, C.frame, 5) end
  local key = row.key ~= "" and row.key or slots[row.slot] or "-"
  local cw = math.max(35, math.min(88, width(key, 13)+15))
  cap(26, y+6, cw, key, c)
  local reviewed = row.staged >= 0
  label(36+cw, y+17, row.title, reviewed and C.muted or C.text, 15, 0, w-cw-(reviewed and 60 or 42))
  if reviewed then
    line(w-17, y+17, w-13, y+21, c, 2)
    line(w-13, y+21, w-6, y+13, c, 2)
  end
  ui.PopID()
end
local function sidebar(top, w, h)
  ui.SetCursorScreenPos(X + 18*S, Y + top*S)
  if ui.BeginChild("findings", w*S, h*S) then
    local scroll = ui.GetScrollY()/S
    local room = ui.GetContentRegionAvail()/S
    if showSelected and selectedTop then
      local target = math.min(scroll, selectedTop)
      if selectedTop + 34 > scroll + h then target = selectedTop + 34 - h end
      if target ~= scroll then ui.SetScrollY(target*S) end
      showSelected = false
    end
    ui.Dummy(1, totalHeight*S)
    for _, g in ipairs(groups) do
      local y = top + g.top - scroll
      if y >= top-22 and y < top+h then
        sectionIcon(30, y+10, g)
        local len = label(48, y+10, g.title, g.color, 16, 0, room-68)
        if len+77 < room then fill(57+len, y+10, room-68-len, 1, C.separator, 0, 0.22) end
        label(6+room, y+10, g.number, g.color, 15, 0.5)
      end
      local first = math.max(1, 1+math.floor((top-y-24)/37))
      local last = math.min(g.count, math.ceil((top+h-y-24)/37))
      for j = first, last do finding(g[j], y+24+(j-1)*37, room) end
    end
  end
  ui.EndChild()
end

local function binding(x, y, key, conflict)
  if key == "" then label(x, y, "-", C.faint, 14, 0.5) return end
  local w = math.max(32, math.min(68, width(key, 13)+12))
  cap(x-w/2, y-11, w, key, key == conflict and C.bad or nil)
end
local function option(row, i, x, y, w)
  local item = row.choices[i]
  ui.PushID(i)
  if hit("##choice", x, y, w, 45) then
    choice, message = i, nil
    ui.Invalidate()
  end
  local checked = choice == i
  fill(x, y, w, 45, C.inset, 6)
  if checked or ui.IsItemHovered() then fill(x, y, w, 45, C.accent, 6, checked and 0.11 or 0.06) end
  rim(x, y, w, 45, checked and C.accent or C.frameBorder, 6, checked and 1 or 0.48)
  circle(x+18, y+22, 7, checked and C.accent or C.muted)
  if checked then disc(x+18, y+22, 4.5, C.accent) end
  if row.kind == "conflict" then
    local name = icons.Name(item.label) ~= "dot" and item.label or "Actions"
    icon(x+50, y+22, name, i == 1 and C.accent or C.gold, 22)
    label(x+71, y+22, item.label, C.text, 15, 0, w-230)
    binding(x+w-112, y+22, item.primary, row.key)
    binding(x+w-40, y+22, item.alternate, row.key)
  elseif row.kind == "missing" then
    local cw = math.max(68, math.min(w/2, width(item.label, 13)+16))
    cap(x+38, y+11, cw, item.label, C.gold)
    label(x+w-14, y+22, item.detail, C.muted, 14, 1, w-66-cw)
  else
    local from, name, detail = 36, item.label, item.detail
    if gemIds[item.gem] then
      local tex, u0, v0, u1, v1 = API.windows.ChildArt("CastSpellWnd", gemIds[item.gem], "spellicon")
      if type(tex) == "userdata" then
        T.Icon(X + (x+36)*S, Y + (y+8)*S, 29*S, S, tex, u0, v0, u1, v1, C.accent)
      else icon(x+50, y+22, "Spell Gems", C.accent, 23) end
      from, name, detail = 75, item.detail, item.label
    end
    local room = w-from-14
    if width(name, 15) + width(detail, 14) + 14 < room then
      label(x+from, y+22, name, C.text, 15)
      label(x+w-14, y+22, detail, C.muted, 14, 1)
    else
      label(x+from, y+13, name, C.text, 15, 0, room)
      label(x+from, y+32, detail, C.muted, 13, 0, room)
    end
  end
  ui.PopID()
end

local function options(row, x, y, w, h)
  ui.SetCursorScreenPos(X + x*S, Y + y*S)
  if ui.BeginChild("choices", w*S, h*S) then
    if resetChoices then ui.SetScrollY(0) resetChoices = false end
    local scroll = ui.GetScrollY()/S
    local room = ui.GetContentRegionAvail()/S
    local n = #row.choices
    ui.Dummy(1, (n*50-5)*S)
    for i = 1+math.floor(scroll/50), math.min(n, math.ceil((scroll+h)/50)) do
      option(row, i, x, y-scroll+(i-1)*50, room)
    end
  end
  ui.EndChild()
end
local function hotbar(row, x, y, w, c)
  local nextX = x + label(x, y, bar, C.muted, 14, 0, w/3-24)
  arrow(nextX+15, y, C.muted)
  nextX = nextX+30 + label(nextX+30, y, page, C.muted, 14, 0, w/3-24)
  arrow(nextX+15, y, C.muted)
  label(nextX+30, y, slot, c, 14, 0, x+w-nextX-30)
  local pitch = (w+4)/12
  for i = 1, 12 do
    local xx = x+(i-1)*pitch
    local active = i == row.slot
    fill(xx, y+15, pitch-4, 24, active and c or C.inset, 4)
    rim(xx, y+15, pitch-4, 24, active and c or C.frameBorder, 4, active and 1 or 0.5)
    label(xx+(pitch-4)/2, y+27, numbers[i], active and C.onAccent or C.muted, 13, 0.5)
  end
end
local function details(x, y, w, h)
  fill(x, y, w, h, C.titleActive, 8)
  fill(x, y, w, h, C.accent, 8, 0.045)
  rim(x, y, w, h, C.frameBorder, 8, 0.45)
  local row = view.rows[view.selected]
  if not row then
    icon(x+w/2, y+h/2-45, "Keybinding Diagnostics", C.pet, 42)
    label(x+w/2, y+h/2, "No issues to review", C.text, 20, 0.5, w-16)
    label(x+w/2, y+h/2+29, "Rescan to include issues you chose to keep.", C.muted, 15, 0.5, w-16)
    return
  end
  x, w = x+16, w-32
  local c = tone(row)
  local broken, conflict = row.kind == "broken", row.kind == "conflict"
  local badge = conflict and math.min(w*0.35, math.max(46, width(row.key, 16)+16)) or 46
  fill(x, y+19, badge, 46, c, 7, 0.5)
  fill(x, y+17, badge, 45, C.inset, 7)
  fill(x, y+17, badge, 45, c, 7, 0.13)
  rim(x, y+17, badge, 45, c, 7, 0.85)
  if conflict then
    label(x+badge/2, y+39, row.key, c, #row.key == 1 and 24 or 16, 0.5, badge-8)
  else
    icon(x+23, y+39, broken and (row.gem > 0 and "Spell Gems" or "Hotbar Manager") or "Target", c, 29)
  end
  label(x+badge+13, y+27, heading, C.text, 20, 0, w-badge-13)
  label(x+badge+13, y+52, row.reason, C.muted, 15, 0, w-badge-13)
  local bottom = y+h-48
  if broken then hotbar(row, x, y+83, w, c) end
  if row.staged >= 0 then
    local staged = row.choices[row.staged]
    label(x+w/2, bottom-85, "Pending", C.pet, 18, 0.5)
    label(x+w/2, bottom-55, staged and staged.action or keep, C.text, 15, 0.5, w)
    if button("##undo", x+(w-140)/2, bottom, 140, "Review again") then action("stage", view.selected, -1) end
    return
  end
  local item = row.choices[choice]
  if item then
    if broken then
      label(x, y+140, "Replacement options", C.muted, 14)
      options(row, x, y+155, w, bottom-y-162)
    else
      if conflict then
        label(x+10, y+89, "Keep shortcut on", C.muted, 14, 0, w-172)
        label(x+w-112, y+89, "Primary", C.muted, 14, 0.5, 70)
        label(x+w-40, y+89, "Alternate", C.muted, 14, 0.5, 78)
      else label(x+10, y+89, "Available shortcuts", C.muted, 14) end
      options(row, x, y+105, w, bottom-y-148)
      item = row.choices[choice]
      label(x, bottom-23, item.hint, C.muted, 15, 0, w)
    end
    item = row.choices[choice]
    local text = item.action
    if width(text, 15) > w-156 then
      text = conflict and "Keep on selected action" or broken and "Link selected action" or "Assign shortcut"
    end
    local space = math.min(w-142, math.max(138, width(text, 15)+26))
    if button("##fix", x+w-space, bottom, space, text, true) then action("stage", view.selected, choice) end
    if ui.IsItemHovered() then
      if item.action ~= text then ui.SetTooltip(item.action)
      elseif broken and item.hint ~= "" then ui.SetTooltip(item.hint) end
    end
  else
    local why = broken and "Unlock this hotbar to change the button." or "Assign a key in Options > Controls."
    label(x+w/2, bottom-65, why, C.muted, 15, 0.5, w)
  end
  if button("##keep", x, bottom, 130, keep) then action("stage", view.selected, 0) end
end

local dragX, dragY
local function header()
  fill(0, 0, W, 65, C.titleActive, 9)
  fill(0, 51, W, 14, C.titleActive)
  fill(0, 0, W, 65, C.accent, 9, 0.065)
  fill(0, 64, W, 1, C.frameBorder, 0, 0.45)
  rim(19, 15, 36, 36, C.accent, 9, 0.48)
  icon(37, 33, "Keybinding Diagnostics", C.accent, 26)
  label(68, 18, "Options  >  Controls", C.muted, 13)
  label(68, 42, TITLE, C.text, 22, 0, W-232)
  hit("##drag", 1, 1, W-162, 63)
  if ui.IsItemActive() then
    local mx, my = ui.GetMousePos()
    if not dragX then dragX, dragY = mx-X, my-Y end
    if ui.IsMouseDragging(ui.Mouse.Left) then
      ui.SetSetting(POSITION, string.format("%d,%d", math.floor(mx-dragX), math.floor(my-dragY)))
    end
  else dragX = nil end
  if button("##rescan", W-153, 16, 92, "Rescan", false, view.pending > 0) then action("rescan") end
  if ui.IsItemHovered() then
    ui.SetTooltip(view.pending > 0 and "Apply or revert pending changes first." or "Check again, including issues you chose to keep.")
  end
  local close = hit("##close", W-48, 16, 32, 34)
  local c = ui.IsItemHovered() and C.text or C.muted
  if ui.IsItemHovered() then ui.SetTooltip(view.pending > 0 and "Close and discard pending changes" or "Close") end
  line(W-38, 27, W-26, 39, c, 1.9)
  line(W-38, 39, W-26, 27, c, 1.9)
  return close
end

local function footer()
  fill(0, H-56, W, 56, C.titleActive, 9)
  fill(0, H-56, W, 15, C.titleActive)
  fill(0, H-56, W, 56, C.accent, 9, 0.065)
  fill(0, H-56, W, 1, C.frameBorder, 0, 0.45)
  local y = H-28
  if message then
    label(18, y, message, C.bad, 15, 0, W-282)
  else
    icon(28, y, "Change Appearance", C.muted, 18)
    local room = W-312-width(remaining, 15)-width(pending, 14)
    local n = label(46, y, view.character, C.text, 15, 0, math.max(34, room-40))
    disc(58+n, y, 1.5, C.muted)
    n = n + label(71+n, y, remaining, C.muted, 15)
    label(91+n, y, pending, C.accent, 14, 0, W-346-n)
  end
  if button("##revert", W-247, H-45, 84, "Revert", false, view.pending == 0) then action("revert") end
  if button("##apply", W-153, H-45, 135, "Apply changes", true, view.pending == 0) then action("apply") end
end

local flags = ui.WindowFlags.NoDecoration | ui.WindowFlags.NoBackground | ui.WindowFlags.NoMove
    | ui.WindowFlags.NoSavedSettings | ui.WindowFlags.NoScrollWithMouse
local lastScale, lastFont, lastText, lastWidth
ui.window(TITLE, function()
  if not API.session.InGame() or not API.windows.Shown(WINDOW) then
    if revision then
      view, cuts, hoverRow, hoverText = {}, {}, nil, nil
      revision, selectedId, advance, message, dragX = nil, nil, nil, nil, nil
    end
    return
  end
  local io = ui.GetIO()
  -- On a small screen retire the map first, keeping both lists and the action buttons usable.
  S = math.min(io.uiScale, io.width/620, io.height/464)
  fontScale = S/io.uiScale
  W, H = math.min(742, io.width/S-12), math.min(650, io.height/S-12)
  local savedX, savedY = (T.Setting(POSITION) or ""):match("^(-?%d+),(-?%d+)$")
  X = math.floor(math.max(0, math.min(tonumber(savedX) or (io.width-W*S)/2, io.width-W*S)))
  Y = math.floor(math.max(0, math.min(tonumber(savedY) or io.height*0.06, io.height-H*S)))
  if S ~= lastScale or W ~= lastWidth or io.fontRevision ~= lastFont or io.textScale ~= lastText then
    cuts = {}
    lastScale, lastWidth, lastFont, lastText = S, W, io.fontRevision, io.textScale
  end
  ui.SetNextWindowPos(X-1, Y-1, ui.Cond.Always)
  ui.SetNextWindowSize(W*S+2, H*S+2, ui.Cond.Always)
  style.Push()
  ui.PushStyleVar(ui.StyleVar.WindowPadding, 0, 0)
  local visible = ui.Begin("Keybinding diagnostics###modern.KeyDiagnosticsWindow", nil, flags)
  if visible and API.settings.KeyDiagnostics(view) then
    refresh()
    byKind.broken.color = C.ink[1] == 0 and C.heading or C.xp
    fill(0, 0, W, H, C.window, 10)
    fill(0, 0, W, H, C.accent, 10, 0.055)
    local close = esc.Frame(WINDOW)
    if header() or close then API.windows.Show(WINDOW, false) end
    local top = 80
    if H >= 616 then
      local height = math.min(174, H-460)
      board(height)
      top = top + height + 16
    end
    local side = math.max(206, W-466)
    local h = H-top-70
    sidebar(top, side, h)
    details(side+36, top, W-side-54, h)
    footer()
    rim(0, 0, W, H, C.frameBorder, 10, 0.67)
  end
  ui.End()
  ui.PopStyleVar()
  style.Pop()
end)
