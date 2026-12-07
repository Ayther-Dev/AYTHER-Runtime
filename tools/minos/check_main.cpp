#include "campaign_audit.h"
#include "check_messages.h"
#include "check_option_descriptors.h"
#include "check_options.h"
#include "check_runner.h"
#include "console_interrupt.h"
#include "doki_contract.h"
#include "evidence_query_index.h"
#include "json_fields.h"
#include "query_options.h"

#if defined(AYTHER_AUDIO_QA_HAS_RUNTIME_VERSION)
#include "ayther_runtime_version.h"
#endif
#if defined(AYTHER_AUDIO_QA_HAS_SOURCE_COMMIT)
#include "ayther_runtime_commit.h"
#endif

#include <charconv>
#include <filesystem>
#include <fstream>
#include <iomanip>
#include <iostream>
#include <iterator>
#include <optional>
#include <span>
#include <sstream>
#include <string_view>
#include <system_error>
#include <utility>
#include <variant>
#include <vector>

#ifdef _WIN32
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#endif

namespace {

class Utf8ConsoleGuard final {
  public:
    Utf8ConsoleGuard() noexcept {
#ifdef _WIN32
        const HANDLE out = GetStdHandle(STD_OUTPUT_HANDLE);
        const HANDLE err = GetStdHandle(STD_ERROR_HANDLE);
        const bool is_console =
            (out != INVALID_HANDLE_VALUE && out != nullptr && GetFileType(out) == FILE_TYPE_CHAR) ||
            (err != INVALID_HANDLE_VALUE && err != nullptr && GetFileType(err) == FILE_TYPE_CHAR);
        if (is_console) {
            previous_cp_ = GetConsoleOutputCP();
            if (previous_cp_ != 0U && previous_cp_ != CP_UTF8) {
                SetConsoleOutputCP(CP_UTF8);
                changed_ = true;
            }
        }
#endif
    }
    ~Utf8ConsoleGuard() {
#ifdef _WIN32
        if (changed_)
            SetConsoleOutputCP(previous_cp_);
#endif
    }
    Utf8ConsoleGuard(const Utf8ConsoleGuard &) = delete;
    Utf8ConsoleGuard &operator=(const Utf8ConsoleGuard &) = delete;

