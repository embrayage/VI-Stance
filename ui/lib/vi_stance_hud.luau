-- F6 fallback for VISE hosts which skip the DX12 overlay. Runs on the
-- script tick, never on a render thread. No swap-chain or input hooks.
local font = require("vi_stance_font")
local HUD = {}
local key, hash, lastFrame
local w, h, count, scale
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
        local name="vi_stance_apex_v1"
        local texture,why=vise.gameui.picture_load("lib/vi_stance_font.png",name)
        assert(type(texture)=="string",why or "missing F6 font atlas")
        key,hash=texture,vise.joaat(name)
    end
    local frame=vise.native.call("0x030EFF3E882056A7","->i32") -- GET_FRAME_COUNT
    if frame~=nil and frame==lastFrame then return nil end
    lastFrame=frame
    -- Input coordinates are client pixels. Scale BOTH the layout and the
    -- hit tests, without assuming that the viewport is 16:9.
    -- Match the 354 x 580 preview at 1:1, shrinking only if it cannot fit.
    scale=math.min(1,p.width/386,p.height/612)
    local logical=table.clone(p)
    for _,field in ipairs({"x","y","px","py","width","height"}) do logical[field]/=scale end
    w,h,count=logical.width,logical.height,0
    return logical
end

local function channel(v) return math.floor(v*255+0.5) end
local function piece(x,y,dx,dy,angle,r,g,b,a,u1,v1,u2,v2)
    -- The game shares a 400 sprite list with other mods. Leave headroom.
    if count>=340 then return end
    count+=1
    vise.native.call(sprite,sig,key,hash,(x+dx/2)/w,(y+dy/2)/h,dx/w,dy/h,angle,
        channel(r),channel(g),channel(b),channel(a),u1,v1,u2,v2)
end
local function mask(x,y,width,height,u,v,du,dv,r,g,b,a)
    piece(x,y,width,height,0,r,g,b,a,u/2048,v/2048,(u+du)/2048,(v+dv)/2048)
end
function HUD.logo(x,y)
    mask(x,y,136,24,16,1880,272,48,1,1,1,1)
end
function HUD.icon(i,x,y,size,r,g,b)
    mask(x,y,size,size,i*48,1800,48,48,r,g,b,1)
end
local function snap(v) return math.floor(v*scale+.5)/scale end
function HUD.draw_rect(x,y,width,height,r,g,b,a,radius)
    if radius and radius>0 then
        -- Standard buttons need only three sprites. Keep enough slots for
        -- long vehicle names, three saved presets and the software cursor.
        if height>=28 and height<=36 then
            local cap=height/4
            local x1,x2=snap(x+cap),snap(x+width-cap)
            mask(snap(x),y,x1-snap(x),height,704,1800,16,64,r,g,b,a)
            mask(x1,y,x2-x1,height,720,1800,32,64,r,g,b,a)
            mask(x2,y,snap(x+width)-x2,height,752,1800,16,64,r,g,b,a)
            return
        end
        -- Nine slices keep corners round independent of the control aspect ratio.
        local dx,dy=width-2*radius,height-2*radius
        for j=0,2 do
            local top=j==0 and 0 or (j==1 and radius or height-radius)
            local v=1800+(j==0 and 0 or (j==1 and 16 or 48))
            for i=0,2 do
                local left=i==0 and 0 or (i==1 and radius or width-radius)
                local u=704+(i==0 and 0 or (i==1 and 16 or 48))
                local x1,y1=snap(x+left),snap(y+top)
                local x2,y2=snap(x+left+(i==1 and dx or radius)),snap(y+top+(j==1 and dy or radius))
                mask(x1,y1,x2-x1,y2-y1,
                    u,v,i==1 and 32 or 16,j==1 and 32 or 16,r,g,b,a)
            end
        end
        return
    end
    piece(x,y,width,height,0,r,g,b,a,white,white,white+1/2048,white+1/2048)
end
function HUD.cursor(x,y)
    piece(x-2,y-2,24,32,0,1,1,1,1,4/2048,1976/2048,52/2048,2040/2048)
end
function HUD.draw_text(x,y,s,r,g,b,a,size)
    local scale=(size or 16)/16
    for _,run in ipairs(layout(s)) do
        local glyph=run[2]
        local left,top,width=glyph[1],glyph[2],glyph[3]+4
        piece(x+(run[1]-1)*scale,y,width*scale/2,22*scale,0,r,g,b,a,left/2048,top/2048,(left+width)/2048,(top+44)/2048)
    end
end
function HUD.count() return count end
return HUD
