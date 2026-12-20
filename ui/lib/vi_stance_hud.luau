-- F6 fallback for VISE hosts which skip the DX12 overlay. Runs on the
-- script tick, never on a render thread. No swap-chain or input hooks.
local font = require("vi_stance_font")
local HUD = {}
local key, hash, lastFrame
local w, h, count, clip
local sprite = "0x9F47B86CD5A28148" -- GRAPHICS::_DRAW_SCRIPT_SPRITE_WITH_UV
local sig = "u64,u32,f32,f32,f32,f32,f32,i32,i32,i32,i32,f32,f32,f32,f32->"
local white = 8/2048

-- One sprite for a whole static label, plus glyphs for variable numbers.
-- Limit the layout cache even if many different plates pass through F6.
local prefixes, cache, cached = {}, {}, 0
for s in pairs(font) do
    if #s > 1 then
        local b = string.byte(s)
        prefixes[b] = prefixes[b] or {}
        table.insert(prefixes[b],s)
    end
end
for _, list in pairs(prefixes) do table.sort(list,function(a,b) return #a > #b end) end
local function layout(s)
    if cache[s] then return cache[s] end
    local row = {width=0}
    local i = 1
    while i <= #s do
        local token = string.sub(s,i,i)
        local list = prefixes[string.byte(s,i)]
        if list then
            for _,label in ipairs(list) do
                if string.sub(s,i,i+#label-1)==label then token=label break end
            end
        end
        local glyph = font[token] or font["?"]
        if token ~= " " then table.insert(row,{row.width,glyph}) end
        row.width += glyph[3]*0.5
        i += #token
    end
    if cached>=512 then table.clear(cache) cached=0 end
    cache[s]=row
    cached+=1
    return row
end
function HUD.measure_text(s)
    return layout(s).width,19
end

function HUD.begin(p)
    assert(vise.native.available(), "game natives not ready")
    if not key then
        local name="vi_stance_f6_font_v2"
        local texture,why=vise.gameui.picture_load("lib/vi_stance_font.png",name)
        assert(type(texture)=="string",why or "missing F6 font atlas")
        key,hash=texture,vise.joaat(name)
    end
    local frame=vise.native.call("0x030EFF3E882056A7","->i32") -- GET_FRAME_COUNT
    if frame~=nil and frame==lastFrame then return nil end
    lastFrame=frame
    -- Input coordinates are client pixels. Scale BOTH the layout and the
    -- hit tests, without assuming that the viewport is 16:9.
    local scale=math.min(math.max(0.72,p.height/1200),p.width/552)
    local logical=table.clone(p)
    for _,field in ipairs({"x","y","px","py","width","height"}) do logical[field]/=scale end
    w,h,count,clip=logical.width,logical.height,0,nil
    return logical
end

local function channel(v) return math.floor(v*255+0.5) end
local function piece(x,y,dx,dy,angle,r,g,b,a,u1,v1,u2,v2)
    -- The game shares a 400 sprite list with other mods. Leave headroom.
    if count>=340 then return end
    if clip and angle==0 then
        local x1,y1=math.max(x,clip[1]),math.max(y,clip[2])
        local x2,y2=math.min(x+dx,clip[3]),math.min(y+dy,clip[4])
        if x1>=x2 or y1>=y2 then return end
        local du,dv=(u2-u1)/dx,(v2-v1)/dy
        u2,v2=u1+du*(x2-x),v1+dv*(y2-y)
        u1,v1=u1+du*(x1-x),v1+dv*(y1-y)
        x,y,dx,dy=x1,y1,x2-x1,y2-y1
    end
    count+=1
    vise.native.call(sprite,sig,key,hash,(x+dx/2)/w,(y+dy/2)/h,dx/w,dy/h,angle,
        channel(r),channel(g),channel(b),channel(a),u1,v1,u2,v2)
end
function HUD.push_clip_rect(x,y,width,height)
    clip={x,y,x+width,y+height}
end
function HUD.pop_clip_rect() clip=nil end
function HUD.draw_rect(x,y,width,height,r,g,b,a)
    piece(x,y,width,height,0,r,g,b,a,white,white,white+1/2048,white+1/2048)
end
function HUD.cursor(x,y)
    piece(x-2,y-2,24,32,0,1,1,1,1,4/2048,1976/2048,52/2048,2040/2048)
end
function HUD.draw_line(x,y,x2,y2,r,g,b,a,thickness)
    thickness=thickness or 1
    local dx,dy=x2-x,y2-y
    local length=math.sqrt(dx*dx+dy*dy)
    if length==0 then return end
    piece((x+x2-length)/2,(y+y2-thickness)/2,length,thickness,math.atan2(dy,dx),
        r,g,b,a,white,white,white+1/2048,white+1/2048)
end
function HUD.draw_text(x,y,s,r,g,b,a)
    for _,run in ipairs(layout(s)) do
        local glyph=run[2]
        local left,top,width=glyph[1],glyph[2],glyph[3]+4
        piece(x+run[1]-1,y,width/2,22,0,r,g,b,a,left/2048,top/2048,(left+width)/2048,(top+44)/2048)
    end
end
function HUD.count() return count end
return HUD