  private:
#ifdef _WIN32
    UINT previous_cp_{};
    bool changed_{false};
#endif
};

constexpr int incomplete_exit_code = 2;
constexpr int invalid_invocation_exit_code = 3;
constexpr int evidence_failure_exit_code = 4;

void emit_user_message(ayther::minos::CheckLanguage language, ayther::minos::CheckMessage message) {
    std::cerr << "minos_message[" << ayther::minos::check_language_code(language)
              << "]: " << ayther::minos::check_message(language, message) << '\n';
}

// Spec 002 (RF-1.2, RNF-7): parse errors happen before the language is validated;
// honour `--language en` when it is present so the message is still localized.
ayther::minos::CheckLanguage language_hint(std::span<const std::string_view> arguments) {
    for (std::size_t index = 0; index + 1U < arguments.size(); ++index)
        if (arguments[index] == "--language" && arguments[index + 1U] == "en")
            return ayther::minos::CheckLanguage::english;
    return ayther::minos::CheckLanguage::spanish;
}

int run_query(std::span<const std::string_view> arguments) {
    const auto parsed = ayther::minos::parse_query_options(arguments);
    const auto *options = std::get_if<ayther::minos::QueryOptions>(&parsed);
    if (options == nullptr) {
        const auto &error = std::get<ayther::minos::CheckOptionError>(parsed);
        std::cerr << "minos_error: " << ayther::minos::check_option_error_code(error.code);
        if (!error.option.empty())
            std::cerr << ": " << error.option;
        std::cerr << '\n';
        emit_user_message(ayther::minos::CheckLanguage::spanish,
                          ayther::minos::CheckMessage::invalid_options);
        return invalid_invocation_exit_code;
    }
    const auto language = options->language == "en" ? ayther::minos::CheckLanguage::english
                                                    : ayther::minos::CheckLanguage::spanish;
    const auto opened = ayther::minos::read_evidence_query_index(options->index);
    const auto *index = std::get_if<ayther::minos::EvidenceQueryIndex>(&opened);
    if (index == nullptr) {
        std::cerr << "minos_error: evidence_query_index_unavailable\n";
        emit_user_message(language, ayther::minos::CheckMessage::query_index_unavailable);
        return evidence_failure_exit_code;
    }
    const ayther::minos::FactId origin{options->run_id, options->producer_id, options->sequence};
    const auto routes = ayther::minos::query_evidence_index(*index, origin);
    std::cout << ayther::minos::format_evidence_query(origin, routes) << '\n';
    if (routes.empty()) {
        emit_user_message(language, ayther::minos::CheckMessage::query_not_found);
        return incomplete_exit_code;
    }
    emit_user_message(language, ayther::minos::CheckMessage::query_found);
    return 0;
}

int run_audit(const std::span<const std::string_view> arguments) {
    std::string run_directory;
    std::string run_id;
    std::string expected_text;
    std::string language{"es"};
    for (std::size_t index{}; index < arguments.size(); ++index) {
        const auto option = arguments[index];
        if (index + 1U >= arguments.size()) {
            std::cerr << "minos_error: invalid_audit_options\n";
            return invalid_invocation_exit_code;
        }
        const auto value = arguments[++index];
        std::string *destination{};
        if (option == "--run-directory")
            destination = &run_directory;
        else if (option == "--run-id")
            destination = &run_id;
        else if (option == "--expected-assignments")
            destination = &expected_text;
        else if (option == "--language")
            destination = &language;
        else {
            std::cerr << "minos_error: invalid_audit_option: " << option << '\n';
            return invalid_invocation_exit_code;
        }
        if (!destination->empty() && destination != &language) {
            std::cerr << "minos_error: duplicate_audit_option: " << option << '\n';
            return invalid_invocation_exit_code;
        }
        destination->assign(value);
    }
    std::uint64_t expected{};
    const auto parsed = std::from_chars(expected_text.data(),
                                        expected_text.data() + expected_text.size(), expected);
    if (run_directory.empty() || run_id.empty() || expected_text.empty() ||
        parsed.ec != std::errc{} || parsed.ptr != expected_text.data() + expected_text.size() ||
        (language != "es" && language != "en")) {
        std::cerr << "minos_error: invalid_audit_options\n";
        return invalid_invocation_exit_code;
    }
    const auto audited = ayther::minos::audit_campaign_evidence(
        std::filesystem::path{run_directory}, run_id, expected);
    const auto *summary = std::get_if<ayther::minos::CampaignAuditSummary>(&audited);
    if (summary == nullptr) {
        const auto err = std::get<ayther::minos::CampaignAuditError>(audited);
        const bool direct_evidence_error =
            err == ayther::minos::CampaignAuditError::evidence_version_unsupported ||
            err == ayther::minos::CampaignAuditError::evidence_corrupt;
        std::cerr << "minos_error: " << (direct_evidence_error ? "" : "campaign_audit_")
                  << ayther::minos::campaign_audit_error_code(err) << '\n';
        std::cerr << "minos_message[" << language << "]: "
                  << (language == "es" ? "No se pudo reabrir y auditar la evidencia."
                                       : "The evidence could not be reopened and audited.")
                  << '\n';
        return evidence_failure_exit_code;
    }
    std::cout << ayther::minos::format_campaign_audit(*summary) << '\n';
    std::cerr << "minos_message[" << language << "]: "
              << (summary->complete
                      ? (language == "es" ? "La evidencia de la campaña está completa."
                                          : "The campaign evidence is complete.")
                      : (language == "es" ? "La evidencia de la campaña está incompleta."
                                          : "The campaign evidence is incomplete."))
              << '\n';
    return summary->complete ? 0 : incomplete_exit_code;
}

// Spec 002 (RF-1.8, contracts.md C5): `options --format toml` publishes the
// inventory of the compiled version with the schema of the reference inventory.
int run_options(const std::span<const std::string_view> arguments) {
    if (arguments.size() != 2U || arguments[0] != "--format" || arguments[1] != "toml") {
        std::cerr << "minos_error: invalid_options_invocation\n";
        std::cerr << ayther::minos::format_check_usage() << '\n';
        return invalid_invocation_exit_code;
    }
#if defined(AYTHER_AUDIO_QA_HAS_RUNTIME_VERSION)
    constexpr std::string_view compiled_ref = ayther::runtime::runtime_version;
#else
    constexpr std::string_view compiled_ref = "unknown";
#endif
    // C5 (D-3): the commit of the sources, as the reference inventory names it.
#if defined(AYTHER_AUDIO_QA_HAS_SOURCE_COMMIT)
    constexpr std::string_view compiled_commit = ayther::runtime::source_commit;
#else
    constexpr std::string_view compiled_commit{};
#endif
    std::cout << ayther::minos::format_check_option_inventory(compiled_ref, compiled_commit);
    return 0;
}

int run_describe(const std::span<const std::string_view> arguments) {
    if (arguments.size() != 2U || arguments[0] != "--format" || arguments[1] != "json") {
        std::cerr << "minos_error: invalid_describe_invocation\n";
        std::cerr << ayther::minos::format_check_usage() << '\n';
        return invalid_invocation_exit_code;
    }
    std::cout << ayther::minos::format_describe_json();
    return 0;
}

int run_validate(const std::span<const std::string_view> arguments) {
    std::optional<ayther::minos::ValidationLevel> level;
    std::filesystem::path request_path;
    std::string_view format;
    for (std::size_t i = 0; i < arguments.size(); ++i) {
        const auto arg = arguments[i];
        if (arg == "--level" && i + 1 < arguments.size()) {
            const auto val = arguments[++i];
            if (val == "form")
                level = ayther::minos::ValidationLevel::form;
            else if (val == "materials")
                level = ayther::minos::ValidationLevel::materials;
            else {
                std::cerr << "minos_error: invalid_validate_invocation\n";
                return invalid_invocation_exit_code;
            }
        } else if (arg == "--request" && i + 1 < arguments.size()) {
            request_path = std::filesystem::path{arguments[++i]};
        } else if (arg == "--format" && i + 1 < arguments.size()) {
            format = arguments[++i];
        } else {
            std::cerr << "minos_error: invalid_validate_invocation\n";
            return invalid_invocation_exit_code;
        }
    }
    if (!level || request_path.empty() || format != "json") {
        std::cerr << "minos_error: invalid_validate_invocation\n";
        return invalid_invocation_exit_code;
    }
    std::ifstream input{request_path, std::ios::binary};
    if (!input) {
        std::cerr << "minos_error: validate_request_unreadable\n";
        return invalid_invocation_exit_code;
    }
    const std::string text{std::istreambuf_iterator<char>{input}, std::istreambuf_iterator<char>{}};
    const auto parsed_json = ayther::minos::parse_json_fields(text);
    if (!parsed_json) {
        std::cerr << "minos_error: validate_request_invalid_json\n";
        return invalid_invocation_exit_code;
    }
    const auto token = parsed_json->unsigned_number("token").value_or(0ULL);
    const std::string_view prefix = parsed_json->find("request") != nullptr ? "request." : "";
    const auto result = ayther::minos::run_validation(*level, token, *parsed_json, prefix);
    std::cout << ayther::minos::format_validation_result_json(result);
    return 0;
}

int run_serve(const std::filesystem::path &self_exe) {
#if defined(AYTHER_AUDIO_QA_HAS_RUNTIME_VERSION)
    constexpr std::string_view minos_version = ayther::runtime::runtime_version;
#else
    constexpr std::string_view minos_version = "0.1.0";
#endif
    ayther::minos::ServeSession session{std::string{minos_version}, self_exe};
    session.run(std::cin, std::cout);
    return 0;
}

// The console client of run_check: every report line goes to stderr, as before, and the
// messages follow --language (RNF-7).
class ConsoleObserver final : public ayther::minos::CheckObserver {
  public:
    explicit ConsoleObserver(ayther::minos::CheckLanguage language) : language_(language) {}

