--
-- Copyright 2026, dSPACE SE & Co. KG. All rights reserved.
--
-- See license file (dsV2Gshark_LICENSE.txt)
--
local v2gcommon = {}

function v2gcommon.is_windows()
    return package.config:sub(1, 1) == "\\"
end

function v2gcommon.get_plugins_file_path()
    -- returns the full path to the directory where this plugin is located,
    -- i.e. the personal plugin directory or the global plugin directory
    if v2gcommon.is_windows() then
        return debug.getinfo(1, "S").source:sub(2):match("(.*[/\\])") or "./"
    else
        return debug.getinfo(1, "S").source:sub(2):match("(.*/)") or "./"
    end
end

function v2gcommon.get_lua_abi_suffix()
    -- e.g. "54" for "Lua 5.4", used in the library file names
    local major, minor = _VERSION:match("^Lua (%d+)%.(%d+)$")
    return major and (major .. minor) or nil
end

function v2gcommon.get_library_extension()
    return v2gcommon.is_windows() and ".dll" or ".so"
end

function v2gcommon.find_loader(file_names, entry_point)
    -- returns the loader of the first library found in the Wireshark or plugin directory
    local plugins_path = v2gcommon.get_plugins_file_path()
    for _, file_name in ipairs(file_names) do
        for _, path in ipairs({file_name, plugins_path .. file_name, plugins_path .. "../" .. file_name}) do
            local loader = package.loadlib(path, entry_point)
            if loader then
                return loader
            end
        end
    end
    return nil
end

function v2gcommon.load_v2gLib()
    -- returns v2gLib object or nil if not found
    local suffix = v2gcommon.get_lua_abi_suffix()
    local ext = v2gcommon.get_library_extension()
    local loader = suffix and v2gcommon.find_loader(
        {"v2gLib_" .. suffix .. ext, "v2gLib" .. ext}, "luaopen_v2gLib")
    if not loader then
        print("Could not find V2G Library!")
        return nil
    end
    local v2g_lib = loader()
    v2g_lib.initValidator()
    return v2g_lib
end

-- verify tshark/wireshark version is compatible
function v2gcommon.check_version(required_version)
    local major_req, minor_req, micro_req = required_version:match("(%d+)%.(%d+)%.(%d+)")
    local major, minor, micro = get_version():match("(%d+)%.(%d+)%.(%d+)")

    if
        (tonumber(major) < tonumber(major_req)) or
            ((tonumber(major) == tonumber(major_req)) and (tonumber(minor) < tonumber(minor_req))) or
            ((tonumber(major) == tonumber(major_req)) and (tonumber(minor) == tonumber(minor_req)) and
                (tonumber(micro) < tonumber(micro_req)))
     then
        return false
    else
        return true
    end
end

function v2gcommon.add_expert_info(message, tree, pinfo, expertinfo)
    tree:add_proto_expert_info(expertinfo, message)
    local oldInfo = tostring(pinfo.cols.info)
    if oldInfo:sub(1, 3) ~= "[!]" then
        pinfo.cols.info = "[!] " .. oldInfo
    end
end

function v2gcommon.try_create_field(name)
    local success, field_or_error = pcall(Field.new, name)
    if success then
        return field_or_error
    end
    return nil
end

v2gcommon.DS_V2GSHARK_VERSION = "2.1.0" -- DO NOT CHANGE

-- extend path (where to load .lua files)
if not string.find(v2gcommon.get_plugins_file_path(), package.path) then
    package.path = package.path .. ";" .. v2gcommon.get_plugins_file_path() .. "?.lua"
end

-- Mini dissector for the 'Role' column
_G.__ccsrole_macs_evse = {}
_G.__ccsrole_macs_ev = {}
if not _G.__ccsrole_registered then
    local fe_eth_src = v2gcommon.try_create_field("eth.src")
    p_ccsrole = Proto("ccsrole", "EV/EVSE Role Tag")
    local f_entry = ProtoField.string("ccsrole.role", "-")
    p_ccsrole.fields = {f_entry}
    function p_ccsrole.dissector(tvbuf, pinfo, tree)
        if not fe_eth_src or not fe_eth_src() then
            return
        end
        local src_f = tostring(fe_eth_src())

        local is_ev = _G.__ccsrole_macs_ev[src_f]
        local is_evse = _G.__ccsrole_macs_evse[src_f]
        local role = nil
        if is_ev and not is_evse then
            if v2gcommon.is_windows() then
                role = "🚙"
            else
                role = "[ EV ]"
            end
        elseif not is_ev and is_evse then
            if v2gcommon.is_windows() then
                role = "⛽"
            else
                role = "[EVSE]"
            end
        end
        if role then
            local subtree = tree:add(f_entry, role)
            subtree.hidden = true
        end
    end
    register_postdissector(p_ccsrole)
    _G.__ccsrole_registered = true -- register once
end

return v2gcommon
