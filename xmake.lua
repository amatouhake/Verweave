add_rules("mode.debug", "mode.release")
set_license("LGPL-3.0-only")
set_policy("package.requires_lock", true)

local verweaveVersion = "0.1.0-beta.1"

add_repositories("levimc-repo https://github.com/LiteLDev/xmake-repo.git")

option("target_type")
    set_default("client")
    set_showmenu(true)
    set_values("client")
option_end()

includes("packages/levilamina-client-sdk.lua")
add_requires("levilamina-client-sdk 26.60.4", {configs = {shared = true}})
add_requires("levibuildscript 0.6.1")
add_requires("nlohmann_json v3.12.0")

if not has_config("vs_runtime") then
    set_runtimes("MD")
end

local bedrockRoot = path.join(os.projectdir(), "third_party", "bedrock-protocol")
local bedrockGenerated = path.join(os.projectdir(), "build", "generated", "bedrock-protocol")
local bedrockMarker = path.join(bedrockGenerated, "bedrock", "protocol", "network.h")
local bedrockSources = {}
for _, schema in ipairs(os.files(path.join(bedrockRoot, "protocol", "*.py"))) do
    local module = path.basename(schema)
    if module:sub(1, 2) ~= "__" then
        table.insert(bedrockSources, path.join(bedrockGenerated, "bedrock", "protocol", module .. ".cpp"))
    end
end

target("VerweaveEngine")
    on_load(function ()
        if os.isfile(bedrockMarker) then return end
        print("Generating bedrock-protocol codecs")
        os.mkdir(bedrockGenerated)
        local oldPythonPath = os.getenv("PYTHONPATH")
        os.setenv("PYTHONPATH", path.join(bedrockRoot, "compiler", "src"))
        os.vrunv("python", {
            "-B",
            "-m",
            "bedrock_protocol_compiler",
            path.join(bedrockRoot, "protocol"),
            "--out",
            bedrockGenerated,
        })
        if oldPythonPath then os.setenv("PYTHONPATH", oldPythonPath) end
    end)

    set_kind("static")
    set_languages("c++23")
    set_default(true)
    add_includedirs(
        "engine/include",
        "third_party/endweave/src",
        "third_party/bedrock-protocol/include",
        bedrockGenerated,
        {public = true}
    )
    add_files("engine/src/*.cpp")
    add_files("third_party/endweave/src/endweave/protocols/**/*.cpp")
    for _, source in ipairs(bedrockSources) do
        add_files(source)
    end
    if is_plat("windows") then
        add_defines("NOMINMAX", "UNICODE")
        add_cxflags("/utf-8", "/W3", "/bigobj")
        add_cxflags("-fbracket-depth=1024", {tools = {"clang_cl"}})
        set_toolchains("clang-cl")
    end

target("Verweave")
    add_rules("@levibuildscript/linkrule")
    add_rules("@levibuildscript/modpacker", {modVersion = verweaveVersion})
    add_defines('VERWEAVE_VERSION="' .. verweaveVersion .. '"')
    set_kind("shared")
    set_languages("c++23")
    set_symbols("debug")
    add_deps("VerweaveEngine")
    add_packages("levilamina-client-sdk", "nlohmann_json")
    add_headerfiles("src/**.h")
    add_files("src/**.cpp")
    add_includedirs("src", "engine/include")
    if is_plat("windows") then
        add_defines("NOMINMAX", "UNICODE")
        add_syslinks("winhttp")
        add_cxflags("/utf-8", "/W4", "/bigobj")
        add_cxflags(
            "-Wno-microsoft-cast",
            "-Wno-invalid-offsetof",
            "-Wno-c++2b-extensions",
            "-Wno-microsoft-include",
            "-Wno-ignored-qualifiers",
            "-Wno-missing-field-initializers",
            "-Wno-potentially-evaluated-expression",
            "-Wno-pragma-system-header-outside-header",
            {tools = {"clang_cl"}}
        )
        set_toolchains("clang-cl")
    end
    after_build(function (target)
        local destination = path.join(os.projectdir(), "bin", target:name())
        os.mkdir(destination)
        os.cp("COPYING", destination)
        os.cp("COPYING.LESSER", destination)
        os.cp("THIRD_PARTY_NOTICES.md", destination)
        os.cp("licenses", destination)
    end)

target("VerweaveTests")
    set_kind("binary")
    set_default(false)
    set_languages("c++23")
    set_rundir(os.projectdir())
    add_deps("VerweaveEngine")
    add_packages("nlohmann_json")
    add_includedirs("src", "engine/include")
    add_files(
        "tests/**.cpp",
        "src/app/Config.cpp",
        "src/network/BridgeDecision.cpp",
        "src/network/HttpProbe.cpp",
        "src/network/Messages.cpp",
        "src/network/ServerProtocol.cpp",
        "src/network/VersionBridge.cpp"
    )
    if is_plat("windows") then
        add_defines([[VERWEAVE_VERSION="test"]])
        add_syslinks("winhttp")
        add_cxflags("/utf-8", "/W4", "/bigobj")
        set_toolchains("clang-cl")
    end
