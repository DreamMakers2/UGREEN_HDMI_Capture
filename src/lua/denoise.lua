local M = {}

local options = {
    { field = 'luma_spatial', native = 'luma_spatial' },
    { field = 'chroma_spatial', native = 'chroma_spatial' },
    { field = 'luma_temporal', native = 'luma_tmp' },
    { field = 'chroma_temporal', native = 'chroma_tmp' },
}

local function format(value)
    return string.format('%.6f', value):gsub('0+$', ''):gsub('%.$', '')
end

local function signature(config)
    local values = {}
    for _, option in ipairs(options) do values[#values + 1] = format(config.denoise[option.field]) end
    return table.concat(values, ':')
end

-- FFmpeg interprets exact zero at initialization as an omitted default.
-- For 8-bit capture, epsilon coefficients quantize to identity (framemd5-tested).
-- All-zero denoise bypasses the filter entirely.
local function filter_spec(config)
    local parts = {}
    for _, option in ipairs(options) do
        parts[#parts + 1] = option.native .. '=' .. format(math.max(config.denoise[option.field], 0.000001))
    end
    return '@ugreen-denoise:lavfi=[hqdn3d=' .. table.concat(parts, ':') .. ']'
end

local function has_strength(config)
    for _, option in ipairs(options) do
        if config.denoise[option.field] > 0.000001 then return true end
    end
    return false
end

function M.new(mp)
    local self = { mp = mp, active = false, signature = nil, commands_supported = nil }

    function self:run(...)
        local ok, result, command_error = pcall(self.mp.commandv, ...)
        if not ok or result == false or (result == nil and command_error ~= nil) then
            if self.mp.msg and self.mp.msg.warn then self.mp.msg.warn('UGREEN denoise command failed') end
            return false
        end
        return true
    end

    function self:replace(config, next_signature)
        -- mpv replaces an existing filter when vf add uses its label again.
        -- This keeps the same video input and does not reopen the capture file.
        if not self:run('vf', 'add', filter_spec(config)) then return false end
        self.active, self.signature = true, next_signature
        return true
    end

    function self:apply(config)
        local next_signature = signature(config)
        if not config.denoise.enabled or not has_strength(config) then
            if self.active and not self:run('vf', 'remove', '@ugreen-denoise') then return false end
            self.active, self.signature = false, nil
            return true
        end
        if next_signature == self.signature then return true end

        if self.commands_supported == false then return self:replace(config, next_signature) end
        if not self.active then
            -- Probe the actual lavfi command path once. hqdn3d starts at zero
            -- in FFmpeg, then its four strengths are explicitly set below.
            if not self:run('vf', 'add', '@ugreen-denoise:lavfi=[hqdn3d]') then return false end
            self.active = true
        end
        for _, option in ipairs(options) do
            if not self:run('vf-command', '@ugreen-denoise', option.native, format(config.denoise[option.field])) then
                self.commands_supported = false
                self.signature = nil
                return self:replace(config, next_signature)
            end
        end
        self.commands_supported, self.signature = true, next_signature
        return true
    end

    return self
end

return M
