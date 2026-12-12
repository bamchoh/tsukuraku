-- The water treatment plant of the demo. No PLC is connected: this script plays the plant
-- every 200 ms and fills the tags the screens show (the simulation section moves the raw
-- water turbidity, the pH and the demand of the town).
--
-- River -> raw water tank -> pump P1 -> valve V1 (chemical dosing) -> filter -> clean water
-- tank -> pump P2 -> town. P1 fills the clean tank while it has room (on below 80 %, off above 92 %).

if not P then P = { last = millis(), fill = false } end
local now = millis()
local dt = (now - P.last) / 1000
P.last = now
if dt <= 0 or dt > 2 then dt = 0.2 end

local function toward(v, target, rate)
  if v < target then return math.min(target, v + rate * dt) end
  return math.max(target, v - rate * dt)
end
local function clamp(v, lo, hi) return math.max(lo, math.min(hi, v)) end

local run = tag.plant_run
local raw, clean = tag.lvl_raw, tag.lvl_clean

if not run then P.fill = false
elseif clean < 80 then P.fill = true
elseif clean > 92 then P.fill = false end

local p1 = run and P.fill and raw > 5
local p2 = run and clean > 8 and not tag.p2_fault
tag.p1_run = p1
tag.v1_open = p1
tag.p2_run = p2
tag.dose_on = p1 and tag.dose_run

-- flows (m3/h): follow the setpoint / the demand, with a little noise while they run
local fin = toward(tag.flow_in, p1 and tag.flow_sp or 0, 30)
local demand = tag.demand * (tag.p2_boost and 1.25 or 1)
local fout = toward(tag.flow_out, p2 and demand or 0, 30)
if fin > 1 then fin = fin + (math.random() - 0.5) * 0.8 end
if fout > 1 then fout = fout + (math.random() - 0.5) * 0.8 end
fin, fout = math.max(0, fin), math.max(0, fout)
tag.flow_in = fin
tag.flow_out = fout

-- levels (%): the river comes in while the plant runs, less as the tank fills
local intake = run and clamp((96 - raw) * 4, 0, 95) or 0
local K = 0.015
tag.lvl_raw = clamp(raw + (intake - fin) * K * dt, 0, 100)
tag.lvl_clean = clamp(clean + (fin - fout) * K * dt, 0, 100)

-- chemical tank: used while dosing, refilled when low
local chem = tag.chem_lvl
if tag.dose_on then chem = chem - 0.4 * dt end
if chem < 15 then chem = 90 end
tag.chem_lvl = chem

-- turbidity of the clean water (NTU): good with dosing, bad without it (only while water flows)
if p1 then
  local target = tag.turb_raw * (tag.dose_on and 0.01 or 0.08)
  local t = tag.turb_out
  t = t + (target - t) * math.min(1, dt / 3) + (math.random() - 0.5) * 0.004
  tag.turb_out = math.max(0, t)
end
tag.turb_bad = tag.turb_out > tag.turb_hi

-- 0 stopped, 1 running, 2 running with P2 in fault
local state = 0
if run then state = tag.p2_fault and 2 or 1 end
tag.plant_state = state
