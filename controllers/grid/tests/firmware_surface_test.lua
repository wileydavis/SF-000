-- Hardware-compatibility regression model derived from official grid-fw v1.5.8,
-- 9c71b3d687879cf0df902de927a4094f8c6a1f10. Run with that tree's Lua 5.5.0.
-- This is a Lua API-surface model, NOT a physical-hardware test or a full emulator.
-- Firmware references: grid_lua_api.c, grid_ui_system.c, grid_module.c,
-- grid_ui_encoder.c, grid_sys.c, grid_usb_midi.c and lua/decode.lua.
-- Usage: lua firmware_surface_test.lua NEW_HELPER_DIR [ORIGINAL_HELPER_DIR] [--firmware-numbers]

local helperDir = assert(arg[1], "helper directory required")
local originalDir = arg[2]
local firmwareNumbers = arg[3] == "--firmware-numbers"
local kinds = {[0]="eeeeffff", "eeeeeeeeeeeeeeee", "ppppffffbbbb"}
local models = {[0]="EF44", "EN16", "PBF4"}
local checks = 0
local function check(ok, why)
  checks = checks + 1
  assert(ok, why)
end
local function read(path)
  local f = assert(io.open(path, "r"))
  local s = f:read("a")
  f:close()
  return s
end
local function seven(v, n)
  local p = {}
  for i=1,n do p[i] = (v >> (7*(i-1))) & 127 end
  return p
