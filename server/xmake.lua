-- Verweave for a LeviLamina dedicated server (prototype). A project of its own, so the client's
-- xmake-requires.lock and build directory stay as they are. Run it inside server/ and
-- keep "-P .": without it xmake uses the client's project in the parent directory.
--   cd server
--   xmake f -P . -a x64 -m release -p windows -y
--   xmake build -P . Verweave
add_rules("mode.debug", "mode.release")
set_license("LGPL-3.0-only")
set_policy("package.requires_lock", true)

local verweaveVersion = "0.1.0-beta.1"

add_repositories("levimc-repo https://github.com/LiteLDev/xmake-repo.git")

-- LeviBuildScript's rules read this option.
option("target_type")
    set_default("server")
    set_showmenu(true)
    set_values("server")
option_end()

includes("../packages/levilamina-server-sdk.lua")
add_requires("levilamina-server-sdk 26.60.7", {configs = {shared = true}})
add_requires("levibuildscript 0.6.1")
add_requires("nlohmann_json v3.12.0")

if not has_config("vs_runtime") then
    set_runtimes("MD")
end

set_toolchains("clang-cl")
set_languages("c++23")

local root = path.directory(os.scriptdir())
local bedrockRoot = path.join(root, "third_party", "bedrock-protocol")
local bedrockGenerated = path.join(root, "build", "generated", "bedrock-protocol")
local bedrockSources = {}
for _, schema in ipairs(os.files(path.join(bedrockRoot, "protocol", "*.py"))) do
    local module = path.basename(schema)
    if module:sub(1, 2) ~= "__" then
        table.insert(bedrockSources, path.join(bedrockGenerated, "bedrock", "protocol", module .. ".cpp"))
    end
end

target("VerweaveEngine")
    on_load(function ()
        if os.isfile(path.join(bedrockGenerated, "bedrock", "protocol", "network.h")) then return end
        print("Generating bedrock-protocol codecs")
        os.mkdir(bedrockGenerated)
        local oldPythonPath = os.getenv("PYTHONPATH")
        os.setenv("PYTHONPATH", path.join(bedrockRoot, "compiler", "src"))
        os.vrunv("python", {"-B", "-m", "bedrock_protocol_compiler",
            path.join(bedrockRoot, "protocol"), "--out", bedrockGenerated})
        if oldPythonPath then os.setenv("PYTHONPATH", oldPythonPath) end
    end)
    set_kind("static")
    add_includedirs(
        path.join(root, "engine", "include"),
        path.join(root, "third_party", "endweave", "src"),
        path.join(bedrockRoot, "include"),
        bedrockGenerated,
        {public = true}
    )
    add_files(path.join(root, "engine", "src", "*.cpp"))
    add_files(path.join(root, "third_party", "endweave", "src", "endweave", "protocols", "**", "*.cpp"))
    for _, source in ipairs(bedrockSources) do
        add_files(source)
    end
    add_defines("NOMINMAX", "UNICODE")
    add_cxflags("/utf-8", "/W3", "/bigobj")
    add_cxflags("-fbracket-depth=1024", {tools = {"clang_cl"}})

target("Verweave")
    add_rules("@levibuildscript/linkrule")
    add_rules("@levibuildscript/modpacker", {modVersion = verweaveVersion})
    add_defines('VERWEAVE_VERSION="' .. verweaveVersion .. '"')
    set_kind("shared")
    set_symbols("debug")
    add_deps("VerweaveEngine")
    add_packages("levilamina-server-sdk", "nlohmann_json")
    add_includedirs(path.join(root, "src"), path.join(root, "engine", "include"), "src")
    add_headerfiles("src/**.h")
    add_files(
        "src/**.cpp",
        path.join(root, "src", "app", "Config.cpp"),
        path.join(root, "src", "app", "MemoryOperators.cpp"),
        path.join(root, "src", "network", "BridgeDecision.cpp"),
        path.join(root, "src", "network", "HostPeerHooks.cpp"),
        path.join(root, "src", "network", "Messages.cpp"),
        path.join(root, "src", "network", "VersionBridge.cpp")
    )
    add_defines("NOMINMAX", "UNICODE")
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
    after_build(function (target)
        local destination = path.join(os.projectdir(), "bin", target:name())
        os.mkdir(destination)
        for _, item in ipairs({"COPYING", "COPYING.LESSER", "THIRD_PARTY_NOTICES.md", "licenses"}) do
            os.cp(path.join(root, item), destination)
        end
    end)
