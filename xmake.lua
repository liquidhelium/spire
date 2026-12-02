set_project("spire")
set_version("0.1.0")
set_xmakever("3.0.8")
set_allowedplats("windows")
set_allowedarchs("windows|x86")
set_defaultarchs("windows|x86")
set_defaultmode("debug")

-- The only package recipe lives here; skip syncing unrelated remote xmake repositories.
set_policy("network.mode", "private")

add_rules("mode.debug", "mode.release")
includes("packages/cocos2d-x/xmake.lua")
add_requires("cocos2d-x 4.0.0", {system = false, build = true, configs = {runtimes = "MD"}})

target("spire")
    set_kind("binary")
    set_languages("cxx20")
    set_runtimes("MD")
    set_warnings("allextra")
    add_files("src/**.cpp")
    add_includedirs("src")
    add_packages("cocos2d-x")
    add_ldflags("/SUBSYSTEM:WINDOWS", {force = true})
    -- Use the DLL CRT for the app and engine; some upstream codec archives request LIBCMT.
    add_ldflags("/NODEFAULTLIB:LIBCMT", {force = true})

    after_build(function (target)
        local engine = target:pkg("cocos2d-x")
        os.cp(path.join(engine:installdir(), "bin", "*.dll"), target:targetdir())
        local resources = path.join(target:targetdir(), "Resources")
        os.rm(resources)
        os.mkdir(resources)
        local assets = path.join(os.projectdir(), "assets")
        for _, asset in ipairs(os.filedirs(path.join(assets, "*|designs|.gitkeep"))) do
            os.cp(asset, resources .. "/")
        end
    end)
