local assdraw = require 'mp.assdraw'

local M = {}
local crop_order = { 'none', 'fit', 'fill', 'intelligent' }

local function clamp(value, low, high)
    if value < low then return low end
    if value > high then return high end
    return value
end

local function value_text(value)
    if math.abs(value - math.floor(value)) < .0001 then return tostring(math.floor(value)) end
    return string.format('%.3f', value):gsub('0+$', ''):gsub('%.$', '')
end

local function ass_escape(value)
    return tostring(value):gsub('\\', '\\\\'):gsub('{', '\\{'):gsub('}', '\\}')
end

local function shorten(value, pixels)
    local limit = math.max(8, math.floor(pixels / 8))
    if #value <= limit then return value end
    return value:sub(1, limit - 1) .. '…'
end

function M.new(mp, settings, store, denoise, initial)
    local self = {
        mp = mp, settings = settings, store = store, denoise = denoise,
        config = settings.normalize(initial), visible = false, preset_name = 'default', page = 0,
    }
    self.rows = {
        { kind = 'rotation', label = 'Rotation' }, { kind = 'crop', label = 'Crop' },
        { kind = 'slider', label = 'Scale', path = { 'processing', 'scale' }, low = 1.5, high = 2 },
        { kind = 'toggle', label = 'Stabilize', path = { 'processing', 'stabilize' } },
        { kind = 'slider', label = 'Strength', path = { 'processing', 'strength' }, low = 0, high = 1 },
        { kind = 'slider', label = 'Smoothing', path = { 'processing', 'smoothing' }, low = 0, high = 2 },
        { kind = 'slider', label = 'Max margin', path = { 'processing', 'margin' }, low = 0, high = .25 },
        { kind = 'toggle', label = 'Denoise', path = { 'denoise', 'enabled' } },
        { kind = 'slider', label = 'Luma spatial', path = { 'denoise', 'luma_spatial' }, low = 0, high = 20 },
        { kind = 'slider', label = 'Chroma spatial', path = { 'denoise', 'chroma_spatial' }, low = 0, high = 20 },
        { kind = 'slider', label = 'Luma temporal', path = { 'denoise', 'luma_temporal' }, low = 0, high = 20 },
        { kind = 'slider', label = 'Chroma temporal', path = { 'denoise', 'chroma_temporal' }, low = 0, high = 20 },
        { kind = 'slider', label = 'Shadows exposure', path = { 'processing', 'shadows', 'exposure' }, low = -4, high = 4 },
        { kind = 'slider', label = 'Shadows saturation', path = { 'processing', 'shadows', 'saturation' }, low = 0, high = 2 },
        { kind = 'slider', label = 'Shadows sharpness', path = { 'processing', 'shadows', 'sharpness' }, low = 0, high = 2 },
        { kind = 'slider', label = 'Midtones exposure', path = { 'processing', 'midtones', 'exposure' }, low = -4, high = 4 },
        { kind = 'slider', label = 'Midtones saturation', path = { 'processing', 'midtones', 'saturation' }, low = 0, high = 2 },
        { kind = 'slider', label = 'Midtones sharpness', path = { 'processing', 'midtones', 'sharpness' }, low = 0, high = 2 },
        { kind = 'slider', label = 'Highlights exposure', path = { 'processing', 'highlights', 'exposure' }, low = -4, high = 4 },
        { kind = 'slider', label = 'Highlights saturation', path = { 'processing', 'highlights', 'saturation' }, low = 0, high = 2 },
        { kind = 'slider', label = 'Highlights sharpness', path = { 'processing', 'highlights', 'sharpness' }, low = 0, high = 2 },
        { kind = 'preset', label = 'Preset' },
    }

    function self:publish()
        local ok, result, err = pcall(self.mp.set_property_native, 'ugreen-processing', self.config.processing)
        if (not ok or not result) and self.mp.get_property_bool('vo-configured', false) then
            self.mp.msg.error('Processing update failed: ' .. tostring(err or result))
            self.mp.osd_message('Processing update failed; see log', 3)
        end
        self.denoise:apply(self.config)
    end

    function self:mutate(change)
        local candidate = self.settings.copy(self.config)
        change(candidate)
        candidate = self.settings.normalize(candidate)
        candidate.processing.reset = self.settings.requires_reset(self.config, candidate)
            and self.config.processing.reset + 1 or self.config.processing.reset
        if self.settings.equal(self.config, candidate) then return false end
        self.config = candidate
        self:publish()
        self.store:save_runtime(self.config)
        self:redraw()
        return true
    end

    function self:get_path(config, path)
        local value = config
        for _, key in ipairs(path) do value = value[key] end
        return value
    end

    function self:set_path(path, value)
        self:mutate(function(config)
            local target = config
            for index = 1, #path - 1 do target = target[path[index]] end
            target[path[#path]] = value
        end)
    end

    function self:cycle_crop()
        self:mutate(function(config)
            for index, crop in ipairs(crop_order) do
                if crop == config.processing.crop then config.processing.crop = crop_order[index % #crop_order + 1]; return end
            end
            config.processing.crop = 'intelligent'
        end)
    end

    function self:names()
        local names = {}
        for name in pairs(self.store:load_presets()) do names[#names + 1] = name end
        if #names == 0 then names[1] = 'default' end
        table.sort(names)
        return names
    end

    function self:cycle_preset(delta)
        local names, index = self:names(), 1
        for i, name in ipairs(names) do if name == self.preset_name then index = i break end end
        self.preset_name = names[(index - 1 + delta) % #names + 1]
        self:redraw()
    end

    function self:save_preset(name)
        name = name or self.preset_name
        if self.store:save_preset(name, self.config) then
            self.preset_name = name; self.mp.osd_message('Saved preset: ' .. name, 2); self:redraw(); return true
        end
        self.mp.osd_message('Could not save preset', 2)
        return false
    end

    function self:load_preset(name)
        name = name or self.preset_name
        local saved = self.store:load_presets()[name]
        if type(saved) ~= 'table' then self.mp.osd_message('Preset not found: ' .. name, 2); return false end
        self:mutate(function(config)
            config.processing = saved.processing or saved
            config.denoise = saved.denoise or config.denoise
        end)
        self.preset_name = name; self.mp.osd_message('Loaded preset: ' .. name, 2)
        return true
    end

    function self:layout()
        local width, height = self.mp.get_osd_size()
        width, height = width or 1280, height or 720
    local dpi = tonumber(self.mp.get_property_native('display-hidpi-scale', 1)) or 1
    local ui_scale = math.max(1, math.min(math.max(dpi, height / 1080), width / 340, height / 300))
    width, height = width / ui_scale, height / ui_scale
        local margin = math.max(10, math.floor(math.min(width, height) * .02))
        local panel_width = math.min(760, width - 2 * margin)
        local row_height = height < 460 and 22 or 25
        local header, footer = 50, 30
        local visible_count = clamp(math.floor((height - 2 * margin - header - footer) / row_height), 1, #self.rows)
        local max_page = math.max(0, math.ceil(#self.rows / visible_count) - 1)
        self.page = clamp(self.page, 0, max_page)
        local panel_height = header + math.min(visible_count, #self.rows - self.page * visible_count) * row_height + footer
        local x, y = math.floor((width - panel_width) / 2), math.floor((height - panel_height) / 2)
        local label_width = clamp(math.floor(panel_width * .42), 76, math.max(76, panel_width - 170))
        local control_left, control_right = x + label_width + 12, x + panel_width - 12
        if control_right - control_left < 70 then control_left = x + math.floor(panel_width * .35) end
        return { width = width, height = height, ui_scale = ui_scale, x = x, y = y, panel_width = panel_width, panel_height = panel_height,
            row_height = row_height, header = header, footer = footer, visible_count = visible_count, max_page = max_page,
            first_row = self.page * visible_count + 1, control_left = control_left, control_right = control_right, label_width = label_width }
    end

    function self:row_at(mouse_y, box)
        local offset = math.floor((mouse_y - (box.y + box.header)) / box.row_height)
        if offset < 0 or offset >= box.visible_count then return nil end
        local index = box.first_row + offset
        return self.rows[index], index, box.y + box.header + offset * box.row_height
    end

    function self:rotation_buttons(box, row_y)
        local deltas, buttons = { -90, -1, 1, 90 }, {}
        local width = (box.control_right - box.control_left) / #deltas
        for index, delta in ipairs(deltas) do
            buttons[index] = { x0 = box.control_left + (index - 1) * width, x1 = box.control_left + index * width,
                y0 = row_y + 2, y1 = row_y + box.row_height - 2, delta = delta }
        end
        return buttons
    end

    function self:draw_box(ass, x0, y0, x1, y1, color)
        ass:new_event(); ass:append('{\\an7\\pos(0,0)\\shad0\\1c' .. color .. '\\bord0}'); ass:draw_start(); ass:rect_cw(x0, y0, x1, y1); ass:draw_stop()
    end

    function self:draw_text(ass, text, x, y, size, align, color)
        ass:new_event()
        ass:append(string.format('{\\an%d\\pos(%.1f,%.1f)\\fs%d\\1c%s\\bord1\\3c&H101010&}', align or 7, x, y, size, color or '&HFFFFFF&'))
        ass:append(ass_escape(text))
    end

    function self:redraw()
        if not self.visible then return end
        local box, ass = self:layout(), assdraw.ass_new()
        self:draw_box(ass, box.x, box.y, box.x + box.panel_width, box.y + box.panel_height, '&H202020&')
        self:draw_text(ass, 'UGREEN processing', box.x + 12, box.y + 9, 22, 7)
        self:draw_text(ass, shorten('PgUp/PgDn: pages | Enter: value | Esc: close', box.panel_width - 24), box.x + 12, box.y + 32, 12, 7, '&HCCCCCC&')
        for offset = 0, box.visible_count - 1 do
            local index, row = box.first_row + offset, self.rows[box.first_row + offset]
            if not row then break end
            local row_y = box.y + box.header + offset * box.row_height
            self:draw_box(ass, box.x + 6, row_y + 1, box.x + box.panel_width - 6, row_y + box.row_height - 1, '&H303030&')
            local label = row.kind == 'rotation' and row.label .. ' (' .. self.config.processing.angle .. '°)' or row.label
            if row.kind == 'preset' then label = 'Preset: ' .. self.preset_name end
            self:draw_text(ass, shorten(label, box.label_width - 12), box.x + 11, row_y + 4, 15, 7)
            if row.kind == 'rotation' then
                for _, button in ipairs(self:rotation_buttons(box, row_y)) do
                    self:draw_box(ass, button.x0 + 1, button.y0, button.x1 - 1, button.y1, '&H4B4B4B&')
                    self:draw_text(ass, (button.delta > 0 and '+' or '') .. button.delta, (button.x0 + button.x1) / 2, row_y + 4, 14, 8, '&HA8E8FF&')
                end
            elseif row.kind == 'crop' then
                self:draw_text(ass, self.config.processing.crop, box.control_left, row_y + 4, 15, 7, '&HA8E8FF&')
            elseif row.kind == 'toggle' then
                self:draw_text(ass, self:get_path(self.config, row.path) and 'enabled' or 'disabled', box.control_left, row_y + 4, 15, 7, '&HA8E8FF&')
            elseif row.kind == 'preset' then
                if self.name_entry then
                    self:draw_text(ass, shorten('name: ' .. self.name_entry.text, box.control_right - box.control_left), box.control_left, row_y + 4, 14, 7, '&HA8E8FF&')
                else
                    local width = (box.control_right - box.control_left) / 3
                    for i, text in ipairs({'Save', 'Load', 'New'}) do
                        local x = box.control_left + (i-1)*width
                        self:draw_box(ass, x+1, row_y+2, x+width-1, row_y+box.row_height-2, '&H4B4B4B&')
                        self:draw_text(ass, text, x+width/2, row_y+4, 13, 8, '&HA8E8FF&')
                    end
                end
            else
                local current = self:get_path(self.config, row.path)
                if self.numeric and self.numeric.index == index then
                    self:draw_text(ass, 'type: ' .. self.numeric.text, box.control_left, row_y + 4, 15, 7, '&HA8E8FF&')
                else
                    local track_right = box.control_right - 46
                    local marker = box.control_left + (track_right - box.control_left) * (current - row.low) / (row.high - row.low)
                    self:draw_box(ass, box.control_left, row_y + 10, track_right, row_y + 14, '&H606060&')
                    self:draw_box(ass, marker - 2, row_y + 7, marker + 2, row_y + 17, '&HE8A800&')
                    self:draw_text(ass, value_text(current), box.control_right, row_y + 4, 14, 9, '&HA8E8FF&')
                end
            end
        end
        if box.max_page > 0 then self:draw_text(ass, string.format('Page %d/%d', self.page + 1, box.max_page + 1), box.x + box.panel_width - 10, box.y + box.panel_height - 20, 13, 9, '&HCCCCCC&') end
        self.mp.set_osd_ass(box.width, box.height, ass.text)
    end

    function self:open() if not self.visible then self.visible = true; self.mp.osd_message('', 0); self:redraw() end end
    function self:close()
        if not self.visible then return false end
        self.visible, self.numeric = false, nil
        self:end_name_entry()
        self.mp.set_osd_ass(0, 0, '')
        return true
    end
    function self:change_page(delta)
        if self.visible then local box = self:layout(); self.page = clamp(self.page + delta, 0, box.max_page); self:redraw() end
    end

    function self:mouse_left()
        if not self.visible then return end
        self.numeric = nil
        local mouse_x, mouse_y = self.mp.get_mouse_pos()
        if not mouse_x or not mouse_y then return end
        local box = self:layout()
        mouse_x, mouse_y = mouse_x / box.ui_scale, mouse_y / box.ui_scale
    local row, _, row_y = self:row_at(mouse_y, box)
        if not row then return end
        if row.kind == 'rotation' then
            for _, button in ipairs(self:rotation_buttons(box, row_y)) do
                if mouse_x >= button.x0 and mouse_x < button.x1 then self:set_path({ 'processing', 'angle' }, self.config.processing.angle + button.delta); return end
            end
        elseif row.kind == 'crop' then self:cycle_crop()
        elseif row.kind == 'toggle' then self:set_path(row.path, not self:get_path(self.config, row.path))
        elseif row.kind == 'preset' then
            local width = (box.control_right - box.control_left) / 3
            if mouse_x < box.control_left + width then self:save_preset()
            elseif mouse_x < box.control_left + width * 2 then self:load_preset()
            else self:begin_name_entry() end
        elseif row.kind == 'slider' then
            local ratio = clamp((mouse_x - box.control_left) / (box.control_right - 46 - box.control_left), 0, 1)
            self:set_path(row.path, row.low + (row.high - row.low) * ratio)
        end
    end

    function self:hovered_slider()
        if not self.visible then return nil end
        local _, mouse_y = self.mp.get_mouse_pos()
        if not mouse_y then return nil end
        local box = self:layout()
    local row, index = self:row_at(mouse_y / box.ui_scale, box)
        if row and row.kind == 'slider' then return row, index end
    end
    function self:wheel(delta, fine)
        if self.numeric then return end
        local row = self:hovered_slider()
        if row then self:set_path(row.path, self:get_path(self.config, row.path) + delta * (fine and .001 or .01)) else self:change_page(-delta) end
    end
    function self:begin_numeric()
        local row, index = self:hovered_slider()
        if row then self.numeric = { row = row, index = index, text = '' }; self:redraw() end
    end
    function self:numeric_key(key)
        if self.name_entry then self:name_key(key)
        elseif self.numeric then self.numeric.text = self.numeric.text .. key; self:redraw() end
    end
    function self:numeric_backspace() if self.numeric then self.numeric.text = self.numeric.text:sub(1, -2); self:redraw() end end
    function self:commit_numeric()
        if not self.numeric then return end
        local entry, value = self.numeric, tonumber(self.numeric.text)
        self.numeric = nil
        if value == nil then self.mp.osd_message('Enter a number', 2); self:redraw(); return end
        self:set_path(entry.row.path, clamp(value, entry.row.low, entry.row.high))
    end

    function self:end_name_entry()
        if not self.name_entry then return end
        for _, binding in ipairs(self.name_entry.bindings) do self.mp.remove_key_binding(binding) end
        self.name_entry = nil
    end

    function self:name_key(character)
        if self.name_entry then self.name_entry.text = self.name_entry.text .. character; self:redraw() end
    end

    function self:name_backspace()
        if self.name_entry then self.name_entry.text = self.name_entry.text:sub(1, -2); self:redraw() end
    end

    function self:commit_name()
        if not self.name_entry then return end
        local name = self.name_entry.text
        self:end_name_entry()
        if not name:match('^[%w_-]+$') then self.mp.osd_message('Use letters, digits, _ or -', 2); self:redraw(); return end
        self.preset_name = name
        self:save_preset(name)
    end

    function self:begin_name_entry()
        if not self.visible or self.name_entry then return end
        local entry = { text = '', bindings = {} }
        self.name_entry = entry
        local function bind(key, suffix, callback)
            local name = 'ugreen-preset-name-' .. suffix
            self.mp.add_forced_key_binding(key, name, callback)
            entry.bindings[#entry.bindings + 1] = name
        end
        for byte = string.byte('a'), string.byte('z') do
            local character = string.char(byte)
            bind(character, character, function() self:name_key(character) end)
            local upper = character:upper()
            bind(upper, 'upper-' .. character, function() self:name_key(upper) end)
        end
        bind('-', 'dash', function() self:name_key('-') end)
        bind('_', 'underscore', function() self:name_key('_') end)
        bind('BS', 'backspace', function() self:name_backspace() end)
        bind('ENTER', 'commit', function() self:commit_name() end)
        bind('KP_ENTER', 'keypad-commit', function() self:commit_name() end)
        for digit=0,9 do
            local ch=tostring(digit)
            bind(ch, 'digit-' .. ch, function() self:name_key(ch) end)
        end
        bind('SPACE', 'ignore-space', function() end)
        bind('ESC', 'cancel', function() self:end_name_entry(); self:redraw() end)
        self:redraw()
    end

    function self:install_bindings()
        if self.mp.observe_property then
            self.mp.observe_property('osd-dimensions', 'native', function() self:redraw() end)
        end
        local forced = self.mp.add_forced_key_binding
        forced('MBTN_RIGHT', 'ugreen-open-panel', function() self:open() end)
        forced('MBTN_RIGHT_DBL', 'ugreen-ignore-right-double', function() end)
        forced('f', 'ugreen-fullscreen', function() self.mp.command('cycle fullscreen') end)
        forced('MBTN_LEFT_DBL', 'ugreen-fullscreen-double', function()
            if not self.visible then self.mp.command('cycle fullscreen') end
        end)
        forced('MBTN_LEFT', 'ugreen-panel-click', function() self:mouse_left() end)
        forced('WHEEL_UP', 'ugreen-panel-wheel-up', function() self:wheel(1, false) end)
        forced('WHEEL_DOWN', 'ugreen-panel-wheel-down', function() self:wheel(-1, false) end)
        forced('Shift+WHEEL_UP', 'ugreen-panel-fine-wheel-up', function() self:wheel(1, true) end)
        forced('Shift+WHEEL_DOWN', 'ugreen-panel-fine-wheel-down', function() self:wheel(-1, true) end)
        forced('PGUP', 'ugreen-previous-page', function() self:change_page(-1) end)
        forced('PGDWN', 'ugreen-next-page', function() self:change_page(1) end)
        forced('KP_ENTER', 'ugreen-panel-keypad-number-entry', function() self:begin_numeric() end)
        for digit = 0, 9 do forced(tostring(digit), 'ugreen-panel-digit-' .. digit, function() self:numeric_key(tostring(digit)) end) end
        forced('.', 'ugreen-panel-decimal', function() self:numeric_key('.') end)
        forced('-', 'ugreen-panel-minus', function() self:numeric_key('-') end)
        forced('BS', 'ugreen-panel-number-backspace', function() self:numeric_backspace() end)
        forced('ENTER', 'ugreen-panel-number-commit', function() if self.numeric then self:commit_numeric() else self:begin_numeric() end end)
        forced('ESC', 'ugreen-escape', function() if not self:close() and self.mp.get_property_bool('fullscreen', false) then self.mp.set_property_bool('fullscreen', false) end end)
        forced('SPACE', 'ugreen-pause', function() self.mp.command('cycle pause') end)
        forced('[', 'ugreen-previous-preset', function() if self.visible then self:cycle_preset(-1) end end)
        forced(']', 'ugreen-next-preset', function() if self.visible then self:cycle_preset(1) end end)
        forced('Ctrl+s', 'ugreen-save-preset', function() self:save_preset() end)
        forced('Ctrl+l', 'ugreen-load-preset', function() self:load_preset() end)
    end

    self:publish()
    return self
end

return M
