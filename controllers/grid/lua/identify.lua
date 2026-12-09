-- SF-000 IDENTIFY, protocol 1. Every turn, move and press is reported to SF-000 (an IDENT frame:
-- module, element, event, value) and lights that control alone, so which element is where on the
-- real module can be written down. It plays nothing.
-- Embedded files bypass Editor's human-to-firmware API translation.
local element = ele or element
local led_color = glc or led_color
local led_value = glp or led_value
local led_timeout = glt or led_timeout
local led_animation_phase_rate_type = glpfs or led_animation_phase_rate_type
local midi_sysex_send = gmss or midi_sysex_send
local function ledIndex(e) return (e.lix or e.led_index)(e) end
local function elementIndex(e) return (e.ind or e.element_index)(e) end
local function encoderValue(e) return (e.eva or e.encoder_value)(e) end
local function buttonValue(e) return (e.bva or e.button_value)(e) end
local function potValue(e) return (e.pva or e.potmeter_value)(e) end
local M = {}
local S

function M.init(self, mod)
  -- EF44, EN16, PBF4 physical controls; exclude the internal System element.
  S = {mod = mod, n = ({8, 16, 12})[mod + 1], seq = 0}
  for e = 0, S.n - 1 do
    local a = ledIndex(element[e])
    for l = 0, 2 do led_color(a, l, 0, 0, 0) led_value(a, l, 0) end
  end
end

function M.report(self, ev, v)
  local e = elementIndex(self)
  for i = 0, S.n - 1 do
    local a = ledIndex(element[i])
    if i == e then
      led_color(a, 1, 255, 140, 0)          -- (amber: the control just touched)
      led_animation_phase_rate_type(a, 1, 0, 8, 2)
      led_timeout(a, 1, 300)
    else
      led_color(a, 1, 0, 0, 0)
      led_timeout(a, 1, 0)
    end
  end
  S.seq = (S.seq + 1) & 16383
  local f = {240, 125, 83, 71, 1, 6, 127, 0, 0, 0, S.seq & 127, (S.seq >> 7) & 127, 4, S.mod, e, ev, v & 127}
  local c = 0
  for i = 5, #f do c = c + f[i] end
  f[#f + 1] = c & 127
  f[#f + 1] = 247
  midi_sysex_send(table.unpack(f))
end

function M.turn(self) M.report(self, 2, encoderValue(self)) end
function M.press(self) M.report(self, 3, buttonValue(self)) end
function M.move(self) M.report(self, 1, potValue(self)) end
return M
