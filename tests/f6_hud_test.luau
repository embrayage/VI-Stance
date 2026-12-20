-- Run through tools/test_f6_hud.py. No DX12 callbacks and no game required.
local snapshot = buffer.create(512)
local function put(offset,value) buffer.writei32(snapshot,offset,value) end
put(4,0x56535436) put(8,4) put(12,31)
buffer.writestring(snapshot,52,"0123456789abcdef")
buffer.writestring(snapshot,68,"QT  832")
buffer.writestring(snapshot,80,"fc18bb001eeeab2f")
buffer.writestring(snapshot,472,"Benefactor Schafter S")
buffer.writestring(snapshot,96,"Settings applied.")
put(20,-20) put(24,-55) put(28,15) put(36,-12) put(40,-13)
for i=224,236,4 do put(i,105) end
put(256,1) put(264,2000) put(268,1) put(272,2) put(276,1) put(280,7)
for i=0,2 do
    put(296+24*i, -155) put(308+24*i, -195)
    put(368+8*i,8) put(372+8*i,7)
end
put(392,3) put(396,100) put(400,200) put(404,1920) put(408,1080)
put(432,3) put(436,3) put(444,4) put(448,1) put(452,115) put(456,120)
local frame,pressed,down,fail=0,nil,nil,false
local tick,hud,unload
local pieces,log,requests,labels={}, {}, {}, {}
local function last() return requests[#requests].command end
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
assert(last()=="ui_open" and find("Front ride height") and find("PRESETS"),"watchdog killed game HUD")
assert(labels["Benefactor Schafter S"] and not labels["Vehicle: QT  832"],"F6 should show just the name")
print("1080p",#pieces)
assert(#pieces<340)
assert(pieces[1][3]>0.8 and pieces[1][5]<0.8,"Panel not compact and top right")
local arrow=pieces[#pieces]
assert(arrow[12]*2048==4 and arrow[13]*2048==1976 and arrow[7]==0 and arrow[8]==255,"Missing cursor")
assert(math.abs((arrow[3]-arrow[5]/2)*1920+1.8-100)<0.01,"Cursor hotspot x")
if ...=="preview" then
    for _,a in ipairs(pieces) do print("sprite",table.unpack(a,3)) end
end
click(assert(find("Save profile")),1)
assert(last()=="save","mouse click failed")
put(392,7)
click(assert(find("Save profile")),2)
put(392,3) step()
assert(last()~="save","camera click leaked")
step(nil,"RIGHT")
assert(last()=="front_height_up","key control failed")
put(404,3440) put(408,1440) step()
click(assert(find("Reload profile")),3)
assert(last()=="load","scaled ultrawide click failed")
buffer.fill(snapshot,472,0,40)
buffer.writestring(snapshot,80,"ffeeddccbbaa9900") step()
assert(labels["Custom GT"] and not labels["Benefactor Schafter S"],"Missing add-on label")
buffer.writestring(snapshot,80,"ab82b7e169e2278e")
buffer.writestring(snapshot,472,"Maibatsu Penumbra FF") step()
assert(labels["Maibatsu Penumbra FF"] and find("Front peak grip") and find("Shop access:"))
click(find("Shop access:"),4)
assert(last()=="shop_on","Game HUD did not enable shop access")
put(460,3) put(464,3) step()
assert(find("PV cleared: vehicle + kit") and not find("Patriot SUV tags:"))
put(464,7) step()
assert(find("Patriot SUV tags:") and find("PV cleared: vehicle + kit") and #pieces<340)
click(find("Shop access:"),5)
assert(last()=="shop_off","Shop action changed when SUV test appeared")
put(460,0) put(464,0) step()
put(428,-3200) step()
assert(find("Close") and #pieces<340,"bottom cut off")
print("ultrawide scrolled",#pieces)
step("F6")
assert(last()=="ui_close" and #pieces==0)
put(404,1280) put(408,720) put(444,2) put(448,0) put(256,16) put(440,1)
step("F6")
assert(find("Front ride height") and not find("Front camber"))
fail=true
step()
assert(last()=="ui_close","failed native draw left controls locked")
fail=false
step("F6") step()
assert(last()=="ui_open" and #pieces>0)
unload("reload")
assert(last()=="ui_close")
print("PASS: F6 without DX12, scrolling, clicks, input release and reload")
