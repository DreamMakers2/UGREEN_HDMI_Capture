local mp = require 'mp'
local utils = require 'mp.utils'

local script_dir = mp.get_script_directory and mp.get_script_directory()
if not script_dir then
    local source = debug.getinfo(1, 'S').source
    script_dir = source:match('^@(.+)/[^/]+$')
end
if script_dir then
    package.path = script_dir .. '/?.lua;' .. script_dir .. '/?/init.lua;' .. package.path
end

local settings = require 'lua.settings'
local state = require 'lua.state'
local denoise = require 'lua.denoise'
local controls_module = require 'lua.controls'

local store = state.new(mp, utils, os.getenv('UGREEN_SESSION_STATE'))
local controls = controls_module.new(mp, settings, store, denoise.new(mp), store:load_runtime())
controls:install_bindings()
if mp.observe_property then
    mp.observe_property('vo-configured', 'bool', function(_, ready)
        if ready then controls:publish() end
    end)
end

if mp.register_script_message then
    mp.register_script_message('ugreen-save-preset', function(name) controls:save_preset(name) end)
    mp.register_script_message('ugreen-load-preset', function(name) controls:load_preset(name) end)
end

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
    -- Reopen in a fresh process. Replacing the live V4L2 file in mpv/FFmpeg 9
    -- can free decoder-held buffers and crash the player.
    mp.commandv('quit', compatibility and 11 or 10)
end

mp.add_forced_key_binding('r', 'reconnect', reopen)
mp.add_forced_key_binding('F2', 'compatibility', function()
    local options = mp.get_property_native('demuxer-lavf-o', {})
    reopen(options.video_size ~= '1280x720')
end)

mp.register_event('start-file', function()
    stopped = false
    reset_watchdog()
end)

mp.register_event('end-file', function(event)
    -- Deliberate stop/quit must not cause automatic reopen.
    stopped = event.reason ~= 'error' and event.reason ~= 'eof'
end)

mp.register_event('file-loaded', function()
    controls:publish()
    mp.osd_message('R: reconnect  F2: compatibility  Right click: processing', 4)
end)

-- A still BIOS screen is valid because its playback timestamp advances. Allow
-- ten seconds for HDMI lock/startup; never restart while deliberately paused.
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
