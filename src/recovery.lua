local mp = require 'mp'

local last_position = nil
local last_progress = mp.get_time()
local stopped = false

local function reset_watchdog()
    last_position = nil
    last_progress = mp.get_time()
end

local function reopen(compatibility)
    if compatibility == nil then
        local options = mp.get_property_native('demuxer-lavf-o', {})
        compatibility = options.video_size == '1280x720'
    end
    stopped = true
    reset_watchdog()
    -- Reopen in a fresh process. Replacing a live V4L2 file in mpv/FFmpeg 9
    -- can free buffers still held by the decoder and crash the player.
    mp.commandv('quit', compatibility and 11 or 10)
end

mp.add_key_binding('r', 'reconnect', reopen)
mp.add_key_binding('F2', 'compatibility', function()
    local options = mp.get_property_native('demuxer-lavf-o', {})
    reopen(options.video_size ~= '1280x720')
end)

mp.register_event('start-file', function()
    stopped = false
    reset_watchdog()
end)
mp.register_event('end-file', function(event)
    -- Deliberate stop/quit must not cause an automatic reopen.
    stopped = event.reason ~= 'error' and event.reason ~= 'eof'
end)
mp.register_event('file-loaded', function()
    mp.osd_message('R: reconnect   F2: compatibility mode', 4)
end)

-- A still BIOS screen is valid: its playback timestamp still advances.
-- Allow ten seconds for HDMI lock/startup errors before reopening, and never
-- restart on a single bad JPEG or on intentionally paused playback.
mp.add_periodic_timer(2, function()
    if stopped or mp.get_property_bool('pause', false) then
        reset_watchdog()
        return
    end
    local position = mp.get_property_number('time-pos')
    if position ~= nil and position ~= last_position then
        last_position = position
        last_progress = mp.get_time()
    elseif mp.get_time() - last_progress >= 10 then
        reopen()
    end
end)
