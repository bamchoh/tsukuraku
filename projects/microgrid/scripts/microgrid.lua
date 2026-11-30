-- AURORA MICROGRID: the simulated day and the plant (runs every 200 ms).
-- AUTO: a day passes in 3 minutes and tells its story by itself: the sun rises, a storm comes in the
-- afternoon (the turbines cut out), the city lights up in the evening and the REPORT screen is shown
-- at night. A touch makes it manual (the day stops, NIGHT / STORM are the operator's); 45 s without
-- a touch and AUTO comes back.
local function on(v) return v == true or (type(v) == 'number' and v ~= 0) end
local function clamp(v, a, b) if v < a then return a elseif v > b then return b end return v end
local function bump(h, c, w) local d = (h - c) / w return math.exp(-d * d) end
local dt, now = 0.2, millis()
local SPEED = 8                                   -- simulated minutes per second: 24 h in 3 min

-- touch -> manual; back to AUTO after 45 s without a touch
if on(tag.touched) then tag.touched = false; tag.auto = false; tag.manual_ms = now end
if not on(tag.auto) and tag.manual_ms > 0 and now - tag.manual_ms > 45000 then tag.auto = true end
if on(tag.auto) then tag.manual_ms = 0 end
local auto = on(tag.auto)

-- the clock of the simulated day
local m = tag.sim_min
if prev_night == nil then prev_night = on(tag.night) end
if auto then
  m = m + dt * SPEED
else
  -- manual: the day stands still; NIGHT moves it to 23:00 or back to noon
  if on(tag.night) ~= prev_night then m = on(tag.night) and 23 * 60 or 12 * 60 end
end
if m >= 1440 then
  m = m - 1440; tag.day = tag.day + 1
  for i = 0, 11 do tag["ew" .. i] = 0; tag["es" .. i] = 0 end
  tag.ew_day = 0; tag.es_day = 0; tag.ed_day = 0; tag.ex_day = 0
  for u = 1, 3 do tag["t" .. u .. "_mwh"] = 0 end
end
local prev_m = tag.sim_min
tag.sim_min = m
local h = m / 60
tag.clock = string.format("%02d:%02d", math.floor(h), math.floor(m % 60))
if auto then tag.night = h < 6 or h >= 19 end
prev_night = on(tag.night)
if h < 5 or h >= 20 then tag.sky = 0 elseif h < 7 or h >= 18 then tag.sky = 1 else tag.sky = 2 end
if on(tag.night) and tag.sky == 2 then tag.sky = 0 end

-- the story of the day
local function crossed(at) return prev_m < at * 60 and m >= at * 60 end
if auto then
  tag.storm = h >= 13 and h < 16
  if crossed(20.5) and current_screen() == "grid" then goto_screen("report") end
  if crossed(23) and current_screen() == "report" then goto_screen("grid") end
end

-- weather and the city
local storm = on(tag.storm)
tag.wind_target = storm and 29 or (8.5 + 3.5 * math.sin(2 * math.pi * (m / 1440) * 2 + 1))
local sun = 0
if h > 6 and h < 19 then sun = math.sin(math.pi * (h - 6) / 13) ^ 1.3 end
if on(tag.night) then sun = 0 end
if storm then sun = sun * 0.3 end
local solar = clamp(430 * sun + (sun > 0 and (math.random() - 0.5) * 12 or 0), 0, 450)
tag.solar_kw = tag.solar_kw + (solar - tag.solar_kw) * 0.15
local demand = 470 + 130 * bump(h, 8, 1.5) + 90 * bump(h, 13, 3) + 300 * bump(h, 19.5, 2.2) + (math.random() - 0.5) * 16
tag.demand_kw = tag.demand_kw + (demand - tag.demand_kw) * 0.2

-- the turbines: power curve, storm protection above 25 m/s (back below 21)
local ws = tag.wind_speed
local cut = on(tag.wind_cutout)
if cut then cut = ws > 21 else cut = ws > 25 end
if on(tag.wind_cutout) and not cut and auto then call("alarm.ack_all", "") end
tag.wind_cutout = cut
local p = 0
if not cut and ws > 3 then p = math.min(620, 620 * ((ws - 3) / 9) ^ 3) end
tag.wind_kw = p
if p <= 0 then tag.wind_level = 0 elseif ws < 7 then tag.wind_level = 1 elseif ws < 13 then tag.wind_level = 2 else tag.wind_level = 3 end
if cut then tag.wind_state = 2 elseif p > 0 then tag.wind_state = 1 else tag.wind_state = 0 end
local share = { 0.36, 0.33, 0.31 }
local hours = dt * SPEED / 60                     -- simulated hours of this step
for u = 1, 3 do
  local k = "t" .. u .. "_"
  tag[k .. "rpm"] = (p > 0) and math.min(16, ws * 1.25) * (1 + (u - 2) * 0.03) or 0
  tag[k .. "kw"] = p * share[u]
  tag[k .. "pitch"] = cut and 90 or (ws > 12 and math.min(30, (ws - 12) * 3) or 2)
  tag[k .. "temp"] = 36 + p * share[u] / 18 + u * 0.7
  tag[k .. "mwh"] = tag[k .. "mwh"] + p * share[u] * hours / 1000
end
local s = clamp(math.floor(tag.sel_unit), 1, 3)
tag.sel_rpm = tag["t" .. s .. "_rpm"]; tag.sel_kw = tag["t" .. s .. "_kw"]
tag.sel_pitch = tag["t" .. s .. "_pitch"]; tag.sel_temp = tag["t" .. s .. "_temp"]

-- balance: the battery takes what it can (200 kW), the grid the rest
local gen = p + tag.solar_kw
tag.gen_kw = gen
local bal = gen - tag.demand_kw
local soc = tag.battery_soc
local b = 0
if bal > 0 and soc < 99.5 then b = math.min(bal, 200) elseif bal < 0 and soc > 5 then b = math.max(bal, -200) end
soc = clamp(soc + b * dt * 0.0006, 0, 100)
tag.battery_soc = soc; tag.battery_kw = b; tag.battery_abs = math.abs(b)
if b > 1 then tag.battery_state = 1 elseif b < -1 then tag.battery_state = 2 else tag.battery_state = 0 end
for i = 1, 8 do
  local k = "m" .. i .. "_"
  tag[k .. "soc"] = clamp(soc + math.sin(i * 1.7) * 1.2, 0, 100)
  tag[k .. "t"] = 24 + math.abs(b) / 45 + math.sin(i * 2.3) * 0.8 + (math.random() - 0.5) * 0.1
  tag[k .. "v"] = 3.18 + soc / 100 * 0.2 + b / 20000 + math.sin(i * 0.9) * 0.004
end
local g = bal - b
tag.grid_kw = g; tag.grid_abs = math.abs(g)
if g > 5 then tag.grid_dir = 1 elseif g < -5 then tag.grid_dir = 2 else tag.grid_dir = 0 end
local f = 50 + g * 0.0004 + (math.random() - 0.5) * 0.03
tag.grid_freq = tag.grid_freq + (f - tag.grid_freq) * 0.25

-- the energy of the day (MWh), per 2 hours
if auto or m ~= prev_m then
  local slot = math.floor(h / 2)
  tag["ew" .. slot] = tag["ew" .. slot] + p * hours / 1000
  tag["es" .. slot] = tag["es" .. slot] + tag.solar_kw * hours / 1000
  tag.ew_day = tag.ew_day + p * hours / 1000
  tag.es_day = tag.es_day + tag.solar_kw * hours / 1000
  tag.ed_day = tag.ed_day + tag.demand_kw * hours / 1000
  tag.ex_day = tag.ex_day + math.max(0, g) * hours / 1000
  if tag.ed_day > 0 then tag.share_day = clamp(100 * (tag.ew_day + tag.es_day - tag.ex_day) / tag.ed_day, 0, 100) end
end