    void on_phase(ayther::minos::RequestPhase) override {}
    void on_replay_state(const ayther::minos::ReplayStateView &) override {}
    void on_take_outcome(const ayther::minos::TakeOutcome &) override {}
    void on_report(std::string_view line) override { std::cerr << line << '\n'; }
    void on_message(ayther::minos::CheckMessage message) override {
        emit_user_message(language_, message);
    }

  private:
    ayther::minos::CheckLanguage language_;
};

} // namespace

int main(int argc, char **argv) {
    const Utf8ConsoleGuard utf8_console;
    if (argc >= 2 && std::string_view{argv[1]} == "audit") {
        std::vector<std::string_view> audit_arguments;
        audit_arguments.reserve(static_cast<std::size_t>(argc - 2));
        for (int index = 2; index < argc; ++index)
            audit_arguments.emplace_back(argv[index] != nullptr ? argv[index] : "");
        return run_audit(audit_arguments);
    }
    if (argc >= 2 && std::string_view{argv[1]} == "query") {
        std::vector<std::string_view> query_arguments;
        query_arguments.reserve(static_cast<std::size_t>(argc - 2));
        for (int index = 2; index < argc; ++index)
            query_arguments.emplace_back(argv[index] != nullptr ? argv[index] : "");
        return run_query(query_arguments);
    }
    if (argc >= 2 && std::string_view{argv[1]} == "options") {
        std::vector<std::string_view> option_arguments;
        option_arguments.reserve(static_cast<std::size_t>(argc - 2));
        for (int index = 2; index < argc; ++index)
            option_arguments.emplace_back(argv[index] != nullptr ? argv[index] : "");
        return run_options(option_arguments);
    }
    if (argc >= 2 && std::string_view{argv[1]} == "describe") {
        std::vector<std::string_view> describe_arguments;
        describe_arguments.reserve(static_cast<std::size_t>(argc - 2));
        for (int index = 2; index < argc; ++index)
            describe_arguments.emplace_back(argv[index] != nullptr ? argv[index] : "");
        return run_describe(describe_arguments);
    }
    if (argc >= 2 && std::string_view{argv[1]} == "validate") {
        std::vector<std::string_view> validate_arguments;
        validate_arguments.reserve(static_cast<std::size_t>(argc - 2));
        for (int index = 2; index < argc; ++index)
            validate_arguments.emplace_back(argv[index] != nullptr ? argv[index] : "");
        return run_validate(validate_arguments);
    }
    if (argc == 2 && std::string_view{argv[1]} == "serve") {
        const std::filesystem::path self_exe = argc >= 1 && argv[0] != nullptr
                                                   ? std::filesystem::path{argv[0]}
                                                   : std::filesystem::path{};
        return run_serve(self_exe);
    }
    if (argc < 2 || std::string_view{argv[1]} != "check") {
        std::cerr << "minos_error: invalid_invocation: expected command 'check'\n";
        std::cerr << ayther::minos::format_check_usage() << '\n';
        emit_user_message(ayther::minos::CheckLanguage::spanish,
                          ayther::minos::CheckMessage::invalid_invocation);
        return invalid_invocation_exit_code;
    }

    std::vector<std::string_view> arguments;
    arguments.reserve(static_cast<std::size_t>(argc - 2));
    for (int index = 2; index < argc; ++index)
        arguments.emplace_back(argv[index] != nullptr ? argv[index] : "");

    const auto parsed = ayther::minos::parse_check_options(arguments);
    if (const auto *error = parsed.error()) {
        const auto code = ayther::minos::check_option_error_code(error->code);
        std::cerr << "minos_error: " << code;
        if (!error->option.empty())
            std::cerr << ": " << error->option;
        std::cerr << '\n';
        // RNF-7: the field and its problem, localized.
        const auto hinted = language_hint(arguments);
        if (const auto text = ayther::minos::check_issue_message(hinted, code))
            std::cerr << "minos_message[" << ayther::minos::check_language_code(hinted)
                      << "]: " << (error->option.empty() ? "" : error->option + ": ") << *text
                      << '\n';
        emit_user_message(hinted, ayther::minos::CheckMessage::invalid_options);
        return invalid_invocation_exit_code;
    }

    const auto language = parsed.options()->language == "en"
                              ? ayther::minos::CheckLanguage::english
                              : ayther::minos::CheckLanguage::spanish;

    // Spec 002 (contracts.md C5, BR-070): the command is a thin client of run_check; Ctrl+C
    // requests the same cancellation as the library token (RF-2.5).
    ayther::minos::CancelToken cancel;
    const ayther::minos::ConsoleInterruptHandler interrupt_handler{cancel};
    if (!interrupt_handler.installed()) {
        std::cerr << "minos_error: interrupt_handler_unavailable\n";
        emit_user_message(language, ayther::minos::CheckMessage::interrupt_handler_unavailable);
        return evidence_failure_exit_code;
    }
    ConsoleObserver observer{language};
    const auto outcome = ayther::minos::run_check(*parsed.options(), observer, cancel);
    return outcome.exit_code;
}