end
local function frame(op, role, session, seq, payload)
  local b={240,125,83,71,1,op,role,session&127,(session>>7)&127,
    (session>>14)&127,seq&127,(seq>>7)&127,#payload}
  for _,v in ipairs(payload) do b[#b+1]=v end
  local c=0
  for i=5,#b do c=c+b[i] end
  b[#b+1]=c&127
  b[#b+1]=247
  return b
end
local function validate(b)
  check(b[1]==240 and b[#b]==247 and b[2]==125 and b[3]==83 and b[4]==71,
    "SysEx/header bytes")
  check(#b==15+b[13], "SysEx length")
  local c=0
  for i=5,#b-2 do
    check(math.type(b[i])=="integer" and b[i]>=0 and b[i]<=127, "7-bit integer")
    c=c+b[i]
  end
  check((c&127)==b[#b-1], "checksum")
end
local function equal(a,b)
  if #a~=#b then return false end
  for i=1,#a do if a[i]~=b[i] then return false end end
  return true
end
local function decodeSeven(b, start, n)
  local v=0
  for i=0,n-1 do v=v|(b[start+i]<<(7*i)) end
  return v
end

local function device(mod, longNames)
  local n=#kinds[mod]
  local d={n=n, sent={}, timer={}, leds={}, values={}, rx={}, bytes=0}
  local env={}
  setmetatable(env,{__index=_G})
  d.env=env
  local function bind(short,long,fn)
    env[short]=fn
    if longNames then env[long]=fn end
  end
  local function ledArgs(e,l)
    check(math.type(e)=="integer" and e>=0 and e<n, "no System/out-of-range LED")
    check(math.type(l)=="integer" and l>=0 and l<=2, "LED layer")
    d.leds[e]=d.leds[e] or {}
    d.leds[e][l]=d.leds[e][l] or {}
    return d.leds[e][l]
  end
  bind("gec","element_count",function() return n+1 end)
  bind("gpc","page_current",function() return 0 end)
  bind("gmr","module_rotation",function() return 2 end)
  bind("gmx","module_position_x",function() return -2 end)
  bind("gmy","module_position_y",function() return 1 end)
  bind("glc","led_color",function(e,l,r,g,b)
    check(r and g and b and r>=0 and r<=255 and g>=0 and g<=255 and b>=0 and b<=255,
      "LED colour arity/range")
    ledArgs(e,l).color={r,g,b}
  end)
  bind("glp","led_value",function(e,l,v)
    check(v~=nil and v>=0 and v<=255,"LED phase arity/range")
    ledArgs(e,l).phase=v
  end)
  bind("glt","led_timeout",function(e,l,t)
    check(t~=nil and t>=0 and t<=65535,"LED timeout arity/range")
    ledArgs(e,l).timeout=t
  end)
  bind("glpfs","led_animation_phase_rate_type",function(e,l,p,r,s)
    check(p~=nil and r~=nil and s~=nil,"LED animation arity")
    local x=ledArgs(e,l)
    x.phase,x.rate,x.shape=p,r,s
  end)
  bind("gtt","timer_start",function(e,ms)
    check(math.type(e)=="integer" and e>=0 and e<=n,"timer index")
    check((e==n and ms==500) or (e<n and ms==40),"500 ms heartbeat on System; a control's 40 ms GAP on its own (revision 3)")
    d.timer[e]=ms
  end)
  bind("grxm","rx_mode",function(typ,mode)
    check(typ>=0 and typ<=3,"RX type")
    if mode~=nil then
      check(mode>=0 and mode<=7,"RX mode")
      d.rx[typ]=mode
    end
    return d.rx[typ] or 0
  end)
  bind("gmss","midi_sysex_send",function(...)
    local b={...}
    validate(b)
    -- Firmware encodes a 9-character frame prefix and 1-character suffix.
    -- Individual calls used by these tests must fit its 255 usable output bytes.
    d.bytes=d.bytes+10+2*#b
    check(d.bytes<=255,"per-event firmware output accumulator")
    d.sent[#d.sent+1]=b
  end)
  local ele={}
  env.ele=ele
  if longNames then env.element=ele end
  for e=0,n do
    local t={index=e}
    local v={encoder=0,button=0,pot=0,state=(13+e*7)%128}
    d.values[e]=v
    local methods={ind=function(self) return self.index end}
    local function method(short,long,fn)
      methods[short]=fn
      if longNames then methods[long]=fn end
    end
    if longNames then methods.element_index=methods.ind end
    if e<n then
      method("lix","led_index",function(self) return self.index end)
      local k=kinds[mod]:sub(e+1,e+1)
      if k=="e" then
        method("eva","encoder_value",function() return v.encoder end)
      end
      if k=="e" or k=="b" then
        method("bva","button_value",function() return v.button end)
      end
      if k=="p" or k=="f" then
        method("pva","potmeter_value",function(self,x)
          if x~=nil then v.pot=x end
          return v.pot
        end)
        method("pst","potmeter_state",function() return v.state end)
      end
    end
    ele[e]=setmetatable(t,{__index=methods})
  end
  d.ele=ele
  d.system=ele[n]
  function d:invoke(f,...)
    self.bytes=0
    return f(...)
  end
  function d:receive(b)
    check(self.rx[1]==3,"host SysEx forwarding and external RX explicitly enabled")
    local s={}
    for i,v in ipairs(b) do s[i]=string.format("%02X",v) end
    self:invoke(self.system.sysexrx_cb,self.system,{0,0,0},table.concat(s))
  end
  return d
end

local function moduleAt(d,dir,name)
  return assert(load(read(dir.."/"..name..".lua"),"@"..name..".lua","t",d.env))()
end

-- 35-bit instance, 28-bit profile hash and 21-bit session remain exact integers.
local instance=(1<<35)-3
local profileHash=(1<<28)-5
local session=(1<<21)-7
check(math.maxinteger==9223372036854775807,"firmware Lua has 64-bit integers")
check(math.type(instance)=="integer" and decodeSeven(seven(instance,5),1,5)==instance,
  "35-bit integer round trip")
if firmwareNumbers then
  check(16777216.0+1.0==16777216.0,"firmware float32 configuration retained")
end

if originalDir then
  for mod=0,2 do
    for _,name in ipairs({"identify","sf000"}) do
      local d=device(mod,false)
      local m=moduleAt(d,originalDir,name)
      local ok,err
      if name=="identify" then ok,err=pcall(m.init,d.system,mod)
      else ok,err=pcall(m.init,d.system,0,mod,instance,1,profileHash) end
      check(not ok and err:find("element_count",1,true),"original crashes on missing long global")
      local a=device(mod,true)
      local am=moduleAt(a,originalDir,name)
      if name=="identify" then ok,err=pcall(am.init,a.system,mod)
      else ok,err=pcall(am.init,a.system,0,mod,instance,1,profileHash) end
      check(not ok and err:find("led_index",1,true),"original next crashes on System LED method")
      print("REPRO",models[mod],name,"missing long API; then System LED failure")
    end
  end
end

for mod=0,2 do
  local d=device(mod,false)
  local id=moduleAt(d,helperDir,"identify")
  d:invoke(id.init,d.system,mod)
  check(#d.sent==0,"IDENTIFY init sends no musical/control traffic")
  local seq=0
  local function report(e,ev,value,fn)
    local v=d.values[e]
    if ev==1 then v.pot=value elseif ev==2 then v.encoder=value else v.button=value end
    d:invoke(fn,d.ele[e])
    seq=seq+1
    check(equal(d.sent[#d.sent],frame(6,127,0,seq,{mod,e,ev,value})),"exact IDENT bytes")
    for i=0,d.n-1 do
      check(equal(d.leds[i][1].color,i==e and {255,140,0} or {0,0,0}),"IDENT lights touched control only (amber)")
    end
  end
  for e=0,d.n-1 do
    local k=kinds[mod]:sub(e+1,e+1)
    if k=="e" then report(e,2,1,id.turn) report(e,2,127,id.turn) end
    if k=="e" or k=="b" then report(e,3,127,id.press) report(e,3,0,id.press) end
    if k=="p" or k=="f" then report(e,1,73,id.move) end
  end
  print("PASS",models[mod],"IDENTIFY all physical controls; correct SysEx and LED addresses")
end

-- All six commissioned roles, with both encoder-only and mixed controls.
for role=0,5 do
  local mod=role<3 and 0 or (role==4 and 2 or 1)
  local d=device(mod,false)
  local L0=mod==0 and 4 or 0      -- (revision 7) an EF44's encoder 1 is lit on its fader's LED
  local sf=moduleAt(d,helperDir,"sf000")
  d:invoke(sf.init,d.system,role,mod,instance,7,profileHash)
  check(d.timer[d.n]==500,"System timer armed at physical-control count")
  check(d.rx[1]==3,"SysEx RX armed")
  check(#d.sent==1 and d.sent[1][6]==1,"initial HELLO")
  local h=d.sent[1]
  check(decodeSeven(h,14,5)==instance,"HELLO instance exact")
  check(h[19]==7,"HELLO profile revision 7")
  check(decodeSeven(h,20,4)==profileHash,"HELLO hash exact")
  check(h[24]==mod and h[25]==0 and h[26]==2 and h[27]==62 and h[28]==65,"HELLO topology fields")
  d:receive(frame(65,role,session,1,seven(instance,5)))
  check(d.sent[2][6]==2 and d.sent[3][6]==3,"WELCOME -> OBSERVE then READY")
  check(sf.state().ready and sf.state().ses==session,"21-bit session intact")
  local expectedObservations=mod==0 and 4 or (mod==2 and 8 or 0)
  check(d.sent[2][14]==expectedObservations,"physical controls observed without System")
  local function input(e,cc,value,fn,field)
    d.values[e][field]=value
    local prior=#d.sent
    d:invoke(fn,d.ele[e])
    check(#d.sent==prior+1,"INPUT sent")
    local b=d.sent[#d.sent]
    check(b[6]==4 and b[7]==role and decodeSeven(b,8,3)==session,"INPUT operation role/session")
    check(b[14]==role and b[15]==cc and b[16]==value,"INPUT CC/value")
    -- (revision 3) the control's GAP runs out: its own timer, nothing waiting, sends nothing more
    if field~="button" then local n0=#d.sent d:invoke(sf.flush,d.ele[e]) check(#d.sent==n0,"GAP ends with nothing waiting") end
  end
  for e=0,d.n-1 do
    local k=kinds[mod]:sub(e+1,e+1)
    if k=="e" then input(e,20+e,1,sf.turn,"encoder") input(e,20+e,127,sf.turn,"encoder") end
    if k=="e" or k=="b" then
      local cc=k=="b" and 40+e-8 or 40+e
      input(e,cc,127,sf.press,"button") input(e,cc,0,sf.press,"button")
    end
    if k=="p" or k=="f" then
      input(e,k=="p" and 20+e or 60+e-4,73,sf.move,"pot")
    end
  end
  d:receive(frame(67,role,session,2,{1,d.n-1,7,99}))
  check(sf.state().led[d.n-1]==7,"FEEDBACK reaches last physical control")
  -- (revision 4) GLIDE: steady green; a pulse (ARMED) sent again while it runs is not begun again
  d:receive(frame(67,role,session,3,{1,0,18,40}))
  local la=d.leds[L0][1]
  check(sf.state().led[0]==18 and la.rate==0 and la.color[1]==0 and la.color[2]==255,"GLIDE is a steady green (revision 4)")
  d:receive(frame(67,role,session,4,{1,0,8,0}))
  local armedPhase=d.leds[L0][1].phase
  d.leds[L0][1].phase=77
  d:receive(frame(67,role,session,5,{1,0,8,0}))
  check(d.leds[L0][1].phase==77 and armedPhase==0,"a pulse sent again while it runs is not begun again (revision 4)")
  -- (revision 6) HUE: the level is a colour and a brightness; HUE PULSING begins again when its level changes
  d:receive(frame(67,role,session,6,{1,0,23,3*8+7}))
  check(equal(d.leds[L0][1].color,{0,255,0}) and d.leds[L0][1].rate==0 and d.leds[L0][1].phase==30+7*32,"HUE: level/8 the colour, level%8 the brightness (revision 6)")
  d:receive(frame(67,role,session,7,{1,0,24,5*8+3}))
  check(equal(d.leds[L0][1].color,{75,0,255}) and d.leds[L0][1].rate>0,"HUE PULSING: violet, pulsing (revision 6)")
  d.leds[L0][1].phase=77
  d:receive(frame(67,role,session,8,{1,0,24,0}))
  check(equal(d.leds[L0][1].color,{255,0,0}) and d.leds[L0][1].phase==128,"HUE PULSING at a new level begins again, lit (revision 6)")
  -- (revision 7) an EF44: the encoder's state on its fader's LED, the fader's on the encoder's
  if mod==0 then
    d:receive(frame(67,role,session,9,{2,1,2,0,5,1,30}))
    check(equal(d.leds[5][1].color,{255,140,0}) and equal(d.leds[1][1].color,{255,0,0}),"EF44: encoder 2's state on fader 2's LED, the fader's on the encoder's (revision 7)")
  end
  for i=1,7 do d:invoke(sf.tick,d.system) check(d.sent[#d.sent][6]==5,"heartbeat") end
  d:invoke(sf.tick,d.system)
  check(not sf.state().ready and d.sent[#d.sent][6]==1,"eight silent ticks (revision 3) lose session and HELLO again")
  d:receive(frame(65,role,session-1,1,seven(instance,5)))
  check(sf.state().ready and sf.state().ses==session-1,"reconnect handshake")
  d:receive(frame(69,127,0,2,{}))
  check(not sf.state().ready and d.sent[#d.sent][6]==1,"RESYNC resets session and HELLO")
  print("PASS","role "..role,models[mod],"HELLO/WELCOME/OBSERVE/READY, all INPUT families, FEEDBACK, timer and reconnect")
end
print("PASS",checks,firmwareNumbers and "assertions; firmware-number configuration plus source-derived API model"
  or "assertions; source-derived Grid API-surface model")
