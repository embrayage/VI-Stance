-- Run through tools/test_f6_hud.py. No DX12 callbacks and no game required.
local snapshot = buffer.create(512)
local function put(offset,value) buffer.writei32(snapshot,offset,value) end
put(4,0x56535436) put(8,4) put(12,31)
buffer.writestring(snapshot,52,"0123456789abcdef")
buffer.writestring(snapshot,68,"QT  832")
buffer.writestring(snapshot,80,"fc18bb001eeeab2f")
buffer.writestring(snapshot,472,"Benefactor Schafter S")
buffer.writestring(snapshot,96,"Settings applied.")
put(20,-20) put(24,-55) put(28,15) put(32,-15) put(36,0) put(40,20)
for i=224,236,4 do put(i,100) end
put(256,1) put(264,2000) put(268,1) put(272,2) put(276,1) put(280,7)
for i=0,2 do
    put(296+24*i, -155) put(308+24*i, -195)
    put(368+8*i,8) put(372+8*i,7)
end
-- LMB has keyboard/raw mouse and client coordinates, but no XInput import.
-- Reproduce the exact partial-guard flags while opening F6 without DX12.
put(12,15) put(392,2) put(396,100) put(400,200) put(404,1920) put(408,1080)
put(432,3) put(436,3) put(444,4) put(448,1) put(452,115) put(456,120)
local frame,pressed,down,fail=0,nil,nil,false
local tick,hud,unload
local pieces,log,requests,labels={}, {}, {}, {}
local function last() return requests[#requests].command end
local function edit()
    for i=#requests,1,-1 do
        if not string.match(requests[i].command,"^ui_") then return requests[i].command end
    end
end
local vise={
    memory={read=function()return snapshot end},
    input={is_down=function(k)return k==down end,just_pressed=function(k)return k==pressed end,
           pad_is_down=function()return false end,pad_just_pressed=function()return false end},
    log=function(s)table.insert(log,s) end,
    ui={on_hud=function(fn)hud=fn end},
    native={available=function()return true end,call=function(hash,sig,...)
        if hash=="0x030EFF3E882056A7" then return frame end
        if hash=="VEHICLE::GET_DISPLAY_NAME_FROM_VEHICLE_MODEL" then
            assert((...)=="0xffeeddccbbaa9900")
            return 42
        end
        if hash=="VISE::_GET_TEXT_LABEL" then
            local label,data=...
            assert(label==42)
            buffer.writestring(data,0,"Custom GT")
            return 9
        end
        assert(hash=="0x9F47B86CD5A28148")
        if fail then error("simulated draw failure") end
        local a={...}
        assert(#a==15 and a[1]=="texture" and a[2]==42)
        table.insert(pieces,a)
    end},
    gameui={picture_load=function(path)assert(path=="lib/vi_stance_font.png")return "texture" end},
    joaat=function()return 42 end,
    storage={get=function()end,set=function(_,list)
        for _,cmd in ipairs(list or {}) do
            table.insert(requests,cmd)
            put(16,cmd.id)
        end
        return true
    end},
    on_tick=function(fn)tick=fn end,on_unload=function(fn)unload=fn end
}
local modules={}
local function require(name)
    assert(modules[name],name)
    return modules[name]
end
-- INSERT_SOURCES
local text=modules.vi_stance_hud.draw_text
modules.vi_stance_hud.draw_text=function(x,y,s,...)
    labels[s]=true
    return text(x,y,s,...)
end
local function step(key,held)
    pressed,down=key,held
    frame+=1
    table.clear(pieces)
    table.clear(labels)
    tick(.05)
end
local function find(text)
    local g=modules.vi_stance_font[text]
    for _,a in ipairs(pieces) do
        if a[12]*2048==g[1] and a[13]*2048==g[2] then return a end
    end
end
local function click(a,serial)
    local x=math.floor(a[3]*buffer.readi32(snapshot,404))
    local y=math.floor(a[4]*buffer.readi32(snapshot,408))
    put(396,x) put(400,y) put(420,x) put(424,y)
    put(412,serial) step()
    put(416,serial) step()
end
step()
step("F6")
assert(#pieces>0,table.concat(log,"; "))
assert(last()=="ui_open")
for i=1,28 do step() end
assert(last()=="ui_open" and find("Ride height") and find("Presets"),"watchdog killed game HUD")
assert(labels["Benefactor Schafter S"] and not labels["Vehicle: QT  832"],"F6 should show just the name")
print("1080p",#pieces)
assert(#pieces<340)
assert(pieces[5][3]>0.85 and pieces[5][5]<0.22,"Panel not compact and top right")
local arrow=pieces[#pieces]
assert(arrow[12]*2048==4 and arrow[13]*2048==1976 and arrow[7]==0 and arrow[8]==255,"Missing cursor")
assert(math.abs((arrow[3]-arrow[5]/2)*1920+2-100)<0.01,"Cursor hotspot x")
local function checkSize(w,h)
    local corner=pieces[1]
    local body=pieces[5]
    local width=math.round((body[5]+2*corner[5])*w)
    local height=math.round((body[6]+2*corner[6])*h)
    assert(width==354 and height==580,"panel size: "..width.." x "..height)
end
checkSize(1920,1080)
put(392,18) step()
for _,piece in ipairs(pieces) do assert(piece[13]*2048~=1976,"desktop and HUD cursors overlapped") end
put(392,34) step()
assert(pieces[#pieces][13]*2048==1976,"pinned cursor not drawn")
put(392,2) step()
local preview=...
local function dump(which)
    assert(#pieces<340,"sprite budget exceeded on "..which)
    if preview==which then
        for _,a in ipairs(pieces) do print("sprite",table.unpack(a,3)) end
    end
end
click(assert(find("Save profile")),1)
assert(edit()=="save","mouse click failed")
local beforeCamera=requests[#requests].id
put(392,6)
click(assert(find("Save profile")),2)
put(392,2) step()
for _,cmd in ipairs(requests) do assert(cmd.id<=beforeCamera or cmd.command~="save","camera click leaked") end
step(nil,"RIGHT")
assert(edit()=="front_height_up","key control failed")
step(nil,"UP") step(nil,"LEFT") step(nil,"DOWN") step(nil,"RIGHT")
assert(edit()=="rear_height_up","keyboard axle switch")
step(nil,"UP") step() step(nil,"UP") step(nil,"RIGHT") step()
assert(labels["Apply"],"keyboard tab switch")
step(nil,"LEFT") step()
click(assert(find("Rear axle")),3) step()
assert(labels["-15 mm"] and labels["20 mm"],"rear values missing")
dump("preview")
local function move(x,y)
    put(396,math.floor(1920+(x-370)+.5))
    put(400,math.floor((y+16)+.5))
end
local function press(x,y,id)
    move(x,y)
    put(420,buffer.readi32(snapshot,396)) put(424,buffer.readi32(snapshot,400))
    put(392,10) put(412,id) step()
end
local function release(id) put(392,2) put(416,id) step() end
press(18,223,4)
assert(edit()=="set_5_0","drag origin")
move(177,223) step()
assert(edit()=="set_5_40","drag midpoint")
move(365,225) release(4)
assert(edit()=="set_5_80","release outside track")
press(177,289,5) assert(edit()=="set_6_150","camber midpoint")
put(392,6) step() move(335,289) release(5)
assert(edit()~="set_6_300","Ctrl did not cancel drag")
press(321,330,6) release(6) assert(edit()=="rear_width_up","stepper")
press(194,330,7) release(7) assert(edit()=="rear_width_reset","per-row reset")
click(assert(find("Presets")),8) step() dump("presets")
click(assert(find("Apply")),9) assert(edit()=="air_apply_1")
click(assert(find("Suspension")),10) step() dump("suspension")
click(assert(find("Rear first")),11) assert(edit()=="air_order_rear")
click(assert(find("Static")),12) assert(edit()=="air_mode_static")
put(256,16) step() assert(find("Rigid suspension") and not find("Rear first"))
put(256,1) step()
click(assert(find("Options")),13) step() dump("options")
put(404,2560) put(408,1440) step()
checkSize(2560,1440)
put(404,3440) put(408,1440) step()
checkSize(3440,1440)
click(assert(find("Reload")),14)
assert(edit()=="load","scaled ultrawide click failed")
buffer.fill(snapshot,472,0,40)
buffer.writestring(snapshot,80,"ffeeddccbbaa9900") step()
assert(labels["Custom GT"] and not labels["Benefactor Schafter S"],"Missing add-on label")
buffer.writestring(snapshot,80,"ab82b7e169e2278e")
buffer.writestring(snapshot,472,"Maibatsu Penumbra FF") step()
assert(labels["Maibatsu Penumbra FF"] and find("Front peak grip") and find("Shop access"))
click(find("Shop access"),15)
assert(edit()=="shop_on","Game HUD did not enable shop access")
put(460,3) put(464,3) step()
assert(find("PV cleared: vehicle + kit") and not find("Patriot SUV tags"))
put(464,7) step()
assert(find("Patriot SUV tags") and find("PV cleared: vehicle + kit") and #pieces<340)
click(find("Shop access"),16)
assert(edit()=="shop_off","Shop action changed when SUV test appeared")
put(460,0) put(464,0) step()
click(assert(find("Delete profile")),17) step()
assert(labels["Confirm deletion"] and edit()~="erase")
click(assert(find("Confirm deletion")),18)
assert(edit()=="erase","double confirmation")

assert(find("Save profile") and #pieces<340,"bottom cut off")
print("ultrawide options",#pieces)
step("F6")
assert(last()=="ui_close" and #pieces==0)
put(12,31) put(392,3) -- also exercise full guard coverage on other runners
put(404,1280) put(408,720) put(444,2) put(448,0) put(256,16) put(440,1)
step("F6")
assert(find("Ride height") and not labels["Camber"])
fail=true
step()
assert(last()=="ui_close","failed native draw left controls locked")
fail=false
step("F6") step()
assert(last()=="ui_open" and #pieces>0)
unload("reload")
assert(last()=="ui_close")
print("PASS: F6 without DX12, tabs, sliders, clicks, input release and reload")
