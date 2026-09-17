-- Run from the project root: lua tests/controls.lua
package.path = 'src/?.lua;src/?/init.lua;' .. package.path

local settings = require 'lua.settings'
local state = require 'lua.state'
local denoise = require 'lua.denoise'

local filter_calls = {}
local mock_mp = {
    commandv = function(...) filter_calls[#filter_calls + 1] = { ... } end,
    command_native = function() return { status = 1 } end,
}

local config = settings.normalize({})
assert(config.processing.angle == 0 and config.processing.crop == 'intelligent')
assert(config.processing.scale == 1.5 and not config.processing.stabilize)
assert(config.processing.strength == .8 and config.processing.smoothing == .25 and config.processing.margin == .1)
assert(config.processing.shadows.exposure == 0 and config.processing.midtones.saturation == 1 and config.processing.highlights.sharpness == 0)
assert(not config.denoise.enabled, 'denoise defaults disabled')

local module = denoise.new(mock_mp)
module:apply(config)
assert(#filter_calls == 0, 'disabled denoise does not touch unrelated filters')
config.denoise.enabled = true
config.denoise.luma_spatial = 1
module:apply(config)
assert(#filter_calls == 5 and filter_calls[1][2] == 'add', 'adds named filter once')
assert(filter_calls[1][3] == '@ugreen-denoise:lavfi=[hqdn3d]', 'initializes hqdn3d before commands')
for index = 2, 5 do assert(filter_calls[index][1] == 'vf-command') end
assert(filter_calls[2][2] == '@ugreen-denoise' and filter_calls[2][3] == 'luma_spatial' and filter_calls[2][4] == '1')
assert(filter_calls[4][3] == 'luma_tmp' and filter_calls[5][3] == 'chroma_tmp', 'maps Lua temporal fields to FFmpeg option names')
module:apply(config)
assert(#filter_calls == 5, 'unchanged denoise config must not duplicate the filter')
config.denoise.luma_spatial = 1.25
module:apply(config)
assert(#filter_calls == 9 and filter_calls[6][1] == 'vf-command', 'edits use live filter commands')
config.denoise.enabled = false
module:apply(config)
assert(#filter_calls == 10 and filter_calls[10][2] == 'remove', 'disable removes named filter')

local zero_calls = {}
local zero_module = denoise.new({ commandv = function(...) zero_calls[#zero_calls + 1] = { ... } end })
local zero_config = settings.normalize({ denoise = { enabled = true, luma_spatial = .0000005 } })
zero_module:apply(zero_config)
assert(zero_config.denoise.luma_spatial == 0 and #zero_calls == 0, 'all zero denoise strengths bypass the filter')

local fallback_calls = {}
local fallback = denoise.new({
    commandv = function(command, operation, value)
        fallback_calls[#fallback_calls + 1] = { command, operation, value }
        if command == 'vf-command' then return nil, 'unsupported by hqdn3d' end
    end,
})
local fallback_config = settings.normalize({ denoise = { enabled = true, luma_spatial = 1.25 } })
assert(fallback:apply(fallback_config), 'unsupported command falls back to labeled replacement')
assert(#fallback_calls == 3 and fallback_calls[3][1] == 'vf' and fallback_calls[3][2] == 'add')
assert(fallback_calls[1][3]:match('^@ugreen%-denoise:') and fallback_calls[3][3]:match('^@ugreen%-denoise:'), 'replacement keeps the filter label')
fallback_config.denoise.chroma_temporal = 1
assert(fallback:apply(fallback_config) and #fallback_calls == 4 and fallback_calls[4][1] == 'vf', 'known unsupported command replaces only the labeled filter')

local retries = 0
local flaky = denoise.new({
    commandv = function(command, operation)
        retries = retries + 1
        if command == 'vf-command' then return nil, 'unsupported by hqdn3d' end
        if command == 'vf' and operation == 'add' and retries == 3 then return nil, 'simulated replacement failure' end
    end,
})
assert(not flaky:apply(fallback_config), 'failed replacement is reported')
assert(flaky:apply(fallback_config) and retries == 4, 'failed replacement retries without a duplicate filter')

local fake_utils = { parse_json = function() error('bad JSON') end, format_json = function() return '{}' end }
local failed = state.new(mock_mp, fake_utils, '/dev/null/ugreen-state.json')
local ok, saved = pcall(function() return failed:save_runtime(config) end)
assert(ok and not saved, 'state write failure is safe and does not crash controls')

config.denoise.enabled = false
local candidate = settings.copy(config)
candidate.processing.angle = 361
candidate.processing.margin = 4
candidate.processing.shadows.exposure = -8
candidate.denoise.luma_spatial = -1
candidate.denoise.chroma_spatial = .0000005
candidate.processing.scale = 0 / 0
candidate.processing.midtones.sharpness = math.huge
candidate = settings.normalize(candidate)
assert(candidate.processing.angle == 1 and candidate.processing.margin == .25 and candidate.processing.scale == 1.5)
assert(candidate.processing.shadows.exposure == -4 and candidate.denoise.luma_spatial == 0)
assert(candidate.denoise.chroma_spatial == 0, 'sub-epsilon denoise strengths coerce to zero')
assert(candidate.processing.midtones.sharpness == 0, 'non-finite values fall back to neutral defaults')
local reset_probe = settings.copy(candidate)
reset_probe.processing.scale = 1.75
assert(not settings.requires_reset(candidate, reset_probe), 'grading/scale updates preserve tracking history')
reset_probe.processing.stabilize = true
assert(settings.requires_reset(candidate, reset_probe), 'stabilizer transition resets tracking history')
reset_probe.processing.stabilize = candidate.processing.stabilize
reset_probe.denoise.enabled = true
assert(settings.requires_reset(candidate, reset_probe), 'denoise transition resets tracking history')

print('PASS: processing schema, hqdn3d replacement, normalization, and safe state failures')
