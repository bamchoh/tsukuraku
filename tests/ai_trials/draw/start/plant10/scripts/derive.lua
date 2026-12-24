-- What the screen shows, worked out from the states and values. Stays in use with a real PLC.
local p1, p2 = tag.p1_state, tag.p2_state
local moving = tag.feed_flow > 0.5

tag.flow_in = tag.raw_inflow > 0.5
tag.flow_p1 = p1 == 1 and moving
tag.flow_p2 = p2 == 1 and moving
tag.flow_feed = tag.flow_p1 or tag.flow_p2
tag.flow_out = tag.v1_state == 1 and tag.react_level > 0.5

-- Only one pump at a time.
local busy1 = p1 == 1 or tag.p1_cmd
local busy2 = p2 == 1 or tag.p2_cmd
tag.p1_can_start = p1 == 0 and not busy1 and not busy2
tag.p2_can_start = p2 == 0 and not busy2 and not busy1
tag.p1_note = p1 == 2 and 2 or (busy2 and 1 or 0)
tag.p2_note = p2 == 2 and 2 or (busy1 and 1 or 0)
