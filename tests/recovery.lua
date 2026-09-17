-- Run from the project root: lua tests/recovery.lua
local now, paused, position, size = 0, false, nil, '1920x1080'
local mouse_x, mouse_y = 0, 0
local osd_width, osd_height = 1280, 720
local commands, filters, native_writes, osd = {}, {}, {}, {}
local keys, forced, forced_stack, forced_names, events, timers = {}, {}, {}, {}, {}, {}
local fullscreen = true

local mp = {
    get_script_directory = function() return 'src' end,
    get_time = function() return now end,
    get_property_bool = function(name) return name == 'pause' and paused or (name == 'fullscreen' and fullscreen) end,
    get_property_number = function(name) return name == 'time-pos' and position or nil end,
    get_property_native = function(name, fallback)
        if name == 'demuxer-lavf-o' then return { video_size = size } end
        return fallback
    end,
    set_property_native = function(name, value) native_writes[#native_writes + 1] = { name, value } end,
    set_property_bool = function(name, value) if name == 'fullscreen' then fullscreen = value end end,
    commandv = function(...)
        local call = { ... }
        filters[#filters + 1] = call
        if call[1] == 'quit' then commands[#commands + 1] = call end
    end,
    command = function(value) commands[#commands + 1] = { value } end,
    add_key_binding = function(key, name, fn) keys[key] = fn end,
    add_forced_key_binding = function(key, name, fn)
        forced_stack[key] = forced_stack[key] or {}
        forced_stack[key][#forced_stack[key] + 1] = { name = name, fn = fn }
        forced_names[name] = key
        forced[key] = fn
    end,
    remove_key_binding = function(name)
        local key = forced_names[name]
        if not key then return end
        local stack = forced_stack[key]
        for index = #stack, 1, -1 do if stack[index].name == name then table.remove(stack, index); break end end
        forced[key] = stack[#stack] and stack[#stack].fn or nil
        forced_names[name] = nil
    end,
    register_event = function(name, fn) events[name] = fn end,
    add_periodic_timer = function(_, fn) timers[#timers + 1] = fn end,
    get_osd_size = function() return osd_width, osd_height end,
    get_mouse_pos = function() return mouse_x, mouse_y end,
    set_osd_ass = function(_, _, text) osd[#osd + 1] = text end,
    osd_message = function() end,
}

package.preload.mp = function() return mp end
package.preload['mp.utils'] = function()
    return { parse_json = function() return {} end, format_json = function() return '{}' end }
end
package.preload['mp.assdraw'] = function()
    return {
        ass_new = function()
            local ass = { text = '' }
            function ass:new_event() if #self.text > 0 then self.text = self.text .. '\n' end end
            function ass:append(value) self.text = self.text .. value end
            function ass:draw_start() self.text = self.text .. '{draw}' end
            function ass:draw_stop() self.text = self.text .. '{enddraw}' end
            function ass:rect_cw() self.text = self.text .. 'rect' end
            return ass
        end,
    }
end

dofile('src/recovery.lua')

local function tick(seconds, value)
    now = now + seconds
    position = value
    timers[1]()
end

assert(native_writes[1][1] == 'ugreen-processing', 'publish initial native processing state')
local defaults = native_writes[1][2]
assert(defaults.angle == 0 and defaults.crop == 'intelligent' and defaults.scale == 1.5)
assert(defaults.stabilize == false and defaults.strength == .8 and defaults.smoothing == .25 and defaults.margin == .1)

forced.MBTN_RIGHT()
local opened = #osd
forced.MBTN_RIGHT()
assert(#osd == opened, 'right click is idempotent')
forced.MBTN_RIGHT_DBL()
assert(#commands == 0, 'right double click is ignored')

-- The third panel row is Scale. Click its centre, then use normal and fine wheels.
mouse_x, mouse_y = 776.5, 155
forced.MBTN_LEFT()
local clicked_scale = native_writes[#native_writes][2].scale
assert(math.abs(clicked_scale - 1.75) < .002, 'left click hits scale slider')
assert(native_writes[#native_writes][2].reset == 0, 'scale tweaks preserve stabilization history')
forced.WHEEL_UP()
assert(native_writes[#native_writes][2].scale == clicked_scale + .01, 'wheel uses .01 increment')
forced['Shift+WHEEL_UP']()
assert(native_writes[#native_writes][2].scale == clicked_scale + .011, 'shift wheel uses .001 increment')
forced.ENTER()
forced['1']()
forced['.']()
forced['7']()
forced['2']()
forced['3']()
forced.ENTER()
assert(native_writes[#native_writes][2].scale == 1.723, 'numeric entry accepts intermediate scale values')
osd_width, osd_height = 360, 360
forced.PGDWN()
assert(#osd > opened and osd[#osd] ~= '', 'small viewports page the control list')
mouse_x, mouse_y = 330, 300
local commands_before_name = #commands
forced.MBTN_LEFT()
forced.r()
forced['2']()
forced.ENTER()
assert(#commands == commands_before_name, 'preset name capture intercepts reconnect keys')
osd_width, osd_height = 1280, 720

forced.ESC()
assert(osd[#osd] == '', 'escape closes an open panel')
assert(fullscreen, 'closing panel does not leave fullscreen')
forced.ESC()
assert(not fullscreen, 'second escape leaves fullscreen only')
forced.SPACE()
assert(commands[#commands][1] == 'cycle pause', 'space remains deliberate pause control')

events['start-file']()
tick(8, nil)
tick(2, nil)
assert(#commands == 2, 'stalled startup reconnects once after ten seconds') -- pause plus quit
tick(2, nil)
assert(#commands == 2, 'do not retry in a tight loop')
events['start-file']()
for i = 1, 20 do tick(2, i) end
assert(#commands == 2, 'timestamp progress must not reconnect a still image')
for _ = 1, 5 do tick(2, 20) end
assert(#commands == 3, 'recover a stalled timestamp')
paused = true
for _ = 1, 10 do tick(2, 20) end
assert(#commands == 3, 'pause must not reconnect')
paused = false
tick(2, 21)
assert(#commands == 3, 'resume must not reconnect')
events['end-file']({ reason = 'stop' })
tick(20, nil)
assert(#commands == 3, 'respect deliberate stop')
forced.r()
assert(commands[#commands][1] == 'quit' and commands[#commands][2] == 10, 'manual reconnect after stop')
for _, reason in ipairs({ 'error', 'eof' }) do
    events['start-file']()
    events['end-file']({ reason = reason })
    local before = #commands
    tick(10, nil)
    assert(#commands == before + 1, 'recover from ' .. reason)
end
forced.F2()
assert(commands[#commands][2] == 11, 'switch to compatibility')
size = '1280x720'
forced.r()
assert(commands[#commands][2] == 11, 'reconnect preserves compatibility')
forced.F2()
assert(commands[#commands][2] == 10, 'switch back to full HD')

print('PASS: recovery watchdog, explicit input controls, fullscreen escape, and fresh-process modes')
