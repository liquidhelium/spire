package("cocos2d-x")
    set_homepage("https://github.com/cocos2d/cocos2d-x")
    set_description("Cocos2d-x 4.0 with its official Windows desktop libraries")
    set_license("MIT")
    add_urls("https://codeload.github.com/cocos2d/cocos2d-x/tar.gz/refs/tags/cocos2d-x-4.0",
             {filename = "cocos2d-x-4.0.tar.gz"})
    add_versions("4.0.0", "b6e5a6d7036fec2c7031c10ba7d56901eef018a20b406a84f09a28435655c332")
    add_resources("4.0.0", "external",
                  "https://github.com/cocos2d/cocos2d-x-3rd-party-libs-bin/archive/refs/tags/metal-support-22.zip",
                  "721c0588f10c7e445d4b4103efcf3869203fffa9bf7836deb3c6bb51b2f8a764")

    add_defines("CC_STATIC", "_WINDOWS", "UNICODE", "_UNICODE", "NOMINMAX", "COCOS2D_DEBUG=0")
    add_syslinks("ws2_32", "userenv", "psapi", "winmm", "version", "iphlpapi", "opengl32",
                 "user32", "gdi32", "shell32", "advapi32", "ole32", "comdlg32")
    add_includedirs("include/cocos", "include/cocos/platform", "include/thirdparty")

    on_install("windows|x86", function (package)
        local external = path.join(package:resourcedir("external"), "cocos2d-x-3rd-party-libs-bin-metal-support-22")
        os.rm("external")
        os.cp(external, "external")
        os.mkdir("SpireEngine")
        os.cp(path.join(package:scriptdir(), "packages", "cocos2d-x", "CMakeLists.txt"), "SpireEngine/")
        os.cd("SpireEngine")
        import("package.tools.cmake").install(package, {}, {cmake_generator = "Ninja"})
    end)
