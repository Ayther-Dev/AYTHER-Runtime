// T-PROTO-2 & T-PROTO-3 (MD-113, RF-1.4): Runtime rejects protocol 1.0 and 1.1 requests
// with `protocol_version_unsupported` (exit 65) without creating a session or emitting frames.
#include "control_message.h"
#include "inherited_channel.h"
#include "protocol_header.h"
#include "protocol_io.h"
#include "runtime_process.h"

#include <array>
#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <iostream>
#include <string>
#include <string_view>
#include <variant>
#include <vector>

namespace qa = ayther::minos;
namespace fs = std::filesystem;

namespace {

int failures = 0;

void expect(bool condition, std::string_view what) {
    if (!condition) {
        ++failures;
        std::cerr << "FAIL: " << what << '\n';
    }
}

std::wstring wide(const std::string &text) { return fs::path{text}.wstring(); }

std::vector<std::byte> encode_legacy_request(std::string_view toml_payload) {
    const auto header = qa::encode_protocol_header(
        {qa::MessageType::request, static_cast<std::uint32_t>(toml_payload.size()), 1U, 1U});
    std::vector<std::byte> bytes(header.begin(), header.end());
    for (const char ch : toml_payload) {
        bytes.push_back(static_cast<std::byte>(ch));
    }
    return bytes;
}

void run_legacy_case(const qa::RuntimeBinaryIdentity &identity, const fs::path &core,
                     const fs::path &rom, const fs::path &output_root, std::string_view label,
                     std::string_view toml_payload) {
    fs::remove_all(output_root);
    fs::create_directories(output_root / "appdata");

    auto control_created = qa::create_inherited_control_channel();
    auto data_created = qa::create_inherited_data_channel();
    auto *control = std::get_if<qa::InheritedControlChannel>(&control_created);
    auto *data = std::get_if<qa::InheritedDataChannel>(&data_created);
    expect(control != nullptr && data != nullptr, "channels created");
    if (control == nullptr || data == nullptr) {
        return;
    }

    const std::string run_id = std::string{"run-t-proto-"} + std::string{label};
    const std::vector<std::wstring> args{
        L"--qa-session",
        L"--core",
        core.wstring(),
        L"--rom",
        rom.wstring(),
        L"--qa-control-channel",
        wide(qa::inherited_data_channel_token(control->runtime_read.get())),
        L"--qa-data-channel",
        wide(qa::inherited_data_channel_token(data->runtime_write.get())),
        L"--qa-run-id",
        wide(run_id),
        L"--qa-presentation",
        L"none",
        L"--qa-take-position",
        L"0",
    };

    const std::vector<qa::RuntimeEnvironmentEntry> env{
        {L"APPDATA", (output_root / "appdata").wstring()},
        {L"SDL_AUDIO_DRIVER", L"dummy"},
        {L"SDL_AUDIO_FREQUENCY", L"44100"},
        {L"SDL_AUDIO_CHANNELS", L"2"},
        {L"SDL_AUDIO_DEVICE_SAMPLE_FRAMES", L"64"},
    };
    const std::array<qa::NativeChannelHandle, 2> inherited{control->runtime_read.get(),
                                                           data->runtime_write.get()};
    auto launched = qa::launch_runtime_process(identity, args, env, inherited);
    auto *process = std::get_if<qa::OwnedRuntimeProcess>(&launched);
    expect(process != nullptr, "runtime launched");
    if (process == nullptr) {
        return;
    }
    control->runtime_read.reset();
    data->runtime_write.reset();

    const auto packet = encode_legacy_request(toml_payload);
    expect(qa::decode_request_message(packet, 1U) ==
               qa::DecodedControlMessage{qa::ControlMessageError::protocol_version_unsupported},
           "decode_request_message classifies 1.x as protocol_version_unsupported");
    expect(qa::write_channel(control->supervisor_write, packet), "legacy request sent");
    control->supervisor_write.reset();

    // Expect zero messages on data channel (no admission, no session, no frames).
    const auto first_data = qa::read_protocol_message(data->supervisor_read, 2U);
    expect(std::holds_alternative<qa::ProtocolIoError>(first_data),
           "data channel must receive zero messages (no session, no frames)");

    std::int32_t exit_code = 0;
    expect(process->wait(5000U, exit_code), "runtime exited");
    expect(exit_code == 65, "runtime exited with qa_protocol_error (65)");
}

} // namespace

int main(int argc, char **argv) {
    if (argc < 5) {
        std::cerr << "usage: minos_protocol_20_rejection_test <runtime> <core> <rom> <work_dir>\n";
        return 2;
    }
    const auto identity_result = qa::identify_runtime_binary(fs::path{argv[1]});
    const auto *identity = std::get_if<qa::RuntimeBinaryIdentity>(&identity_result);
    if (identity == nullptr) {
        std::cerr << "failed to identify runtime binary\n";
        return 2;
    }
    const fs::path core{argv[2]};
    const fs::path rom{argv[3]};
    const fs::path work{argv[4]};

    // T-PROTO-2: protocol 1.0 request (schema_version = 1, no language)
    run_legacy_case(*identity, core, rom, work / "v10", "v10",
                    "schema_version = 1\n"
                    "schema_minor = 0\n"
                    "kind = 'request'\n"
                    "request_id = 'req-v10'\n"
                    "session_id = 'sess-v10'\n"
                    "conditions_id = 'cond-v10'\n"
                    "take_ids = ['take-v10']\n"
                    "admission = 'pending'\n");

    // T-PROTO-3: protocol 1.1 request (schema_version = 1, with language)
    run_legacy_case(*identity, core, rom, work / "v11", "v11",
                    "schema_version = 1\n"
                    "schema_minor = 0\n"
                    "kind = 'request'\n"
                    "request_id = 'req-v11'\n"
                    "session_id = 'sess-v11'\n"
                    "conditions_id = 'cond-v11'\n"
                    "take_ids = ['take-v11']\n"
                    "admission = 'pending'\n"
                    "language = 'es'\n");

    if (failures != 0) {
        std::cerr << failures << " failure(s)\n";
        return 1;
    }
    return 0;
}
