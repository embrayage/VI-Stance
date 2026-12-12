-- VI-Stance dedicated UI. Uses ONLY the official VISE Luau APIs.
-- Installed as a template; the C++ backend fills its own read-only snapshot
-- address/session at startup. No VISE core/menu binary is patched or replaced.
local ADDRESS = "@STANCE_ADDRESS@"
local SESSION = "@STANCE_SESSION@"
local visible = false
local selected = 1
local confirmDelete = false
local nextId = 0
local pending = {}
local dirty = false
local localMessage = ""
local clock = 0
local repeats = {}
local reportedVisible = nil
local lastHeartbeat = -1
local lastRenderAt = -10
local state = { online = false, selected = false, loaded = false, applied = false,
    values = {0, 0, 0, 100, 100, 0, 0, 0, 100, 100}, generation = "0000000000000000", ack = 0,
    plate = "", model = "", feedback = "Waiting for VI-Stance" }

local rows = {
    {label = "Front ride height", key = "front_height", camber = false},
    {label = "Front camber", key = "front_camber", camber = true},
    {label = "Front track", key = "front_width", camber = false},
    {label = "Front diameter", key = "front_diameter", percent = true},
    {label = "Front wheel width", key = "front_wheel_width", percent = true},
    {label = "Rear ride height", key = "rear_height", camber = false},
    {label = "Rear camber", key = "rear_camber", camber = true},
    {label = "Rear track", key = "rear_width", camber = false},
    {label = "Rear diameter", key = "rear_diameter", percent = true},
    {label = "Rear wheel width", key = "rear_wheel_width", percent = true},
}
local actions = {
    {label = "Save profile", command = "save"},
    {label = "Reload profile", command = "load"},
    {label = "Reset all", command = "reset"},
    {label = "Delete profile", command = "erase"},
}
local selectable = #rows + #actions

local function textAt(bytes, offset, length)
    return (string.gsub(buffer.readstring(bytes, offset, length), "%z.*", ""))
end

local function snapshot()
    local bytes = vise.memory.read(ADDRESS, 256)
    if not bytes then return nil end
    local revision = buffer.readu32(bytes, 0)
    if revision % 2 ~= 0 or buffer.readu32(bytes, 4) ~= 0x56535436
        or buffer.readu32(bytes, 8) ~= 2 or textAt(bytes, 52, 16) ~= SESSION then
        return nil
    end
    local after = vise.memory.read(ADDRESS, 4)
    if not after or buffer.readu32(after, 0) ~= revision then return nil end
    local flags = buffer.readu32(bytes, 12)
    local old = {}
    for i = 1, 6 do old[i] = buffer.readi32(bytes, 20 + (i - 1) * 4) end
    local values = {old[1], old[2], old[3], buffer.readi32(bytes, 224), buffer.readi32(bytes, 228),
        old[4], old[5], old[6], buffer.readi32(bytes, 232), buffer.readi32(bytes, 236)}
    return {
        online = bit32.band(flags, 1) ~= 0,
        selected = bit32.band(flags, 2) ~= 0,
        loaded = bit32.band(flags, 4) ~= 0,
        applied = bit32.band(flags, 8) ~= 0,
        input_locked = bit32.band(flags, 16) ~= 0,
        ack = buffer.readu32(bytes, 16), values = values,
        generation = string.format("%08x%08x", buffer.readu32(bytes, 48), buffer.readu32(bytes, 44)),
        plate = textAt(bytes, 68, 9), model = textAt(bytes, 80, 16),
        feedback = textAt(bytes, 96, 128),
    }
end

-- Restore only unacknowledged requests from THIS backend session after a UI
-- hot reload. Old game sessions and old car selections cannot be replayed.
local stored = vise.storage.get("commands")
if type(stored) == "table" then
    for _, request in ipairs(stored) do
        if type(request) == "table" and request.session == SESSION and type(request.id) == "number" then
            nextId = math.max(nextId, request.id)
            if #pending < 32 then table.insert(pending, request) end
        end
    end
end

