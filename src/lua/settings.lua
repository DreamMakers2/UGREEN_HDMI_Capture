local M = {}

local crops = { none = true, fit = true, fill = true, intelligent = true }
-- Treat <= 1e-6 as zero for the supported 8-bit capture path. This lets an
-- all-zero denoise configuration bypass hqdn3d and preserve bit-exact frames.
local denoise_epsilon = 0.000001

local function finite(value)
    return type(value) == 'number' and value == value and value ~= math.huge and value ~= -math.huge
end

local function number(value, fallback, low, high)
    value = tonumber(value)
    if not finite(value) then value = fallback end
    if value < low then return low end
    if value > high then return high end
    return value
end

local function boolean(value, fallback)
    if type(value) == 'boolean' then return value end
    return fallback
end

local function copy(value)
    if type(value) ~= 'table' then return value end
    local result = {}
    for key, item in pairs(value) do result[key] = copy(item) end
    return result
end

local function tone(value)
    value = type(value) == 'table' and value or {}
    return {
        exposure = number(value.exposure, 0, -4, 4),
        saturation = number(value.saturation, 1, 0, 2),
        sharpness = number(value.sharpness, 0, 0, 2),
    }
end

local function denoise_strength(value, fallback)
    value = number(value, fallback, 0, 20)
    return value <= denoise_epsilon and 0 or value
end

function M.defaults()
    return {
        processing = {
            angle = 0,
            crop = 'intelligent',
            scale = 1.5,
            stabilize = false,
            strength = 0.8,
            smoothing = 0.25,
            margin = 0.1,
            reset = 0,
            shadows = tone(),
            midtones = tone(),
            highlights = tone(),
        },
        denoise = {
            enabled = false,
            luma_spatial = 0,
            chroma_spatial = 0,
            luma_temporal = 0,
            chroma_temporal = 0,
        },
    }
end

function M.normalize(raw)
    raw = type(raw) == 'table' and raw or {}
    local defaults = M.defaults()
    local processing = type(raw.processing) == 'table' and raw.processing or raw
    local denoise = type(raw.denoise) == 'table' and raw.denoise or {}
    local crop = crops[processing.crop] and processing.crop or defaults.processing.crop
    local raw_angle = tonumber(processing.angle)
    if not finite(raw_angle) then raw_angle = defaults.processing.angle end
    local angle = math.floor(raw_angle + 0.5) % 360

    return {
        processing = {
            angle = angle,
            crop = crop,
            scale = number(processing.scale, defaults.processing.scale, 1.5, 2),
            stabilize = boolean(processing.stabilize, defaults.processing.stabilize),
            strength = number(processing.strength, defaults.processing.strength, 0, 1),
            smoothing = number(processing.smoothing, defaults.processing.smoothing, 0, 2),
            margin = number(processing.margin, defaults.processing.margin, 0, 0.25),
            reset = math.max(0, math.floor(number(processing.reset, 0, 0, 2147483647))),
            shadows = tone(processing.shadows),
            midtones = tone(processing.midtones),
            highlights = tone(processing.highlights),
        },
        denoise = {
            enabled = boolean(denoise.enabled, defaults.denoise.enabled),
            luma_spatial = denoise_strength(denoise.luma_spatial, defaults.denoise.luma_spatial),
            chroma_spatial = denoise_strength(denoise.chroma_spatial, defaults.denoise.chroma_spatial),
            luma_temporal = denoise_strength(denoise.luma_temporal, defaults.denoise.luma_temporal),
            chroma_temporal = denoise_strength(denoise.chroma_temporal, defaults.denoise.chroma_temporal),
        },
    }
end

function M.copy(value) return copy(value) end

function M.processing_equal(left, right)
    local function same_tone(a, b)
        return a.exposure == b.exposure and a.saturation == b.saturation and a.sharpness == b.sharpness
    end
    return left.angle == right.angle and left.crop == right.crop and left.scale == right.scale
        and left.stabilize == right.stabilize and left.strength == right.strength
        and left.smoothing == right.smoothing and left.margin == right.margin
        and same_tone(left.shadows, right.shadows) and same_tone(left.midtones, right.midtones)
        and same_tone(left.highlights, right.highlights)
end

function M.equal(left, right)
    local a, b = left.denoise, right.denoise
    return M.processing_equal(left.processing, right.processing)
        and a.enabled == b.enabled and a.luma_spatial == b.luma_spatial
        and a.chroma_spatial == b.chroma_spatial and a.luma_temporal == b.luma_temporal
        and a.chroma_temporal == b.chroma_temporal
end

-- Resetting motion history is only useful when the stabilizer is switched or
-- the denoise source signal changes. Grading, scale, and rotation stay live.
function M.requires_reset(left, right)
    local a, b = left.denoise, right.denoise
    return left.processing.stabilize ~= right.processing.stabilize
        or a.enabled ~= b.enabled or a.luma_spatial ~= b.luma_spatial
        or a.chroma_spatial ~= b.chroma_spatial or a.luma_temporal ~= b.luma_temporal
        or a.chroma_temporal ~= b.chroma_temporal
end

return M
