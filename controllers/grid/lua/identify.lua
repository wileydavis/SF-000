-- SF-000 IDENTIFY, protocol 1. Every turn, move and press is reported to SF-000 (an IDENT frame:
-- module, element, event, value) and lights that control alone, so which element is where on the
-- real module can be written down. It plays nothing.
local M = {}
local S

function M.init(self, mod)
  S = {mod = mod, n = element_count(), seq = 0}
  for e = 0, S.n - 1 do
    local a = element[e]:led_index()
    for l = 0, 2 do led_color(a, l, 0, 0, 0) led_value(a, l, 0) end
  end
end

function M.report(self, ev, v)
  local e = self:element_index()
  for i = 0, S.n - 1 do
    local a = element[i]:led_index()
    if i == e then
      led_color(a, 1, 255, 230, 0)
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

function M.turn(self) M.report(self, 2, self:encoder_value()) end
function M.press(self) M.report(self, 3, self:button_value()) end
function M.move(self) M.report(self, 1, self:potmeter_value()) end
return M