local function enqueue(command)
    if not state.online or not state.selected or not state.loaded then
        localMessage = "Enter a supported four-wheel car first."
        return
    end
    if #pending >= 32 then localMessage = "Waiting for pending changes..." return end
    nextId = math.max(nextId, state.ack) + 1
    table.insert(pending, {id = nextId, session = SESSION, generation = state.generation, command = command})
    dirty = true
    localMessage = ""
end

local function reportVisibility(open)
    if not state.online then return end
    if #pending >= 32 then return end -- backend lease expires if delivery stops
    nextId = math.max(nextId, state.ack) + 1
    table.insert(pending, {id = nextId, session = SESSION, generation = state.generation,
        command = open and "ui_open" or "ui_close"})
    dirty = true
    reportedVisible = open
    lastHeartbeat = clock
end

local function pendingEdits()
    for _, request in ipairs(pending) do
        if request.command ~= "ui_open" and request.command ~= "ui_close" then return true end
    end
    return false
end

local function action(index)
    if index == 4 and not confirmDelete then
        confirmDelete = true
        localMessage = "Press Delete profile again to confirm."
        return
    end
    enqueue(actions[index].command)
    confirmDelete = false
end

local function repeatInput(key, pad)
    local down = vise.input.is_down(key) or (pad and vise.input.pad_is_down(pad))
    local entry = repeats[key]
    if not down then repeats[key] = nil return false end
    if not entry then repeats[key] = {next = clock + 0.35} return true end
    if clock >= entry.next then entry.next = clock + 0.09 return true end
    return false
end

