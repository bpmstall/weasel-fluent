set_project("weasel-fluent-cpp-qt")
set_version("1.1.0")

set_languages("cxx17")
add_rules("mode.debug", "mode.release")

-- Target: FluentQt (Static Library)
target("FluentQt")
    set_kind("static")
    add_rules("qt.static")
    add_frameworks("QtWidgets", "QtGui", "QtCore")

    add_defines("UNICODE", "_UNICODE", "_SILENCE_STDEXT_ARR_ITERS_DEPRECATION_WARNING")
    if is_plat("windows") then
        add_cxflags("/utf-8", "/FS", "/MP", {tools = {"cl", "clang_cl"}})
    end

    add_includedirs("3rdparty/Fluent-Qt/include", {public = true})
    add_includedirs("3rdparty/Fluent-Qt/src", {public = true})

    add_files("3rdparty/Fluent-Qt/src/**.cpp")
    add_files("3rdparty/Fluent-Qt/resources.qrc")

    on_load(function (target)
        if not target:data("qt") then
            import("detect.sdks.find_qt")
            import("core.project.config")
            local sdkdir = config.get("qt")
            if not sdkdir and os.isdir("C:/Qt/6.8.2/msvc2022_64") then
                sdkdir = "C:/Qt/6.8.2/msvc2022_64"
            end
            local qt = find_qt(sdkdir)
            if qt then
                target:data_set("qt", qt)
            end
        end

        for _, file in ipairs(os.files("3rdparty/Fluent-Qt/src/**.h")) do
            local content = io.readfile(file)
            if content and (content:find("Q_OBJECT") or content:find("Q_GADGET") or content:find("Q_NAMESPACE")) then
                target:add("files", file)
            else
                target:add("headerfiles", file)
            end
        end
    end)

-- Target: weasel-fluent-cpp-qt (Executable)
target("weasel-fluent-cpp-qt")
    set_kind("binary")
    add_rules("qt.widgetapp")
    add_frameworks("QtWidgets", "QtGui", "QtCore", "QtSvg")

    add_deps("FluentQt")

    add_defines("UNICODE", "_UNICODE")
    if is_plat("windows") then
        add_cxflags("/utf-8", "/FS", "/MP", {tools = {"cl", "clang_cl"}})
        add_ldflags("/SUBSYSTEM:CONSOLE", {force = true})
        add_syslinks("User32", "Gdi32", "Dwmapi", "Winmm", "Psapi", "Advapi32", "Ole32", "Uuid")
        add_files("src/utf8.manifest")
    end

    add_includedirs("src")

    add_files("src/*.cpp")
    add_files("src/*.h")
    add_files("assets/emojis.qrc")

    on_load(function (target)
        if not target:data("qt") then
            import("detect.sdks.find_qt")
            import("core.project.config")
            local sdkdir = config.get("qt")
            if not sdkdir and os.isdir("C:/Qt/6.8.2/msvc2022_64") then
                sdkdir = "C:/Qt/6.8.2/msvc2022_64"
            end
            local qt = find_qt(sdkdir)
            if qt then
                target:data_set("qt", qt)
            end
        end
    end)

-- Target: weasel-fluent-tsf (Windows TSF COM TIP DLL)
target("weasel-fluent-tsf")
    set_kind("shared")
    set_runtimes("MT")
    set_languages("cxx17")
    add_defines("UNICODE", "_UNICODE", "WEASEL_TSF_EXPORTS")
    if is_plat("windows") then
        add_cxflags("/utf-8", "/FS", "/MP", {tools = {"cl", "clang_cl"}})
        add_syslinks("User32", "Gdi32", "Advapi32", "Ole32", "OleAut32", "Dwmapi")
    end
    add_files("tsf/*.cpp")
    add_files("tsf/weasel_tsf.def")

target("rime-integration")
    set_default(false)
    set_kind("binary")
    add_rules("qt.console")
    add_frameworks("QtCore")
    add_defines("UNICODE", "_UNICODE")
    add_cxflags("/utf-8", "/FS", {tools = {"cl", "clang_cl"}})
    add_includedirs("src")
    add_files("tests/rime_integration.cpp", "src/rime_engine.cpp", "src/rime_engine.h", "src/rime_paths.cpp")
    if is_plat("windows") then
        add_files("src/utf8.manifest")
    end
