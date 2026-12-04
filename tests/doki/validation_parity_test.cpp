#include "doki_json.h"
#include "launcher_model.h"
#include "serve_client.h"

#include <algorithm>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <map>
#include <set>
#include <string>
#include <vector>

namespace la = ayther::doki;

namespace {

int fail(const std::string &msg) {
    std::cerr << "FAIL: " << msg << "\n";
    return 1;
}

using FieldCodes = std::map<std::string, std::set<std::string>>;

std::pair<bool, FieldCodes> extract_fields(const la::JsonValue &resp) {
    const bool ok = resp.get_bool("ok").value_or(false);
    FieldCodes map;
    if (const auto *fields = resp.get_array("fields")) {
        for (const auto &f : *fields) {
            const auto id = std::string(f.get_string("id").value_or(""));
            const auto idx = f.get_int("index").value_or(0);
            const std::string key = id + "[" + std::to_string(idx) + "]";
            if (const auto *codes = f.get_array("codes")) {
                for (const auto &c : *codes) {
                    if (c.is_string()) {
                        map[key].insert(std::get<std::string>(c.data));
                    }
                }
            }
        }
    }
    return {ok, map};
}

std::string read_file(const std::filesystem::path &path) {
    std::ifstream in(path, std::ios::binary);
    return std::string(std::istreambuf_iterator<char>(in), std::istreambuf_iterator<char>());
}

} // namespace

int main(int argc, char **argv) {
    if (argc < 3) {
        return fail("usage: doki_validation_parity_tests <minos-exe> <fixtures-dir>");
    }
    const std::filesystem::path minos_exe = argv[1];
    const std::filesystem::path fixtures_dir = argv[2];

    la::ServeClient client(minos_exe);
    if (!client.ensure_connected()) {
        return fail("failed to connect to minos serve");
    }
    const auto desc = client.request_json("{\"contract\":\"1.0\",\"op\":\"describe\"}");
    if (!desc) {
        return fail("failed to fetch describe");
    }
    const auto descriptors = la::parse_describe_options(*desc);

    const auto temp_dir =
        std::filesystem::temp_directory_path() / "ayther_doki_validation_parity_test";
    std::filesystem::remove_all(temp_dir);
    std::filesystem::create_directories(temp_dir);
    const auto req_file = temp_dir / "req.json";
    const auto out_file = temp_dir / "cli_out.json";

    struct CorpusCase {
        std::string name;
        std::string prefill;
    };

    const std::string rom_ok = (fixtures_dir / "public-synthetic.aytest").string();
    const std::string pack_ok = (fixtures_dir / "public-synthetic.ay").string();

    const std::vector<CorpusCase> corpus = {
        {"empty_request", ""},
        {"missing_materials",
         "--runtime=C:/missing/runtime.exe\n--rom=C:/missing/game.md\n"
         "--core=C:/missing/core.dll\n--take=C:/missing/a.ayr\n--output=C:/missing/out\n"},
        {"invalid_choices_and_numbers",
         "--runtime=C:/missing/runtime.exe\n--rom=C:/missing/game.md\n"
         "--core=C:/missing/core.dll\n--take=C:/missing/a.ayr\n--output=C:/missing/out\n"
         "--language=fr\n--presentation=bogus\n--at-end=bogus\n"
         "--subsystems=12x\n--core-option=broken\n"},
        {"repeated_missing_takes",
         "--runtime=C:/missing/runtime.exe\n--rom=C:/missing/game.md\n"
         "--core=C:/missing/core.dll\n--take=C:/missing/a.ayr\n--take=C:/missing/b.ayr\n"
         "--output=C:/missing/out\n"},
        {"missing_timeline", "--runtime=C:/missing/runtime.exe\n--rom=" + rom_ok +
                                 "\n--core=C:/missing/core.dll\n--timeline=C:/missing/a.timeline\n"
                                 "--output=" +
                                 temp_dir.string() + "\n"},
        {"existing_rom_and_pack_missing_take",
         "--runtime=C:/missing/runtime.exe\n--rom=" + rom_ok + "\n--pack=" + pack_ok +
             "\n--core=C:/missing/core.dll\n--take=C:/missing/a.ayr\n"
             "--output=" +
             temp_dir.string() + "\n"},
    };

    for (const auto &c : corpus) {
        la::LauncherModel model(descriptors);
        if (!c.prefill.empty()) {
            const auto err = la::apply_prefill(model, c.prefill);
            if (!err.empty()) {
                std::filesystem::remove_all(temp_dir);
                return fail("case " + c.name + ": prefill failed");
            }
        }
        const std::string req_json = model.request().to_json_object();

        // 1. Validate via Doki (serve)
        const std::string serve_payload = "{\"contract\":\"1.0\",\"op\":\"validate\",\"level\":"
                                          "\"materials\",\"token\":1,\"request\":" +
                                          req_json + "}";
        const auto serve_resp = client.request_json(serve_payload);
        if (!serve_resp) {
            std::filesystem::remove_all(temp_dir);
            return fail("case " + c.name + ": serve validate failed");
        }
        const auto [serve_ok, serve_fields] = extract_fields(*serve_resp);

        // 2. Validate via CLI (`minos validate`)
        {
            std::ofstream out(req_file, std::ios::binary | std::ios::trunc);
            out << "{\"request\":" << req_json << "}";
        }
#ifdef _WIN32
        const std::string cmd = "\"\"" + minos_exe.string() +
                                "\" validate --level materials --request \"" + req_file.string() +
                                "\" --format json > \"" + out_file.string() + "\" 2>&1\"";
#else
        const std::string cmd = "\"" + minos_exe.string() +
                                "\" validate --level materials --request \"" + req_file.string() +
                                "\" --format json > \"" + out_file.string() + "\" 2>&1";
#endif
        (void)std::system(cmd.c_str());
        const auto cli_json = la::parse_json(read_file(out_file));
        if (!cli_json) {
            std::filesystem::remove_all(temp_dir);
            return fail("case " + c.name + ": failed to parse CLI validate JSON");
        }
        const auto [cli_ok, cli_fields] = extract_fields(*cli_json);

        if (serve_ok != cli_ok || serve_fields != cli_fields) {
            std::filesystem::remove_all(temp_dir);
            return fail("case " + c.name + ": parity mismatch between Doki serve and CLI");
        }
    }

    std::filesystem::remove_all(temp_dir);
    return 0;
}