vise.on_tick(function(dt)
    clock += math.clamp(dt or 0, 0, 1)
    local latest = snapshot()
    if latest then
        if latest.generation ~= state.generation then confirmDelete = false end
        state = latest
        nextId = math.max(nextId, state.ack)
        local remaining = {}
        for _, request in ipairs(pending) do
            if request.id > state.ack then table.insert(remaining, request) end
        end
        if #remaining ~= #pending then pending = remaining dirty = true end
    else
        state.online = false
    end
    if visible and reportedVisible == nil then lastRenderAt = clock end
    if visible and clock - lastRenderAt > 0.75 then
        visible = false
        confirmDelete = false
        localMessage = "Panel rendering stopped; game input released."
    end
    if vise.input.just_pressed("F6") then
        visible = not visible
        if visible then lastRenderAt = clock end
        confirmDelete = false
        repeats = {}
    end
    if visible then
        if vise.input.just_pressed("ESCAPE") or vise.input.pad_just_pressed("B") then
            visible = false
            confirmDelete = false
        else
            if repeatInput("UP", "DPAD_UP") then selected = (selected + selectable - 2) % selectable + 1 confirmDelete = false end
            if repeatInput("DOWN", "DPAD_DOWN") then selected = selected % selectable + 1 confirmDelete = false end
            if selected <= #rows then
                if repeatInput("LEFT", "DPAD_LEFT") then enqueue(rows[selected].key .. "_down") end
                if repeatInput("RIGHT", "DPAD_RIGHT") then enqueue(rows[selected].key .. "_up") end
            end
            if vise.input.just_pressed("ENTER") or vise.input.pad_just_pressed("A") then
                if selected <= #rows then enqueue(rows[selected].key .. "_reset") else action(selected - #rows) end
            end
            if vise.input.is_down("CTRL") and vise.input.just_pressed("S") then enqueue("save") end
        end
    end
    -- A short renewable lease releases gameplay even if this script crashes,
    -- hot-reloads, or stops getting ticks. Control reports are not car edits.
    if visible ~= reportedVisible or (visible and clock - lastHeartbeat >= 0.25) then
        reportVisibility(visible)
    end
    -- Render callbacks only enqueue. Disk persistence is event-driven on the
    -- script tick, never per rendered frame, and never writes vehicle profiles.
    if dirty then
        local ok = vise.storage.set("commands", #pending > 0 and pending or nil)
        if ok then dirty = false else localMessage = "Could not send changes; retrying." end
    end
end)

local function rowText(index, row, value)
    local label = (selected == index and "> " or "  ") .. row.label
    local ok, left = pcall(vise.ui.measure_text, label)
    local okValue, right = pcall(vise.ui.measure_text, value)
    local okSpace, space = pcall(vise.ui.measure_text, " ")
    if ok and okValue and okSpace and space > 0 then
        return label .. string.rep(" ", math.clamp(math.floor((220 - left - right) / space), 1, 80)) .. value
    end
    return string.format("%s %-18s %8s", selected == index and ">" or " ", row.label, value)
end

vise.ui.on_hud(function()
    if not visible then return end
    vise.ui.push_color("window_bg", 0.035, 0.055, 0.09, 0.97)
    vise.ui.push_color("title_bg", 0.06, 0.19, 0.30, 1)
    vise.ui.push_color("border", 0.14, 0.64, 0.83, 0.9)
    vise.ui.push_color("button", 0.08, 0.19, 0.27, 1)
    vise.ui.push_color("button_hover", 0.12, 0.42, 0.58, 1)
    vise.ui.window("VI-Stance 0.7.1-alpha.1", function()
        if not state.online then vise.ui.text("VI-Stance is not ready.")
        elseif not state.selected then vise.ui.text("Enter a supported four-wheel car.")
        else
            vise.ui.text("Vehicle: " .. state.plate)
            vise.ui.text(state.applied and "Settings applied" or "Waiting for vehicle geometry...")
        end
        if state.online then vise.ui.text(state.input_locked and "Game input locked" or "Acquiring game input...") end
        vise.ui.separator()
        for i, row in ipairs(rows) do
            if i == 1 then vise.ui.text("FRONT") elseif i == 6 then vise.ui.separator() vise.ui.text("REAR") end
            local value = "--"
            if state.selected then
                value = row.percent and string.format("%d%%", state.values[i]) or
                    row.camber and string.format("%.1f deg", state.values[i] / 10) or string.format("%d mm", state.values[i])
            end
            vise.ui.push_color("text", selected == i and 0.35 or 0.90, selected == i and 0.87 or 0.93, 1, 1)
            vise.ui.text(rowText(i, row, value))
            vise.ui.same_line()
            if vise.ui.button("RESET##" .. row.key) then enqueue(row.key .. "_reset") end
            vise.ui.same_line()
            if vise.ui.button("-##" .. row.key) then enqueue(row.key .. "_down") end
            vise.ui.same_line()
            if vise.ui.button("+##" .. row.key) then enqueue(row.key .. "_up") end
            vise.ui.pop_color(1)
        end
        vise.ui.separator()
        for i, item in ipairs(actions) do
            local label = item.label
            if i == 4 and confirmDelete then label = "Confirm deletion" end
            if selected == i + #rows then label = "> " .. label end
            if vise.ui.button(label .. "##action" .. tostring(i)) then action(i) end
            if i < #actions then vise.ui.same_line() end
        end
        if localMessage ~= "" then vise.ui.text(localMessage)
        elseif pendingEdits() then vise.ui.text("Applying changes...")
        elseif state.feedback ~= "" then vise.ui.text(state.feedback) end
        vise.ui.separator()
        vise.ui.text("F6: close  |  Up/Down: select  |  Left/Right: adjust")
        vise.ui.text("Enter/A: RESET or selected action  |  Ctrl+S: save")
        vise.ui.text("Height/track: -200 to +200 mm, step 5 mm | Camber: 0.1 deg")
        vise.ui.text("Diameter: 75-120% | Wheel width: 75-150% | step 1%, RESET 100%")
        vise.ui.text("Wheel size: tire + rim. Ride height remains a separate setting.")
        if vise.ui.button("Close##stance") then visible = false confirmDelete = false end
    end, {x = 40, y = 110, w = 640, h = 0, auto_resize = true, no_resize = true})
    vise.ui.pop_color(5)
    lastRenderAt = clock
end)

vise.on_unload(function()
    visible = false
    reportVisibility(false)
    -- Unload handlers may persist cleanup through the official storage API.
    if dirty then pcall(vise.storage.set, "commands", pending) end
end)
