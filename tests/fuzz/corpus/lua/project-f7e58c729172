-- The auto demo. Every 500 ms. While demo_on is true (the button "自動デモ" in the header) it
-- shows one screen after the other, 9 s each, and makes something happen on each: the plant
-- stops and starts, the animation grows, the setpoint moves, a recipe is written, dosing stops
-- (the turbidity rises), the pump P2 fails and is repaired, the alarms are acknowledged.
-- A touch anywhere on the screen stops it (the panel "demo_overlay" of each screen); what the
-- demo left changed is put back then.

local STEPS = { "overview", "perf_num", "perf_anim", "gauges", "setup", "alarms" }
local TICKS = 18                                   -- 18 x 500 ms = 9 s a screen
local RECIPES = { "節水", "高負荷", "標準" }

if not D then D = { on = false, cycle = 0, stopped = false, dose = false, fault = false } end

local function act(name, t)
  if name == "overview" then
    if t == 2 and tag.plant_run then tag.plant_run = false; D.stopped = true end
    if t == 8 and D.stopped then tag.plant_run = true; D.stopped = false end
  elseif name == "perf_anim" then
    if t == 0 then tag.anim_level = 1 elseif t == 6 then tag.anim_level = 2 elseif t == 12 then tag.anim_level = 3 end
  elseif name == "gauges" then
    if t == 3 then tag.flow_sp = 110 elseif t == 11 then tag.flow_sp = 60 end
  elseif name == "setup" then
    if t == 4 then call("recipe.write", "plant," .. RECIPES[D.cycle % #RECIPES + 1]) end
    if t == 12 and tag.dose_run then tag.dose_run = false; D.dose = true end
  elseif name == "alarms" then
    if t == 2 and not tag.p2_fault then tag.p2_fault = true; D.fault = true end
    if t == 8 then call("alarm.ack_all", "") end
    if t == 11 and D.fault then tag.p2_fault = false; D.fault = false end
    if t == 13 and D.dose then tag.dose_run = true; D.dose = false end
    if t == 16 then call("alarm.ack_all", "") end
  end
end

if tag.demo_on then
  local step, t = tag.demo_step, tag.demo_tick
  if not D.on then                                 -- just started: begin with the screen shown now
    D.on = true
    step, t = 0, 0
    local cur = current_screen()
    for i, s in ipairs(STEPS) do if s == cur then step = i - 1 end end
  end
  local name = STEPS[step + 1]
  if t == 0 and current_screen() ~= name then goto_screen(name) end
  act(name, t)
  t = t + 1
  if t >= TICKS then
    t = 0
    step = (step + 1) % #STEPS
    if step == 0 then D.cycle = D.cycle + 1 end
  end
  tag.demo_step = step
  tag.demo_tick = t
elseif D.on then                                   -- just stopped: put back what the demo changed
  D.on = false
  if D.stopped then tag.plant_run = true end
  if D.dose then tag.dose_run = true end
  if D.fault then tag.p2_fault = false end
  D.stopped, D.dose, D.fault = false, false, false
  tag.demo_tick = 0
end
