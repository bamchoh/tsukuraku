-- Every 100 ms. Measures the longest time between two runs of this script in the last second
-- (loop_ms: 100 when the device keeps up, more when it is busy), and while the screen
-- "perf_num" is shown changes all 120 numbers on it (each number is a tag of its own).

if not Q then
  Q = { last = millis(), worst = 0, t0 = millis(), writes = 0, names = {}, v = {} }
  for i = 1, 120 do Q.names[i] = string.format("n%03d", i) end
end
local now = millis()
local gap = now - Q.last
Q.last = now
if gap > Q.worst then Q.worst = gap end

if current_screen() == "perf_num" then
  local names, v = Q.names, Q.v
  for i = 1, 120 do
    local x = v[i] or tag[names[i]]
    x = (x + math.random(1, 97) * (i % 7 + 1)) % 1000
    v[i] = x
    tag[names[i]] = x
  end
  Q.writes = Q.writes + 120
end

if now - Q.t0 >= 1000 then
  tag.loop_ms = Q.worst
  tag.perf_rate = math.floor(Q.writes * 1000 / (now - Q.t0) + 0.5)
  Q.worst, Q.writes, Q.t0 = 0, 0, now
end

