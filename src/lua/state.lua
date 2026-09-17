local M = {}

local function read_json(utils, path)
    if not path or path == '' then return {} end
    local file = io.open(path, 'r')
    if not file then return {} end
    local text = file:read('*a')
    file:close()
    local ok, value = pcall(utils.parse_json, text)
    return ok and type(value) == 'table' and value or {}
end

local function write_json(utils, path, value)
    if not path or path == '' then return false end
    local encoded = utils.format_json(value)
    if type(encoded) ~= 'string' then return false end
    local temporary = path .. '.tmp'
    os.remove(temporary)
    local file = io.open(temporary, 'w')
    if not file then return false end
    local ok = file:write(encoded)
    local closed = file:close()
    if not ok or not closed then
        os.remove(temporary)
        return false
    end
    if not os.rename(temporary, path) then
        os.remove(temporary)
        return false
    end
    return true
end

local function ensure_dir(mp, path)
    if not path or path == '' then return false end
    local ok, result = pcall(mp.command_native, {
        name = 'subprocess',
        playback_only = false,
        capture_stdout = false,
        args = { 'mkdir', '-p', path },
    })
    return ok and type(result) == 'table' and result.status == 0
end

local function parent(path)
    return path and path:match('^(.*)/[^/]+$') or nil
end

function M.new(mp, utils, session_path)
    local self = { mp = mp, utils = utils, session_path = session_path, session = read_json(utils, session_path) }

    function self:load_runtime()
        return { processing = self.session.processing, denoise = self.session.denoise }
    end

    function self:save_runtime(config)
        if not self.session_path or self.session_path == '' then return false end
        self.session.processing = config.processing
        self.session.denoise = config.denoise
        local ok = write_json(self.utils, self.session_path, self.session)
        return ok
    end

    function self:presets_path()
        local root = os.getenv('XDG_CONFIG_HOME')
        if not root or root == '' then root = (os.getenv('HOME') or '') .. '/.config' end
        if root == '' then return nil end
        return root .. '/ugreen-hdmi-capture/presets.json'
    end

    function self:load_presets()
        local document = read_json(self.utils, self:presets_path())
        return type(document.presets) == 'table' and document.presets or {}
    end

    function self:save_preset(name, config)
        name = tostring(name or '')
        if not name:match('^[%w_-]+$') then return false end
        local path = self:presets_path()
        if not path or not ensure_dir(self.mp, parent(path)) then return false end
        local document = read_json(self.utils, path)
        document.version = 1
        document.presets = type(document.presets) == 'table' and document.presets or {}
        document.presets[name] = config
        return write_json(self.utils, path, document)
    end

    return self
end

return M
