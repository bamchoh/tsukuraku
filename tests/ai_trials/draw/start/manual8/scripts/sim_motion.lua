-- Stands in for the PLC while there is none: moves the axes and the gripper from the button tags.
-- With a PLC: set the start value of sim_mode to false (or delete this script); the PLC then gives the positions.
local now = millis()
local dt = math.min((now - (sim_last or now)) / 1000, 0.2)
sim_last = now
if not tag.sim_mode then return end

local function move(pos, neg, pos_dir, fast, slow_v, fast_v, max)
  local v = fast and fast_v or slow_v
  local dir = (pos_dir and 1 or 0) - (neg and 1 or 0)
  return math.max(0, math.min(max, pos + dir * v * dt))
end

-- X only while Z is at most 20 mm down from the top
if tag.z_pos <= 20 and (tag.x_jog_left or tag.x_jog_right) then
  tag.x_pos = move(tag.x_pos, tag.x_jog_left, tag.x_jog_right, tag.x_jog_fast, 10, 80, 500)
end
if tag.z_jog_up or tag.z_jog_down then
  tag.z_pos = move(tag.z_pos, tag.z_jog_up, tag.z_jog_down, tag.z_jog_fast, 5, 50, 150)
end

-- The gripper takes 0.6 s; meanwhile it is neither open nor closed
local want = tag.gripper_close and 2 or 1
if tag.gripper_state ~= want then
  if grip_goal ~= want then
    grip_goal = want
    grip_since = now
    tag.gripper_state = 0
  elseif now - grip_since >= 600 then
    tag.gripper_state = want
  end
else
  grip_goal = want
end
