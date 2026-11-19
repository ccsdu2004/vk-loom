#pragma once

#include <loom/Error.h>

#include <cstdint>
#include <string>
#include <utility>

namespace loom {

// Import-specific error domain. Importers no longer expose the core renderer
// error codes; they map to categories meaningful to asset loading.
enum class ImportErrorCode : uint8_t {
    FileNotFound,
    ParseFailed,
    Unsupported,
    InvalidData,
};

struct ImportError {
    ImportErrorCode code = ImportErrorCode::InvalidData;
    std::string     message;

    ImportError() = default;

    ImportError(ImportErrorCode code_value, std::string text)
        : code(code_value), message(std::move(text)) {}

    // Bridges helpers that still report through the core Error type.
    ImportError(const Error& error)
        : code(fromCoreCode(error.code)), message(error.message) {}

    Error toError() const {
        Error::Code core = Error::Code::MeshImportFailed;
        switch (code) {
            case ImportErrorCode::FileNotFound:
                core = Error::Code::MeshFileNotFound;
                break;
            case ImportErrorCode::ParseFailed:
            case ImportErrorCode::InvalidData:
                core = Error::Code::MeshImportFailed;
                break;
            case ImportErrorCode::Unsupported:
                core = Error::Code::NotImplemented;
                break;
        }
        return Error{core, message};
    }

    static ImportErrorCode fromCoreCode(Error::Code code) noexcept {
        switch (code) {
            case Error::Code::MeshFileNotFound:
            case Error::Code::TextureFileNotFound:
                return ImportErrorCode::FileNotFound;
            case Error::Code::NotImplemented:
                return ImportErrorCode::Unsupported;
            case Error::Code::MeshImportFailed:
            case Error::Code::TextureImportFailed:
                return ImportErrorCode::ParseFailed;
            default:
                return ImportErrorCode::InvalidData;
        }
    }
};

}  // namespace loom
