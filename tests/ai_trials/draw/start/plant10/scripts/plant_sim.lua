-- Stand-in for the PLC and the plant. Runs only while "simulation" is on in project.json.
if tonumber(tag["sys.sim.active"]) ~= 1 and tag["sys.sim.active"] ~= true then return end

local DT = 0.5            -- s, the interval of this script
local PCT_PER_M3H = 1/120 -- % of level per second for 1 m3/h (much faster than a real tank)
local RATED = 45          -- m3/h of one pump

local function clamp(v, lo, hi) return math.max(lo, math.min(hi, v)) end

-- Pumps: a fault drops the command, so a repaired pump does not start by itself.
if tag.sim_p1_fault then tag.p1_cmd = false end
if tag.sim_p2_fault then tag.p2_cmd = false end
-- Only one pump at a time: the one that runs keeps running.
if tag.p1_cmd and tag.p2_cmd then
  if tag.p2_state == 1 then tag.p1_cmd = false else tag.p2_cmd = false end
end
tag.p1_state = tag.sim_p1_fault and 2 or (tag.p1_cmd and 1 or 0)
tag.p2_state = tag.sim_p2_fault and 2 or (tag.p2_cmd and 1 or 0)
tag.v1_state = tag.v1_cmd and 1 or 0

local raw, react = tag.raw_level, tag.react_level
local running = tag.p1_state == 1 or tag.p2_state == 1

-- Feed flow: falls off when the raw tank is nearly empty or the reaction tank nearly full.
local goal = 0
if running then
  goal = RATED * clamp(raw / 10, 0, 1) * clamp((100 - react) / 5, 0, 1)
end
local flow = tag.feed_flow + (goal - tag.feed_flow) * 0.5
if goal > 5 then flow = flow + (math.random() - 0.5) * 0.8 end
if not running and flow < 1 then flow = 0 end
flow = clamp(flow, 0, 200)

local out = 0
if tag.v1_state == 1 then out = 70 * math.sqrt(react / 100) end

tag.feed_flow = flow
tag.raw_level = clamp(raw + (tag.raw_inflow - flow) * PCT_PER_M3H * DT, 0, 100)
tag.react_level = clamp(react + (flow - out) * PCT_PER_M3H * DT, 0, 100)

-- pH: acid raw water pulls it down while feeding, the treatment brings it back to 7.
local ph_goal = flow > 5 and 6.7 or 7.1
tag.react_ph = clamp(tag.react_ph + (ph_goal - tag.react_ph) * 0.03 + (math.random() - 0.5) * 0.02, 0, 14)
