#include <loom_ext/prototype/PrototypeHotReload.h>

#include <loom/Renderer.h>

#include <algorithm>
#include <cstdlib>
#include <filesystem>

#if defined(_WIN32)
#include <process.h>
#endif

namespace loom::prototype {
namespace {

namespace fs = std::filesystem;

std::string resolveGlslang(const std::string& provided) {
    if (!provided.empty()) {
        return provided;
    }
    if (const char* sdk = std::getenv("VULKAN_SDK")) {
        std::error_code ec;
#if defined(_WIN32)
        const fs::path candidate =
            fs::path(sdk) / "Bin" / "glslangValidator.exe";
#else
        const fs::path candidate = fs::path(sdk) / "bin" / "glslangValidator";
#endif
        if (fs::exists(candidate, ec) && !ec) {
            return candidate.string();
        }
    }
    return "glslangValidator";
}

std::uint64_t fileMtime(const std::string& path, bool& ok) {
    std::error_code ec;
    const auto value = fs::last_write_time(path, ec);
    if (ec) {
        ok = false;
        return 0;
    }
    ok = true;
    return static_cast<std::uint64_t>(value.time_since_epoch().count());
}

std::uint64_t hashPaths(const std::string& a, const std::string& b) {
    std::uint64_t hash = 1469598103934665603ull;
    const auto mix = [&hash](const std::string& text) {
        for (const char c : text) {
            hash ^= static_cast<unsigned char>(c);
            hash *= 1099511628211ull;
        }
    };
    mix(a);
    mix("|");
    mix(b);
    return hash;
}

Expected<void, Error> runGlslang(const std::string& glslang,
                                 const std::string& source,
                                 const std::string& output) {
    std::error_code ec;
    if (!fs::exists(source, ec) || ec) {
        return Error{Error::Code::ShaderFileNotFound,
                     "shader source not found: " + source};
    }
    const auto native = [](std::string value) {
#if defined(_WIN32)
        std::replace(value.begin(), value.end(), '/', '\\');
#endif
        return value;
    };
    const std::string exe = native(glslang);
    const std::string src = native(source);
    const std::string out = native(output);
#if defined(_WIN32)
    const char* arguments[] = {exe.c_str(), "-V", src.c_str(), "-o",
                               out.c_str(), nullptr};
    const int result = _spawnv(_P_WAIT, exe.c_str(), arguments);
#else
    const std::string command =
        "\"" + exe + "\" -V \"" + src + "\" -o \"" + out + "\"";
    const int result = std::system(command.c_str());
#endif
    if (result != 0) {
        return Error{Error::Code::ShaderCompileFailed,
                     "glslangValidator failed for " + source};
    }
    return {};
}

}  // namespace

Expected<PrototypeHotReloadMaterial, Error> PrototypeHotReloadMaterial::create(
    Renderer& renderer, PrototypeHotReloadDesc desc) {
    if (desc.vertex_source.empty() && desc.fragment_source.empty()) {
        return Error{Error::Code::InvalidState,
                     "hot reload requires at least one shader source"};
    }

    PrototypeHotReloadMaterial result;
    result.desc_ = std::move(desc.material);
    result.vertex_source_ = desc.vertex_source;
    result.fragment_source_ = desc.fragment_source;
    result.glslang_ = resolveGlslang(desc.glslang_path);

    std::error_code ec;
    const fs::path base = fs::temp_directory_path(ec);
    if (ec) {
        return Error{Error::Code::InvalidState,
                     "cannot resolve temp directory for shader hot reload"};
    }
    result.output_dir_ =
        (base / ("loom-prototype-hot-" +
                 std::to_string(hashPaths(result.vertex_source_,
                                          result.fragment_source_))))
            .string();
    fs::create_directories(result.output_dir_, ec);
    if (ec) {
        return Error{Error::Code::InvalidState,
                     "cannot create shader hot reload directory: " +
                         result.output_dir_};
    }
    result.vertex_output_ = result.output_dir_ + "/hot.vert.spv";
    result.fragment_output_ = result.output_dir_ + "/hot.frag.spv";

    if (!result.vertex_source_.empty()) {
        if (auto compiled =
                runGlslang(result.glslang_, result.vertex_source_,
                           result.vertex_output_);
            !compiled) {
            return compiled.error();
        }
        result.desc_.vertex_shader = result.vertex_output_;
        bool ok = false;
        result.vertex_mtime_ = fileMtime(result.vertex_source_, ok);
        if (!ok) {
            return Error{Error::Code::ShaderFileNotFound,
                         "shader source not found: " + result.vertex_source_};
        }
    }
    if (!result.fragment_source_.empty()) {
        if (auto compiled =
                runGlslang(result.glslang_, result.fragment_source_,
                           result.fragment_output_);
            !compiled) {
            return compiled.error();
        }
        result.desc_.fragment_shader = result.fragment_output_;
        bool ok = false;
        result.fragment_mtime_ = fileMtime(result.fragment_source_, ok);
        if (!ok) {
            return Error{Error::Code::ShaderFileNotFound,
                         "shader source not found: " + result.fragment_source_};
        }
    }

    auto created = renderer.createMaterial(result.desc_);
    if (!created) {
        return created.error();
    }
    result.owner_ = std::move(*created);
    return result;
}

PrototypeHotReloadMaterial::Status PrototypeHotReloadMaterial::poll(
    Renderer& renderer) {
    bool vertex_changed = false;
    bool fragment_changed = false;

    if (!vertex_source_.empty()) {
        bool ok = false;
        const std::uint64_t mtime = fileMtime(vertex_source_, ok);
        if (ok && mtime != vertex_mtime_) {
            vertex_mtime_ = mtime;
            vertex_changed = true;
        }
    }
    if (!fragment_source_.empty()) {
        bool ok = false;
        const std::uint64_t mtime = fileMtime(fragment_source_, ok);
        if (ok && mtime != fragment_mtime_) {
            fragment_mtime_ = mtime;
            fragment_changed = true;
        }
    }
    if (!vertex_changed && !fragment_changed) {
        return Status::Clean;
    }

    if (vertex_changed) {
        if (auto compiled = runGlslang(glslang_, vertex_source_,
                                       vertex_output_);
            !compiled) {
            last_error_ = compiled.error().message;
            return Status::CompileFailed;
        }
    }
    if (fragment_changed) {
        if (auto compiled = runGlslang(glslang_, fragment_source_,
                                       fragment_output_);
            !compiled) {
            last_error_ = compiled.error().message;
            return Status::CompileFailed;
        }
    }

    auto rebuilt = renderer.createMaterial(desc_);
    if (!rebuilt) {
        last_error_ = rebuilt.error().message;
        return Status::CompileFailed;
    }
    owner_ = std::move(*rebuilt);
    last_error_.clear();
    return Status::Reloaded;
}

}  // namespace loom::prototype
