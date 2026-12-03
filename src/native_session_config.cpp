#include "native_session_config.h"

#include <algorithm>
#include <span>
#include <string_view>
#include <utility>

namespace ayther::runtime {
namespace {

using Bytes = std::vector<std::uint8_t>;
namespace native = ayther::engine;

NativeSessionConfigResult failure(std::string reason, std::string message) {
    NativeSessionConfigResult result;
    result.reason = std::move(reason);
    result.message = std::move(message);
    return result;
}

} // namespace

std::uint32_t infer_native_system_override(std::string_view rom_path) {
    const auto dot = rom_path.rfind('.');
    if (dot == std::string_view::npos)
        return 0;
    const auto ext = rom_path.substr(dot);
    if (ext.size() == 3 && (ext[1] == 's' || ext[1] == 'S') && (ext[2] == 'g' || ext[2] == 'G')) {
        return 4; // TESSERA_SYSTEM_SG1000
    }
    return 0;
}

NativeSessionConfigResult megadrive_session_config(Bytes content, Bytes memory,
                                                   std::uint32_t system_override) {
    if (content.empty())
        return failure("native.config_failed", "la ROM esta vacia");
    if (memory.empty())
        memory.resize(native_persistent_memory_bytes);

    native::NativeDetection detection;
    const native::NativeResult detected =
        native::NativeEmulation::detect(content, system_override, detection);
    if (detected.code != 0)
        return failure("native.unavailable",
                       "el Engine no pudo detectar el sistema con Tessera (codigo " +
                           std::to_string(detected.code) + ")");
    std::string_view backend_id;
    switch (detection.system) {
    case 1:
        backend_id = "megadrive";
        break;
    case 2:
        backend_id = "mastersystem";
        break;
    case 3:
        backend_id = "gamegear";
        break;
    case 4:
        backend_id = "sg1000";
        break;
    default:
        return failure("core.unsupported_system", "sistema no soportado por Tessera todavia");
    }

    std::vector<native::NativeBackendInfo> backends;
    if (native::NativeEmulation::backends(backends).code != 0)
        return failure("native.unavailable", "este Engine no incluye el proveedor Tessera");
    const auto found = std::ranges::find(backends, backend_id, &native::NativeBackendInfo::id);
    if (found == backends.end())
        return failure("native.unavailable",
                       "el Tessera instalado no tiene el backend " + std::string(backend_id));

    NativeSessionConfigResult result;
    native::NativeConfig &config = result.config;
    config.backend_id = found->id;
    config.content = std::move(content);
    config.initial_persistent_memory = std::move(memory);
    config.system_override = detection.system;
    const native::NativeResult built = native::NativeEmulation::build_config(
        config.backend_id, config.initial_persistent_memory, config.config);
    if (built.code != 0) {
        return failure("native.config_failed",
                       "el Engine no pudo construir la configuracion de sesion (codigo " +
                           std::to_string(built.code) + ")");
    }
    result.ok = true;
    return result;
}

} // namespace ayther::runtime
