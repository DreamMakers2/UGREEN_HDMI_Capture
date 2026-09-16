-- Run from the project root: lua tests/recovery.lua
local now, position, paused = 0, nil, false
local events, keys, commands = {}, {}, {}
local size = '1920x1080'
local timer
package.preload.mp = function()
    return {
        get_time = function() return now end,
        get_property_number = function() return position end,
        get_property_bool = function() return paused end,
        get_property_native = function() return {video_size = size} end,
        osd_message = function() end,
        commandv = function(...) commands[#commands + 1] = {...} end,
        add_key_binding = function(key, _, fn) keys[key] = fn end,
        register_event = function(name, fn) events[name] = fn end,
        add_periodic_timer = function(_, fn) timer = fn end,
    }
end
dofile('src/recovery.lua')

local function tick(seconds, value)
    now = now + seconds
    position = value
    timer()
end

tick(8, nil)
assert(#commands == 0, 'allow startup lock time')
tick(2, nil)
assert(#commands == 1, 'recover when startup never produces playback')
tick(2, nil)
assert(#commands == 1, 'do not retry in a tight loop')
events['start-file']()
for i = 1, 20 do tick(2, i) end
assert(#commands == 1, 'timestamp progress must not reconnect a still image')
for _ = 1, 5 do tick(2, 20) end
assert(#commands == 2, 'recover a stalled timestamp')

paused = true
for _ = 1, 10 do tick(2, 20) end
assert(#commands == 2, 'pause must not reconnect')
paused = false
tick(2, 21)
assert(#commands == 2, 'resume must not reconnect')

events['end-file']({reason = 'stop'})
tick(20, nil)
assert(#commands == 2, 'respect deliberate stop')
keys.r()
assert(#commands == 3, 'manual reconnect after stop')
assert(commands[3][1] == 'quit' and commands[3][2] == 10)

for _, reason in ipairs({'error', 'eof'}) do
    events['start-file']()
    events['end-file']({reason = reason})
    local before = #commands
    tick(10, nil)
    assert(#commands == before + 1, 'recover from ' .. reason)
end

keys.F2()
assert(commands[#commands][2] == 11, 'switch to compatibility')
size = '1280x720'
keys.r()
assert(commands[#commands][2] == 11, 'reconnect preserves compatibility')
keys.F2()
assert(commands[#commands][2] == 10, 'switch back to full HD')
print('PASS: startup, progress, stall, pause, stop, retry, EOF, and mode switching')
