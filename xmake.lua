set_project("spire")
set_version("0.1.0")
set_xmakever("3.0.8")
set_allowedplats("windows")
set_allowedarchs("windows|x86")
set_defaultarchs("windows|x86")
set_defaultmode("debug")
set_policy("network.mode","private")
add_rules("mode.debug","mode.release")
includes("packages/cocos2d-x/xmake.lua")
add_requires("cocos2d-x 4.0.0",{system=false,build=true,configs={runtimes="MD"}})
-- Cocos's Windows uv_a.lib imports a uv.dll that requires the non-redistributable debug CRT.
add_requires("libuv v1.52.1", {system=false, build=true, configs={shared=false, runtimes="MD"}})

-- A separate task leaves the desktop configuration and package cache untouched.
task("apk")
    set_menu {usage = "xmake apk", description = "Build and verify the offline Android arm64 APK."}
    on_run(function()
        os.execv("python", {path.join(os.projectdir(), "android", "build.py")})
    end)
task_end()

target("spire_game")
    set_kind("static")
    set_languages("cxx20")
    set_runtimes("MD")
    set_warnings("allextra")
    add_cxflags("/utf-8",{force=true})
    add_files("src/game/**.cpp")
    add_includedirs("include","src",{public=true})

target("spire_session")
    set_kind("static")
    set_languages("cxx20")
    set_runtimes("MD")
    set_warnings("allextra")
    add_cxflags("/utf-8",{force=true})
    add_files("src/session/**.cpp")
    add_includedirs("include","src",{public=true})
    add_deps("spire_game")

target("spire_net")
    set_kind("static")
    set_languages("cxx20")
    set_runtimes("MD")
    set_warnings("allextra")
    add_cxflags("/utf-8",{force=true})
    add_files("src/net/**.cpp")
    add_includedirs("include","src",{public=true})
    add_deps("spire_session")
    add_defines("NOMINMAX")
    add_packages("libuv")

target("spire_assets")
    set_kind("phony")
    on_build(function(target)
        local resources = path.join(target:targetdir(), "Resources")
        os.mkdir(resources)
        local assets = path.join(os.projectdir(), "assets")
        local function sync_dir(src_root, dst_root)
            if not os.isdir(src_root) then
                return
            end
            os.mkdir(dst_root)
            local keep = {}
            for _, src in ipairs(os.files(path.join(src_root, "**"))) do
                local rel = path.relative(src, src_root)
                local dst = path.join(dst_root, rel)
                keep[dst] = true
                if (not os.isfile(dst)) or (os.mtime(src) > os.mtime(dst)) or (os.filesize(src) ~= os.filesize(dst)) then
                    os.mkdir(path.directory(dst))
                    os.cp(src, dst)
                end
            end
            for _, existing in ipairs(os.files(path.join(dst_root, "**"))) do
                if not keep[existing] then
                    os.rm(existing)
                end
            end
        end
        for _, dir in ipairs({"main-menu", "cards", "characters", "enemies", "backgrounds", "relics", "bgm", "fonts"}) do
            sync_dir(path.join(assets, dir), path.join(resources, dir))
        end
        sync_dir(path.join(assets, "licenses"), path.join(resources, "licenses", "spire"))
        for _, dir in ipairs({"actors", "vfx", "icons", "sfx"}) do
            sync_dir(path.join(assets, "runtime", dir), path.join(resources, dir))
        end
    end)

target("spire")
    set_kind("binary")
    add_defines("SPIRE_ENABLE_LAN=1")
    set_languages("cxx20")
    set_runtimes("MD")
    set_warnings("allextra")
    add_cxflags("/utf-8",{force=true})
    add_files("src/app/**.cpp","src/scenes/**.cpp","src/platform/**.cpp")
    add_includedirs("include","src")
    add_deps("spire_net","spire_assets")
    add_packages("cocos2d-x")
    add_linkorders("libuv", "uv_a")
    add_ldflags("/SUBSYSTEM:WINDOWS",{force=true})
    add_ldflags("/NODEFAULTLIB:LIBCMT",{force=true})
    after_build(function(target)
        local engine = target:pkg("cocos2d-x")
        for _, dll in ipairs({"glew32.dll", "libmpg123.dll", "OpenAL32.dll", "zlib1.dll"}) do
            os.cp(path.join(engine:installdir(), "bin", dll), target:targetdir())
        end
        os.cp(path.join(engine:installdir(), "share", "cocos2d-x", "licenses", "*.txt"),
              path.join(target:targetdir(), "Resources", "licenses"))
    end)

target("spire_tests")
    set_kind("binary")
    set_default(false)
    set_languages("cxx20")
    set_runtimes("MD")
    set_warnings("allextra")
    add_cxflags("/utf-8",{force=true})
    add_files("tests/**.cpp")
    add_includedirs("include","src")
    add_deps("spire_net")
