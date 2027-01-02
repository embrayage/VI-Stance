-- VI-Stance dedicated UI. Uses ONLY the official VISE Luau APIs.
-- Installed as a template; the C++ backend fills its own read-only snapshot
-- address/session at startup. No VISE core/menu binary is patched or replaced.
-- Native game HUD fallback for VISE frame generation safe mode.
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
    name = "", model = "", feedback = "Waiting for VI-Stance" }

-- Independent pointer controls use official draw primitives. VISE's hidden
-- HUD does not receive ImGui mouse-button events; never change its shared
-- bridge or open the trainer just to make this separate panel clickable.
local nativeUI = vise.ui
local drawPanel, gameHUD
local lastHudAt, useGame, announced = -10, false, false
local tryAtlas=false
local lastPointerMode=nil
local panel = vise.ui
local pointerReady = false
local function pointerMode()
    local p=state.pointer
    -- Bit 0 describes full input filtering (including XInput). LMB may
    -- have only bit 1: a valid foreground client and mouse coordinates.
    -- Drawing and hit testing do not depend on a gamepad import.
    return p and (bit32.band(p.flags,1)~=0 or
        (bit32.band(p.flags,2)~=0 and p.width>0 and p.height>0))
end
local carRows = {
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
for i,row in ipairs(carRows) do row.valueIndex=i end
local bikeRows = {carRows[1],carRows[4],carRows[5],carRows[6],carRows[9],carRows[10]}
local rows = carRows
local profileActions = {
    {label = "Save profile", command = "save"},
    {label = "Reload profile", command = "load"},
    {label = "Reset all", command = "reset"},
    {label = "Delete profile", command = "erase"},
}
local carActions = table.clone(profileActions)
table.insert(carActions, {label = "Drift mode", command = "drift_steering"})
local driftActions = table.clone(carActions)
table.insert(driftActions, {label = "Front peak grip", key = "front_grip", axle = 1})
table.insert(driftActions, {label = "Rear peak grip", key = "rear_grip", axle = 2})
local shopAction = {label = "Shop access", command = "shop"}
for _, list in ipairs({profileActions,carActions,driftActions}) do table.insert(list,shopAction) end
local suvAction = {label = "Patriot SUV tags", command = "shop_suv"}
local suvActions = {}
for _, list in ipairs({carActions,driftActions}) do
    local copy = table.clone(list)
    table.insert(copy, suvAction)
    suvActions[list] = copy
end
local shopStatus = {
    "Take the driver seat", "No PV or paint block detected", "PV block cleared",
    "Paint block cleared", "PV and paint blocks cleared", "Vehicle data unavailable",
}
local actions = carActions
local staticActions = {
    "air_apply_1", "air_save_1", "air_bind_1", "air_unbind_1",
    "air_apply_2", "air_save_2", "air_bind_2", "air_unbind_2",
    "air_apply_3", "air_save_3", "air_bind_3", "air_unbind_3",
    "air_mode_airfit", "air_mode_static",
}
local airfitActions = table.clone(staticActions)
for _, command in ipairs({
    "air_auto", "air_moving", "air_stopped", "air_parked", "air_order_front", "air_order_rear", "air_order_all",
    "air_faster", "air_slower",
}) do
    table.insert(airfitActions,command)
end
local airActions = airfitActions
local selectable = #rows + #actions + #airActions
local function moveSelection(step)
    selected = (selected - 1 + step) % selectable + 1
    confirmDelete = false
end

local function textAt(bytes, offset, length)
    return (string.gsub(buffer.readstring(bytes, offset, length), "%z.*", ""))
end

local function snapshot()
    local bytes = vise.memory.read(ADDRESS, 512)
    if not bytes then return nil end
    local revision = buffer.readu32(bytes, 0)
    if revision % 2 ~= 0 or buffer.readu32(bytes, 4) ~= 0x56535436
        or buffer.readu32(bytes, 8) ~= 4 or textAt(bytes, 52, 16) ~= SESSION then
        return nil
    end
    local after = vise.memory.read(ADDRESS, 4)
    if not after or buffer.readu32(after, 0) ~= revision then return nil end
    local flags = buffer.readu32(bytes, 12)
    local old = {}
    for i = 1, 6 do old[i] = buffer.readi32(bytes, 20 + (i - 1) * 4) end
    local values = {old[1], old[2], old[3], buffer.readi32(bytes, 224), buffer.readi32(bytes, 228),
        old[4], old[5], old[6], buffer.readi32(bytes, 232), buffer.readi32(bytes, 236)}
    local airFlags = buffer.readu32(bytes, 256)
    local air = {automatic = bit32.band(airFlags, 1) ~= 0,
        staticSlot = buffer.readi32(bytes, 440), rigid = bit32.band(airFlags, 16) ~= 0,
        transition = bit32.band(airFlags, 4) ~= 0, manual = bit32.band(airFlags, 8) ~= 0,
        order = buffer.readi32(bytes, 260),
        duration = buffer.readi32(bytes, 264), moving = buffer.readi32(bytes, 268), stopped = buffer.readi32(bytes, 272),
        active = buffer.readi32(bytes, 276), mask = buffer.readu32(bytes, 280), capture = buffer.readi32(bytes, 284),
        progress = buffer.readi32(bytes, 288), speed = buffer.readi32(bytes, 292), parked = buffer.readi32(bytes, 432), motion = buffer.readi32(bytes, 436), binds = {}, presets = {}}
    for i = 1, 3 do
        air.binds[i] = {buffer.readi32(bytes, 368 + (i - 1) * 8), buffer.readi32(bytes, 372 + (i - 1) * 8)}
        air.presets[i] = {}
        for j = 1, 6 do air.presets[i][j] = buffer.readi32(bytes, 296 + (i - 1) * 24 + (j - 1) * 4) end
    end
    return {
        pointer = {flags = buffer.readu32(bytes, 392), x = buffer.readi32(bytes, 396), y = buffer.readi32(bytes, 400),
            width = buffer.readi32(bytes, 404), height = buffer.readi32(bytes, 408), press = buffer.readu32(bytes, 412),
            release = buffer.readu32(bytes, 416), px = buffer.readi32(bytes, 420), py = buffer.readi32(bytes, 424), wheel = buffer.readi32(bytes, 428)},
        air = air, bike = buffer.readu32(bytes,444)==2, drift = buffer.readu32(bytes,448)==1,
        frontRim=buffer.readu8(bytes,468), rearRim=buffer.readu8(bytes,469),
        lockDeg=buffer.readu8(bytes,470), protect=buffer.readu8(bytes,471)==1,
        grip = {buffer.readi32(bytes,452), buffer.readi32(bytes,456)},
        shop = buffer.readu32(bytes,460), shopFlags = buffer.readu32(bytes,464),
        online = bit32.band(flags, 1) ~= 0,
        selected = bit32.band(flags, 2) ~= 0,
        loaded = bit32.band(flags, 4) ~= 0,
        applied = bit32.band(flags, 8) ~= 0,
        input_locked = bit32.band(flags, 16) ~= 0,
        ack = buffer.readu32(bytes, 16), values = values,
        generation = string.format("%08x%08x", buffer.readu32(bytes, 48), buffer.readu32(bytes, 44)),
        name = textAt(bytes, 472, 40), model = textAt(bytes, 80, 16),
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
    local global = string.sub(command, 1, 9) == "air_bind_" or string.sub(command, 1, 11) == "air_unbind_"
        or command == "shop_on" or command == "shop_off"
    if not state.online or (not global and (not state.selected or not state.loaded)) then
        localMessage = "Get in a car or on a motorbike first."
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

-- Optional phone app (phone-app/): when its files are installed it runs beside this panel, in this
-- script, and sends its commands through this panel's queue. F6 keeps working; without the app
-- nothing changes.
local phone = nil
do
    local found, PhoneApp = pcall(require, "vise_stance_app")
    if found and type(PhoneApp) == "table" and type(PhoneApp.new) == "function" then
        local made, app = pcall(PhoneApp.new, {address = ADDRESS, session = SESSION,
            panel_visible = function() return visible end,
            read = function(address, size)
                local ok, bytes = pcall(vise.memory.read, address, size)
                return ok and bytes or nil
            end,
            queue = function(command)
                if not state.online or #pending >= 32 then return false end
                nextId = math.max(nextId, state.ack) + 1
                table.insert(pending, {id = nextId, session = SESSION, generation = state.generation, command = command})
                dirty = true
                return true
            end})
        if made then phone = app else vise.log("VI-Stance: the phone app did not start: " .. tostring(app)) end
    end
end

local function action(index)
    if index == 4 and not confirmDelete then
        confirmDelete = true
        localMessage = "Press Delete profile again to remove the profile AND Airfit presets."
        return
    end
    local item = actions[index]
    if item == suvAction then
        enqueue(bit32.band(state.shopFlags,8) ~= 0 and "shop_suv_off" or "shop_suv_on")
        confirmDelete = false
        return
    end
    if item == shopAction then
        enqueue((state.shop or 0) > 0 and "shop_off" or "shop_on")
        confirmDelete = false
        return
    end
    enqueue(item.key and item.key .. "_reset" or item.command)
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

local function bindName(binding)
    local key, mods = binding[1], binding[2]
    if key == 0 then return "Unbound" end
    local name
    if key >= 48 and key <= 90 then name = string.char(key)
    elseif key >= 112 and key <= 135 then name = "F" .. tostring(key - 111)
    elseif key >= 96 and key <= 105 then name = "Num" .. tostring(key - 96)
    else name = ({[8]="Backspace",[9]="Tab",[13]="Enter",[27]="Esc",[32]="Space",[37]="Left",[38]="Up",[39]="Right",[40]="Down",[46]="Delete"})[key] or ("VK " .. tostring(key)) end
    return (bit32.band(mods,1) ~= 0 and "Ctrl+" or "") .. (bit32.band(mods,2) ~= 0 and "Shift+" or "") .. (bit32.band(mods,4) ~= 0 and "Alt+" or "") .. name
end

-- Apex: one logical coordinate space for the graphics and the hit targets.
-- The game HUD scales the pointer in begin(); the overlay uses client pixels.
local tabs={"Stance","Presets","Susp.","Fitment","Options"}
local ranges={
    {"Ride height",-200,200,5}, {"Camber",-150,150,1}, {"Track width",-200,200,5},
    {"Diameter",75,120,1}, {"Wheel width",75,150,1},
}
local ink,muted,mint={.96,.98,1},{.67,.73,.80},{.33,.875,.78}
local base,well,over,rule={.067,.094,.125},{.11,.15,.19},{.19,.25,.32},{.18,.225,.275}
local dark,danger={.025,.105,.105},{1,.48,.48}
local page,axle,focus=1,1,"front_height"
local nav,keyboard={},false
local serial,drag,viewportW,viewportH=0,nil,0,0
local feedbackAt,previousFeedback=-10,""

local function changePage(n)
    page=(n-1)%#tabs+1
    focus="tabs"
    confirmDelete=false
    pointerReady=false
    drag=nil
    nav={}
end
local function activate(cmd)
    if cmd~="erase" then confirmDelete=false end
    if cmd=="close" then visible=false
    elseif cmd=="erase" then action(4)
    elseif cmd=="tabs" then changePage(page+1)
    elseif cmd=="axles" then axle=3-axle
    elseif cmd then enqueue(cmd) end
end
local function apexKeys()
    local delta=repeatInput("DOWN","DPAD_DOWN") and 1 or (repeatInput("UP","DPAD_UP") and -1 or 0)
    local step=repeatInput("RIGHT","DPAD_RIGHT") and 1 or (repeatInput("LEFT","DPAD_LEFT") and -1 or 0)
    local enter=vise.input.just_pressed("ENTER") or vise.input.pad_just_pressed("A")
    if delta==0 and step==0 and not enter then return end
    if #nav==0 or drag then return end
    keyboard=true
    local index=1
    for i,item in ipairs(nav) do if item.id==focus then index=i break end end
    if delta~=0 then
        index=(index-1+delta)%#nav+1
        confirmDelete=false
    end
    local item=nav[index]
    focus=item.id
    if step~=0 and focus=="tabs" then changePage(page+step)
    elseif step~=0 and focus=="axles" then axle=3-axle
    elseif step~=0 and item.minus then activate(step<0 and item.minus or item.plus)
    elseif enter then activate(item.command) end
end

local function drawApex()
    local p,air=state.pointer,state.air
    if p.width<=0 or p.height<=0 then pointerReady=false return end
    local k=useGame and 1 or math.min(p.width/386,p.height/612,1)
    local left,top=p.width-370*k,16*k
    local mx,my=(p.x-left)/k,(p.y-top)/k
    local px,py=(p.px-left)/k,(p.py-top)/k
    local input=state.online and bit32.band(p.flags,6)==2 and air.capture==0
    if not input or not pointerReady or p.width~=viewportW or p.height~=viewportH then
        serial=p.press
        drag=nil
    end
    viewportW,viewportH=p.width,p.height
    pointerReady=input
    local fresh=input and p.press~=serial
    local released=p.press==p.release
    local clicked=fresh and released
    if fresh then keyboard=false end
    local nextNav,command={},nil
    local function hit(x,y,w,h)
        local hover=input and mx>=x and mx<x+w and my>=y and my<y+h
        local start=px>=x and px<x+w and py>=y and py<y+h
        return hover,clicked and hover and start,start
    end
    local function rect(x,y,w,h,c,r)
        if w<=0 then return end
        nativeUI.draw_rect(left+x*k,top+y*k,w*k,h*k,c[1],c[2],c[3],1,(r or 0)*k)
    end
    local function text(x,y,s,c,size,align,limit)
        local width,height=nativeUI.measure_text(s)
        size=size or 13
        c=c or ink
        width,height=width or #s*7,height or 15
        if useGame then
            if limit and width>0 then size=math.min(size,limit*16/width) end
            width,height=width*size/16,21*size/16
        elseif limit and width>limit*k then
            while #s>1 and width>limit*k do
                local tail=#s
                while tail>1 and bit32.band(string.byte(s,tail),192)==128 do tail-=1 end
                s=string.sub(s,1,tail-1)
                width=nativeUI.measure_text(s.."...")
            end
            s..="..."
        end
        local sx=left+x*k-width*(align or 0)
        if useGame then nativeUI.draw_text(sx,top+y*k-height/2,s,c[1],c[2],c[3],1,size)
        else nativeUI.draw_text(sx,top+y*k-height/2,s,c[1],c[2],c[3],1) end
    end
    local function icon(id,x,y,c,size)
        size=size or 16
        if useGame then
            nativeUI.icon(id,x+left-size/2,y+top-size/2,size,c[1],c[2],c[3])
        elseif id==13 then rect(x-size/2,y-size/2,size,size,c,size/2)
        else
            local glyph=({[0]="H","/","<>","O","W","F","R","R","-","+","x","S","~"})[id]
            text(x,y,glyph,c,size,.5)
        end
    end
    local function item(id,y,cmd,minus,plus)
        table.insert(nextNav,{id=id,command=cmd,minus=minus,plus=plus})
        if keyboard and focus==id then rect(7,y-8,3,16,mint) end
    end
    local function button(x,y,w,h,label,cmd,active,symbol,color)
        item(cmd,y+h/2,cmd)
        local hover,click=hit(x,y,w,h)
        if click then command=cmd end
        local hot=hover or (keyboard and focus==cmd)
        rect(x,y,w,h,active and mint or hot and over or well,6)
        local fg=active and dark or color or ink
        if symbol then icon(symbol,x+w/2-(label=="Reload" and 24 or 38),y+h/2,fg) end
        text(x+w/2+(symbol and 10 or 0),y+h/2,label,fg,13,.5,w-(symbol and 32 or 8))
    end
    local function adjust(y,label,id,value,minus,plus,reset,symbol)
        item(id,y,reset,minus,plus)
        if symbol then icon(symbol,26,y,ink) end
        text(symbol and 42 or 18,y,label,ink,13.5,0,symbol and 132 or 154)
        for i,cmd in ipairs({reset or false,minus,plus}) do
            if cmd then
                local x=({194,227.5,321.5})[i]
                local hover,click=hit(x-15,y-16,30,32)
                if i~=1 or hover then rect(x-14.5,y-14.5,29,29,hover and over or well,7) end
                icon(i+6,x,y,hover and mint or (i==1 and muted or ink))
                if click then command=cmd focus=id end
            end
        end
        text(274.5,y,value,mint,13,.5,60)
    end
    local function toggle(y,label,on,cmd)
        item(cmd,y,cmd)
        local hover,click=hit(18,y-18,318,36)
        if click then command=cmd end
        text(18,y,label,hover and mint or ink,14)
        rect(292,y-11,44,22,on and mint or over,10)
        icon(13,on and 325 or 303,y,on and dark or ink,16)
    end

    rect(0,0,354,580,rule,14)
    rect(1,1,352,578,base,13)
    if useGame then nativeUI.logo(left+18,top+18)
    else text(18,30,"VI",mint,19) text(42,30,"STANCE",ink,19) end
    local hover,click=hit(305,12,34,34)
    icon(10,322,29,hover and danger or muted)
    if click then command="close" end
    local title=not state.online and "VI-Stance offline" or not state.selected and "Enter a car or motorbike" or
        (state.name~="" and state.name or "Unknown vehicle")
    text(18,67,title,ink,15,0,248)
    icon(air.rigid and 5 or 12,291,67,mint)
    text(333,67,air.rigid and "Static" or "Airfit",mint,13,1,36)
    if select(2,hit(276,50,62,34)) then changePage(3) end
    rect(1,121,352,1,rule)
    item("tabs",104,"tabs")
    for i,label in ipairs(tabs) do
        local x=17+(i-1)*64
        local hot,choose=hit(x,87,64,35)
        text(x+32,103,label,(page==i or hot) and mint or muted,12,.5,62)
        if page==i then rect(x+1,119,62,2,mint) end
        if choose then changePage(i) end
    end
    if page==1 then
        item("axles",154,"axles")
        rect(18,136,318,36,well,7)
        for i,label in ipairs({"Front axle","Rear axle"}) do
            local x=18+(i-1)*159
            local hot,choose=hit(x,136,159,36)
            if choose then axle=i focus="axles" end
            if axle==i or hot then rect(x+3,139,153,30,over,6) end
            icon(i+4,x+46,154,axle==i and mint or muted)
            text(x+89,154,label,axle==i and ink or muted,13.5,.5,85)
        end
        local y=198
        for i,r in ipairs(ranges) do
            if state.bike and (i==2 or i==3) then continue end
            local index=(axle-1)*5+i
            local id=carRows[index].key
            local ticks=(r[3]-r[2])/r[4]
            local hot,_,start=hit(12,y+16,330,23)
            if fresh and start and not drag and state.loaded and state.selected then
                drag={index=index,serial=p.press}
                focus=id
            end
            local v=state.values[index]
            if drag and drag.index==index and drag.serial==p.press then
                local t=math.floor(math.clamp((mx-18)/318,0,1)*ticks+.5)
                if drag.tick~=t and #pending<30 then
                    enqueue("set_"..(index-1).."_"..t)
                    drag.tick=t
                end
                v=r[2]+t*r[4]
            end
            local value=not state.selected and "--" or (i==2 and string.format("%.1f",v/10)..string.char(194,176)
                or tostring(v)..(i>=4 and "%" or " mm"))
            adjust(y,r[1],id,value,id.."_down",id.."_up",id.."_reset",i-1)
            local length=318*math.clamp((v-r[2])/(r[3]-r[2]),0,1)
            rect(18,y+23,318,4,rule)
            rect(18,y+23,length,4,mint)
            icon(13,18+length,y+25,base,15)
            icon(13,18+length,y+25,hot and ink or mint,11)
            y+=66
        end
        if state.bike then text(18,419,"Camber and track are unavailable on motorbikes.",muted,13,0,318) end
    elseif page==2 then
        for i=1,3 do
            local y=136+119*(i-1)
            local saved=bit32.band(air.mask,2^(i-1))~=0
            local v=air.presets[i]
            text(18,y+10,"Preset "..i,air.active==i and mint or ink,15)
            if air.active==i then text(336,y+10,"Active",mint,13,1) end
            local info="Empty"
            if saved then
                info=string.format("F %d mm   /   R %d mm",v[1],v[4])
                if not state.bike then info..=string.format("    |    %.1f / %.1f deg    |    %d / %d mm",v[2]/10,v[5]/10,v[3],v[6]) end
            end
            text(18,y+35,info,muted,12,0,318)
            button(18,y+55,62,32,"Apply","air_apply_"..i,air.active==i)
            button(85,y+55,56,32,"Save","air_save_"..i)
            button(146,y+55,129,32,air.capture==i and "Press a key..." or "Bind: "..bindName(air.binds[i]),"air_bind_"..i)
            button(280,y+55,56,32,"Clear","air_unbind_"..i)
            if i<3 then rect(18,y+103,318,1,rule) end
        end
        text(18,483,air.capture>0 and "Ctrl / Alt / Shift supported. Esc cancels." or
            (state.bike and "Front height   /   Rear height" or "Height   /   Camber   /   Track width"),muted,12)
    elseif page==3 then
        button(18,136,155,36,"Airfit","air_mode_airfit",not air.rigid)
        button(181,136,155,36,"Static","air_mode_static",air.rigid)
        if air.rigid then
            text(18,205,"Rigid suspension",ink,15)
            text(18,232,"No suspension travel. Adjust the stance or",muted)
            text(18,252,"apply a preset without leaving Static mode.",muted)
        else
            toggle(200,"Automatic presets",air.automatic,"air_auto")
            for i,label in ipairs({"Moving","Stopped","Parked"}) do
                local y=220+(i-1)*36
                local key=string.lower(label)
                local active=air.automatic and air.motion==({2,1,3})[i]
                text(18,y+15,label,active and mint or ink,13.5)
                button(212,y,124,30,air[key]>0 and "Preset "..air[key].."   >" or "Off   >","air_"..key)
            end
            text(18,342,"Parked: 0.5 s after engine off / restart.",muted,12)
            rect(18,359,318,1,rule)
            text(18,379,"Transition order",ink,14)
            for i,mode in ipairs({"front","rear","all"}) do
                button(18+(i-1)*108,397,102,31,({"Front first","Rear first",state.bike and "Both wheels" or "All four"})[i],
                    "air_order_"..mode,air.order==i%3)
            end
            adjust(456,"Duration","duration",string.format("%.2f s",air.duration/1000),"air_faster","air_slower")
            if air.transition then rect(18,482,318*math.clamp(air.progress/1000,0,1),3,mint)
            elseif air.manual and air.automatic then text(18,484,"Manual until the next state change.",muted,12) end
        end
    elseif page==4 then
        if state.bike then
            text(18,161,"Fitment controls require a four-wheel car.",muted,13)
        else
            adjust(158,"Front rim","front_rim",state.frontRim.."%","front_rim_down","front_rim_up","front_rim_reset")
            adjust(201,"Rear rim","rear_rim",state.rearRim.."%","rear_rim_down","rear_rim_up","rear_rim_reset")
            text(18,239,"Larger rims reduce tire sidewall height.",muted,12)
            text(18,258,"Outside tire diameter stays the same.",muted,12)
            rect(18,279,318,1,rule)
            toggle(306,"Rim only",state.protect,"protect")
            if state.protect then
                text(18,351,"Stock stance and steering requested.",mint,13)
                text(18,379,"Other adjustments are paused.",muted,12)
                text(18,399,"Switch off to restore your setup.",muted,12)
            else
                adjust(352,"Steering lock","lock",state.lockDeg==0 and (state.drift and "Drift" or "Stock") or state.lockDeg.." deg","lock_down","lock_up","lock_reset")
                text(18,391,"Lower angles increase the turning radius.",muted,12)
                text(18,411,"Reset returns to stock or active Drift lock.",muted,12)
            end
            rect(18,443,318,1,rule)
            text(18,468,"Use Save profile to keep these settings.",mint,13)
        end
    else
        local y=157
        if not state.bike then
            toggle(y,"Drift mode",state.drift,"drift_steering")
            if state.drift then
                for i,id in ipairs({"front_grip","rear_grip"}) do
                    y+=41
                    adjust(y,i==1 and "Front peak grip" or "Rear peak grip",id,string.format("%.2f",state.grip[i]/100),
                        id.."_down",id.."_up",id.."_reset")
                end
            end
            y+=46
        end
        toggle(y,"Shop access",state.shop>0,state.shop>0 and "shop_off" or "shop_on")
        text(18,y+24,(bit32.band(state.shopFlags,3)==3 and state.shop==3) and "PV cleared: vehicle + kit" or
            shopStatus[state.shop] or "Pay 'n' Spray / Mod Shop",muted,12)
        if not state.bike and bit32.band(state.shopFlags,4)~=0 then
            local enabled=bit32.band(state.shopFlags,8)~=0
            toggle(y+60,"Patriot SUV tags",enabled,enabled and "shop_suv_off" or "shop_suv_on")
        end
        rect(18,373,318,1,rule)
        button(18,389,134,34,"Reset all","reset")
        button(160,389,176,34,confirmDelete and "Confirm deletion" or "Delete profile","erase",false,nil,danger)
        text(18,449,confirmDelete and "Deletes the profile and all three presets." or "Hold Ctrl: camera    /    Ctrl+S: save",confirmDelete and danger or muted,13)
        text(18,474,"Up / Down: select    /    Left / Right: adjust",muted,12)
    end
    rect(1,519,352,1,rule)
    button(18,532,126,36,"Reload","load",false,7)
    button(152,532,184,36,"Save profile","save",true,11)
    local msg=localMessage~="" and localMessage or state.feedback
    if msg~=previousFeedback then previousFeedback=msg feedbackAt=clock end
    if bit32.band(p.flags,4)~=0 then msg="Camera control"
    elseif not state.selected or confirmDelete or clock-feedbackAt>2.5 or msg=="Settings applied." then msg="" end
    if msg~="" then
        if #msg>56 then msg=string.sub(msg,1,53).."..." end
        text(177,505,msg,muted,12,.5,318)
    end
    -- A visible Windows cursor is already drawn at these client coordinates.
    if input and bit32.band(p.flags,16)==0 then
        if useGame then nativeUI.cursor(p.x,p.y)
        else
            for _,line in ipairs({{0,0,4,17},{0,0,13,10},{4,17,7,10},{7,10,13,10}}) do
                nativeUI.draw_line(p.x+line[1],p.y+line[2],p.x+line[3],p.y+line[4],1,1,1,1)
            end
        end
    end
    nav=nextNav
    if released or (drag and drag.serial~=p.press) then
        if clicked and not drag and command then keyboard=false activate(command) end
        serial=p.press
        drag=nil
    end
end

-- Add-on models may not be in the built-in catalogue. Ask the game on the
-- script tick, never during rendering, and keep the full 64-bit model ID.
local function lookupName(model)
    local label = vise.native.call("VEHICLE::GET_DISPLAY_NAME_FROM_VEHICLE_MODEL", "u64->u32", "0x" .. model)
    if type(label) ~= "number" or label == 0 then return nil end
    local data = buffer.create(256)
    local n = vise.native.call("VISE::_GET_TEXT_LABEL", "u32,buf,i32->i32", label, data, 256)
    if type(n) ~= "number" or n < 1 or n > 64 then return nil end
    local text = textAt(data,0,n)
    if text ~= "" and text ~= "NULL" then return text end
end
local retryNameAt = 0
vise.on_tick(function(dt)
    clock += math.clamp(dt or 0, 0, 1)
    local latest = snapshot()
    if latest then
        if latest.generation ~= state.generation or latest.selected ~= state.selected or latest.air.rigid ~= (state.air and state.air.rigid) then
            confirmDelete=false
            pointerReady=false
            drag=nil
            nav={}
            localMessage=""
        end
        if latest.selected and latest.name == "" then
            if latest.model == state.model then latest.name = state.name end
            if latest.name == "" and (latest.model ~= state.model or clock >= retryNameAt) then
                local ok,name = pcall(lookupName,latest.model)
                if ok and name then latest.name = name end
                retryNameAt = clock + 2
            end
        end
        state = latest
        local flags=latest.pointer.flags
        if bit32.band(flags,2)==0 then
            pointerReady=false
            drag=nil
        elseif visible and bit32.band(flags,4)==0 then
            local mode=bit32.band(flags,32)~=0 and "relative" or (bit32.band(flags,16)~=0 and "desktop" or "HUD")
            if mode~=lastPointerMode then
                vise.log("VI-Stance F6: pointer="..mode.." client="..latest.pointer.width.."x"..latest.pointer.height)
                lastPointerMode=mode
            end
        end
        local modeActions = if latest.air.rigid then staticActions else airfitActions
        local nextRows = if latest.bike then bikeRows else carRows
        local nextActions = if latest.bike then profileActions elseif latest.drift then driftActions else carActions
        if bit32.band(latest.shopFlags,4) ~= 0 and not latest.bike then nextActions = suvActions[nextActions] end
        if airActions ~= modeActions or rows ~= nextRows or actions ~= nextActions then
            nav={}
            if rows ~= nextRows then
                rows=nextRows
                selected=1
                repeats={}
                pointerReady=false
            elseif actions ~= nextActions then
                if selected > #rows + #actions then
                    selected += #nextActions - #actions
                elseif selected > #rows + #nextActions then
                    selected = #rows + #nextActions
                end
                repeats = {}
                pointerReady = false
            end
            airActions = modeActions
            actions = nextActions
            selectable = #rows + #actions + #airActions
            if selected > selectable then selected = selectable end
            confirmDelete = false
        end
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
        vise.log("VI-Stance: " .. localMessage)
    end
    if vise.input.just_pressed("F6") then
        visible = not visible
        if visible then lastRenderAt = clock end
        useGame = false
        -- Prefer the branded atlas even if the DX12 overlay is also available.
        tryAtlas=visible and vise.gameui and vise.gameui.picture_load and vise.native and vise.native.available and vise.native.available()
        changePage(1)
        focus=axle==1 and "front_height" or "rear_height"
        keyboard=false
        confirmDelete = false
        repeats = {}
    end
    if visible then
        if (not state.air or state.air.capture == 0) and (vise.input.just_pressed("ESCAPE") or vise.input.pad_just_pressed("B")) then
            visible = false
            confirmDelete = false
        elseif not state.air or state.air.capture == 0 then
            if pointerMode() then
                apexKeys()
            else
                if repeatInput("UP", "DPAD_UP") then moveSelection(-1) end
                if repeatInput("DOWN", "DPAD_DOWN") then moveSelection(1) end
                local edit = rows[selected] or actions[selected - #rows]
                if edit and edit.key then
                    if repeatInput("LEFT", "DPAD_LEFT") then enqueue(edit.key .. "_down") end
                    if repeatInput("RIGHT", "DPAD_RIGHT") then enqueue(edit.key .. "_up") end
                end
                if vise.input.just_pressed("ENTER") or vise.input.pad_just_pressed("A") then
                    if selected <= #rows then enqueue(rows[selected].key .. "_reset")
                    elseif selected <= #rows + #actions then action(selected - #rows)
                    else enqueue(airActions[selected - #rows - #actions]) end
                end
            end
            if vise.input.is_down("CTRL") and vise.input.just_pressed("S") then enqueue("save") end
        end
    end
    if phone then
        local ok, err = pcall(phone.tick, dt)
        if not ok then
            pcall(phone.unload, "error")
            phone = nil
            vise.log("VI-Stance: optional phone disabled; F6 remains available: " .. tostring(err))
        end
    end
    -- In frame generation safe mode the bridge exists, but on_hud is never
    -- dispatched. Detect actual frames, not the version or enabled settings.
    -- Latch one renderer per opening to avoid handling a click twice.
    if visible and pointerMode() and (useGame or tryAtlas or clock-lastHudAt>0.18) then
        local p=state.pointer
        if bit32.band(p.flags,2)~=0 and p.width>0 and p.height>0 then
            local ok,err=pcall(function()
                if not gameHUD then gameHUD=require("vi_stance_hud") end
                local logical=gameHUD.begin(p)
                if not logical then return end
                if not useGame then pointerReady=false end
                useGame=true
                nativeUI,state.pointer=gameHUD,logical
                drawPanel()
                if not announced then
                    vise.log("VI-Stance F6: game HUD active; sprites=" .. gameHUD.count() ..
                        " pointer_flags=" .. p.flags .. " client=" .. p.width .. "x" .. p.height)
                    announced=true
                end
            end)
            nativeUI,state.pointer=vise.ui,p
            if not ok then
                pointerReady=false
                tryAtlas=false
                if not useGame and clock-lastHudAt<=0.18 then
                    vise.log("VI-Stance F6: using DX12 overlay: " .. tostring(err))
                else
                    visible=false
                    vise.log("VI-Stance F6: game HUD unavailable; input released: " .. tostring(err))
                end
            end
        else
            pointerReady=false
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
    local ok, left = pcall(panel.measure_text, label)
    local okValue, right = pcall(panel.measure_text, value)
    local okSpace, space = pcall(panel.measure_text, " ")
    if ok and okValue and okSpace and space > 0 then
        return label .. string.rep(" ", math.clamp(math.floor((220 - left - right) / space), 1, 80)) .. value
    end
    return string.format("%s %-18s %8s", selected == index and ">" or " ", row.label, value)
end

local function drawAdjustment(i, row, value)
    panel.push_color("text", selected == i and 0.35 or 0.90, selected == i and 0.87 or 0.93, 1, 1)
    panel.text(rowText(i, row, value))
    panel.same_line()
    if panel.button("RESET##" .. row.key) then enqueue(row.key .. "_reset") end
    panel.same_line()
    if panel.button("-##" .. row.key) then enqueue(row.key .. "_down") end
    panel.same_line()
    if panel.button("+##" .. row.key) then enqueue(row.key .. "_up") end
    panel.pop_color(1)
end

local function airSelected(command)
    for i, value in ipairs(airActions) do if value == command then return selected == #rows + #actions + i end end
    return false
end
local function airButton(label, command)
    if airSelected(command) then label = "> " .. label end
    if panel.button(label .. "##" .. command) then enqueue(command) end
end
local function drawPresets()
    local air = state.air
    if not air then return end
    panel.separator()
    panel.text("PRESETS")
    for i = 1, 3 do
        local saved = bit32.band(air.mask, bit32.lshift(1, i - 1)) ~= 0
        local values = air.presets[i]
        panel.text("Preset " .. i .. (air.active == i and " [selected]" or "") .. (saved and string.format("   F %d mm / R %d mm",values[1],values[4]) or " - empty"))
        airButton("Apply " .. i, "air_apply_" .. i); panel.same_line()
        airButton("Save Preset " .. i, "air_save_" .. i); panel.same_line()
        airButton("Bind: " .. bindName(air.binds[i]), "air_bind_" .. i); panel.same_line()
        airButton("Clear bind", "air_unbind_" .. i)
    end
    if air.capture > 0 then panel.text("Preset " .. air.capture .. ": press a key; Ctrl/Shift/Alt allowed. Escape cancels.") end
end
local function drawSuspensionMode()
    local air = state.air
    if not air then return end
    panel.separator()
    panel.text("SUSPENSION MODE"); panel.same_line()
    airButton((air.rigid and "[ ] " or "[x] ") .. "Airfit", "air_mode_airfit"); panel.same_line()
    airButton((air.rigid and "[x] " or "[ ] ") .. "Static", "air_mode_static")
    if air.rigid then
        panel.text("Rigid suspension. Presets and adjustments remain available.")
        return
    end
    local _, autoChanged = panel.checkbox((airSelected("air_auto") and "> " or "") .. "Automatic stop / moving / parked##air_auto", air.automatic)
    if autoChanged then enqueue("air_auto") end
    airButton("Moving: Preset " .. air.moving, "air_moving"); panel.same_line()
    airButton("Stopped: Preset " .. air.stopped, "air_stopped")
    airButton(air.parked > 0 and "Parked: Preset " .. air.parked or "Parked: Off", "air_parked")
    panel.text("Parked: 0.5 s delay on engine off / restart. Off: speed only.")
    if air.automatic then panel.text("State: " .. (({[0]="Waiting for vehicle state",[1]="Stopped",[2]="Moving",[3]="Parked (engine off)"})[air.motion] or "Unknown")) end
    panel.text("Transition order:")
    airButton((air.order == 1 and "[x] " or "[ ] ") .. "Front first", "air_order_front"); panel.same_line()
    airButton((air.order == 2 and "[x] " or "[ ] ") .. "Rear first", "air_order_rear"); panel.same_line()
    airButton((air.order == 0 and "[x] " or "[ ] ") .. (state.bike and "Both wheels" or "All four"), "air_order_all")
    panel.text(string.format("Total transition time: %.2f s", air.duration / 1000))
    airButton("Duration -", "air_faster"); panel.same_line(); airButton("Duration +", "air_slower")
    if air.transition then panel.text(string.format("Transition: %d%%", math.floor(air.progress / 10)))
    elseif air.manual and air.automatic then panel.text("Manual override until the next movement / engine state change.") end
end

drawPanel=function()
    if not visible then pointerReady=false return end
    if pointerMode() then
        drawApex()
        lastRenderAt=clock
        return
    end
    panel.push_color("window_bg", 0.035, 0.055, 0.09, 0.97)
    panel.push_color("title_bg", 0.06, 0.19, 0.30, 1)
    panel.push_color("border", 0.14, 0.64, 0.83, 0.9)
    panel.push_color("button", 0.08, 0.19, 0.27, 1)
    panel.push_color("button_hover", 0.12, 0.42, 0.58, 1)
    panel.window("VI-Stance 0.8.9-alpha.1", function()
        if not state.online then panel.text("VI-Stance is not ready.")
        elseif not state.selected then panel.text("Get in a car or on a motorbike.")
        else
            panel.text(state.name ~= "" and state.name or "Unknown vehicle")
            if state.air and state.air.rigid then panel.same_line() panel.text(state.air.staticSlot > 0 and "STATIC / Preset " .. state.air.staticSlot or "STATIC") end
            panel.text(state.applied and "Settings applied" or "Waiting for vehicle geometry...")
        end
        if state.online then
            local camera = state.pointer and bit32.band(state.pointer.flags, 4) ~= 0
            panel.text(camera and "CAMERA (Ctrl held) - release Ctrl to return to UI" or
                (state.input_locked and "Driving/actions locked; hold Ctrl for camera" or
                 (pointerMode() and "Ctrl: camera" or "Acquiring game input...")))
        end
        panel.separator()
        for i, row in ipairs(rows) do
            if i == 1 then panel.text("FRONT") elseif row.valueIndex == 6 then panel.separator() panel.text("REAR") end
            local value = "--"
            if state.selected then
                local n=state.values[row.valueIndex]
                value = row.percent and string.format("%d%%", n) or
                    row.camber and string.format("%.1f deg", n / 10) or string.format("%d mm", n)
            end
            drawAdjustment(i, row, value)
        end
        panel.separator()
        if state.selected and not state.bike then
            airButton(state.protect and "[x] Rim only" or "[ ] Rim only","protect")
            for _,r in ipairs({{"Front rim",state.frontRim.."%","front_rim"},{"Rear rim",state.rearRim.."%","rear_rim"},{"Steering lock",state.lockDeg==0 and "Default" or state.lockDeg.." deg","lock"}}) do
                if not state.protect or r[3]~="lock" then
                    panel.text(r[1].."  "..r[2]) panel.same_line()
                    airButton("-##"..r[3],r[3].."_down") panel.same_line()
                    airButton("+##"..r[3],r[3].."_up") panel.same_line()
                    airButton("Reset##"..r[3],r[3].."_reset")
                end
            end
        end
        for i, item in ipairs(actions) do
            if item == shopAction then
                panel.separator()
                local status = state.shop or 0
                local prefix = selected == i + #rows and "> " or ""
                if panel.button(prefix .. "Shop access: " .. (status > 0 and "ON" or "OFF") .. "##shop") then action(i) end
                panel.same_line()
                local both = bit32.band(state.shopFlags or 0,3) == 3
                panel.text((both and status == 3) and "PV cleared: vehicle + kit" or shopStatus[status] or "Pay 'n' Spray / Mod Shop")
                continue
            end
            if item == suvAction then
                local prefix = selected == i + #rows and "> " or ""
                local enabled = bit32.band(state.shopFlags,8) ~= 0
                if panel.button(prefix .. "Patriot SUV tags: " .. (enabled and "ON" or "OFF") .. "##shop_suv") then action(i) end
                continue
            end
            if item.axle then
                drawAdjustment(i + #rows, item, string.format("%.2f", state.grip[item.axle] / 100))
                continue
            end
            local label = item.label
            if item.command == "drift_steering" then
                panel.separator()
                label ..= state.drift and ": ON" or ": OFF"
            end
            if i == 4 and confirmDelete then label = "Confirm deletion" end
            if selected == i + #rows then label = "> " .. label end
            if panel.button(label .. "##action" .. tostring(i)) then action(i) end
            if i < 4 then panel.same_line() end
        end
        if state.drift then panel.text("Road grip: 0.50-2.50 | Step 0.05 | RESET: 1.15") end
        drawPresets()
        drawSuspensionMode()
        if localMessage ~= "" then panel.text(localMessage)
        elseif pendingEdits() then panel.text("Applying changes...")
        elseif state.feedback ~= "" then panel.text(state.feedback) end
        panel.separator()
        panel.text("F6: close | Mouse: UI | Hold Ctrl: camera | Wheel: scroll")
        panel.text("Enter/A: RESET or selected action  |  Ctrl+S: save")
        panel.text(state.bike and "Front / rear height: -200 to +200 mm, step 5 mm" or "Height/track: -200 to +200 mm, step 5 mm | Camber: 0.1 deg")
        panel.text("Diameter: 75-120% | Wheel width: 75-150% | step 1%, RESET 100%")
        panel.text("Wheel size: tire + rim. Ride height remains a separate setting.")
        if panel.button("Close##stance") then visible = false confirmDelete = false end
    end, {x = 40, y = 110, w = 640, h = 0, auto_resize = true, no_resize = true})
    panel.pop_color(5)
    lastRenderAt = clock
end

if nativeUI and nativeUI.on_hud then
    nativeUI.on_hud(function()
        lastHudAt=clock
        if not useGame then drawPanel() end
    end)
end

vise.on_unload(function(reason)
    if phone then pcall(phone.unload, reason) end
    visible = false
    reportVisibility(false)
    -- Unload handlers may persist cleanup through the official storage API.
    if dirty then pcall(vise.storage.set, "commands", pending) end
end)
