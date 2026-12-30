#include "core/lesson.hpp"
#include "core/named_rule_battery_check.hpp"
#include "core/named_rule_constant_variation_check.hpp"

#include <algorithm>
#include <set>
#include <stdexcept>

namespace lgaed::curriculum {
namespace {
bool whitespace(char c) { return c == ' ' || c == '\t' || c == '\n' || c == '\r' || c == '\v' || c == '\f'; }
bool puzzle_type(BlockType type) {
    return type == BlockType::multiple_choice || type == BlockType::output_prediction ||
        type == BlockType::fill_code || type == BlockType::order_code ||
        type == BlockType::inline_fill_code || type == BlockType::drag_fill_code || type == BlockType::math_puzzle;
}
bool identifier(char c) {
    return (c >= 'A' && c <= 'Z') || (c >= 'a' && c <= 'z') || (c >= '0' && c <= '9') || c == '_' || static_cast<unsigned char>(c) >= 128;
}
std::string_view trimmed(std::string_view value) {
    while (!value.empty() && whitespace(value.front())) value.remove_prefix(1);
    while (!value.empty() && whitespace(value.back())) value.remove_suffix(1);
    return value;
}
std::string prediction_output_lines(std::string_view value) {
    std::string result;
    result.reserve(value.size());
    for (std::size_t at = 0; at < value.size(); ++at) {
        // Only the native CRLF spelling denotes the same line break as LF.
        // A lone CR, spaces and every other output byte remain significant.
        if (value[at] == '\r' && at + 1 < value.size() && value[at + 1] == '\n') ++at;
        result += value[at];
    }
    return result;
}
std::size_t quoted_end(std::string_view text, std::size_t start) {
    const char quote = text[start];
    for (auto index = start + 1; index < text.size(); ++index) {
        if (text[index] == '\\') ++index;
        else if (text[index] == quote) return index + 1;
    }
    return text.size();
}
std::optional<std::size_t> raw_end(std::string_view text, std::size_t start) {
    if (start && identifier(text[start - 1])) return {};
    for (const std::string_view prefix : {"u8R\"", "uR\"", "UR\"", "LR\"", "R\""}) {
        if (!text.substr(start).starts_with(prefix)) continue;
        const auto delimiter_start = start + prefix.size();
        auto body = delimiter_start;
        while (body < text.size() && text[body] != '(') {
            const auto c = static_cast<unsigned char>(text[body]);
            if (body - delimiter_start >= 16 || c < 0x21 || c > 0x7e || c == ')' || c == '\\') return {};
            ++body;
        }
        if (body == text.size()) return {};
        const auto closing = ")" + std::string(text.substr(delimiter_start, body - delimiter_start)) + "\"";
        const auto end = text.find(closing, body + 1);
        return end == std::string_view::npos ? text.size() : end + closing.size();
    }
    return {};
}
std::size_t number_end(std::string_view text, std::size_t start) {
    auto index = start + 1;
    while (index < text.size()) {
        const auto c = text[index];
        if (identifier(c) || c == '.') ++index;
        else if (c == '\'' && index + 1 < text.size() && identifier(text[index + 1])) index += 2;
        else if ((c == '+' || c == '-') && std::string_view("eEpP").find(text[index - 1]) != std::string_view::npos) ++index;
        else break;
    }
    return index;
}
std::size_t token_end(std::string_view text, std::size_t index) {
    if (const auto raw = raw_end(text, index)) return *raw;
    if (text[index] == '"' || text[index] == '\'') return quoted_end(text, index);
    if ((text[index] >= '0' && text[index] <= '9') ||
        (text[index] == '.' && index + 1 < text.size() && text[index + 1] >= '0' && text[index + 1] <= '9')) return number_end(text, index);
    return index + 1;
}
std::vector<bool> literal_holes(std::string_view text,std::string_view marker) {
    std::vector<std::pair<std::size_t,std::size_t>> ranges;
    auto i = std::size_t{0};
    while (i < text.size()) {
        if (text.substr(i).starts_with("//")) {
            const auto end = text.find('\n', i + 2); i = end == text.npos ? text.size() : end;
        } else if (text.substr(i).starts_with("/*")) {
            const auto end = text.find("*/", i + 2); i = end == text.npos ? text.size() : end + 2;
        } else {
            const bool literal = raw_end(text, i).has_value() || text[i] == '"' || text[i] == '\'';
            const auto end = token_end(text, i);
            if (literal) ranges.emplace_back(i,end);
            i = end;
        }
    }
    std::vector<bool> result;
    auto hole = text.find(marker);
    while (hole != text.npos) {
        result.push_back(std::ranges::any_of(ranges,[&](const auto& range) { return hole >= range.first && hole < range.second; }));
        hole = text.find(marker,hole + marker.size());
    }
    return result;
}
std::string decimal_magnitude(std::string_view value) {
    const auto first = value.find_first_not_of('0');
    return first == value.npos ? "0" : std::string(value.substr(first));
}
std::string add_magnitudes(std::string_view left,std::string_view right) {
    std::string result; int carry = 0;
    auto a = left.size(), b = right.size();
    while (a || b || carry) {
        auto sum = carry;
        if (a) sum += left[--a] - '0';
        if (b) sum += right[--b] - '0';
        result += static_cast<char>('0' + sum % 10); carry = sum / 10;
    }
    std::ranges::reverse(result); return result;
}
std::string subtract_magnitudes(std::string_view left,std::string_view right) {
    std::string result; int borrow = 0; auto a = left.size(), b = right.size();
    while (a) {
        int digit = left[--a] - '0' - borrow; if (b) digit -= right[--b] - '0';
        borrow = digit < 0 ? 1 : 0; if (borrow) digit += 10; result += static_cast<char>('0' + digit);
    }
    std::ranges::reverse(result); return decimal_magnitude(result);
}
std::string shifted_exponent(std::string exponent,std::int64_t shift) {
    bool negative = exponent.starts_with('-');
    auto magnitude = negative ? exponent.substr(1) : exponent;
    const bool shift_negative = shift < 0;
    const auto addition = std::to_string(shift_negative ? -shift : shift);
    if (negative == shift_negative) magnitude = add_magnitudes(magnitude,addition);
    else if (magnitude.size() > addition.size() || (magnitude.size() == addition.size() && magnitude >= addition))
        magnitude = subtract_magnitudes(magnitude,addition);
    else { magnitude = subtract_magnitudes(addition,magnitude); negative = shift_negative; }
    return magnitude == "0" ? "0" : (negative ? "-" : "") + magnitude;
}
struct DecimalValue {
    std::string significand,exponent;
    bool operator==(const DecimalValue&) const = default;
};
std::optional<DecimalValue> decimal_literal(std::string_view answer) {
    const auto text = trimmed(answer);
    // Same resource bound and exact decimal profile as Android CppDecimalLiteral.
    // No IEEE conversion or allocation proportional to an exponent's value.
    if (text.size() > 16384) throw std::length_error("C++ decimal literal exceeds the parser limit of 16384 characters");
    if (text.empty()) return {};
    std::size_t cursor = 0;
    const auto digit = [](char c) { return c >= '0' && c <= '9'; };
    const auto digits = [&]() {
        std::string result;
        while (cursor < text.size()) {
            const auto c = text[cursor];
            if (digit(c)) { result += c; ++cursor; }
            else if (!result.empty() && c == '\'' && cursor + 1 < text.size() && digit(text[cursor + 1])) ++cursor;
            else break;
        }
        return result;
    };
    const auto integral = digits();
    const bool point = cursor < text.size() && text[cursor] == '.';
    if (point) ++cursor;
    const auto fraction = point ? digits() : std::string{};
    if (integral.empty() && fraction.empty()) return {};
    const bool has_exponent = cursor < text.size() && (text[cursor] == 'e' || text[cursor] == 'E');
    std::string exponent = "0";
    if (has_exponent) {
        ++cursor; bool negative = false;
        if (cursor < text.size() && (text[cursor] == '+' || text[cursor] == '-')) negative = text[cursor++] == '-';
        const auto value = digits(); if (value.empty()) return {};
        exponent = decimal_magnitude(value); if (negative && exponent != "0") exponent = '-' + exponent;
    }
    if (cursor != text.size()) return {};
    if (!point && !has_exponent && ((integral.front() == '0' && integral.size() != 1) || integral.size() > 10 ||
        (integral.size() == 10 && integral > "2147483647"))) return {};
    const auto value = integral + fraction; const auto first = value.find_first_not_of('0');
    if (first == value.npos) return DecimalValue{"0","0"};
    const auto last = value.find_last_not_of('0');
    const auto shift = static_cast<std::int64_t>(value.size() - last - 1) - static_cast<std::int64_t>(fraction.size());
    return DecimalValue{value.substr(first,last - first + 1),shifted_exponent(std::move(exponent),shift)};
}
AnswerEvaluation verdict(const Block& block, bool correct) {
    return {correct, correct ? block.explanation : block.review_feedback};
}
std::vector<std::string_view> tokens(std::string_view value) {
    std::vector<std::string_view> result;
    while (!(value = trimmed(value)).empty()) {
        const auto end = value.find_first_of(" \t\r\n\f\v");
        result.push_back(value.substr(0, end));
        if (end == value.npos) break;
        value.remove_prefix(end);
    }
    return result;
}
}

std::optional<StatePosition> stable_block_position(const Lesson& lesson, std::string_view identity) {
    for (std::size_t page = 0; page < lesson.pages.size(); ++page)
        for (std::size_t block = 0; block < lesson.pages[page].blocks.size(); ++block)
            if (lesson.pages[page].blocks[block].stable_id == identity) return StatePosition{page,block};
    return {};
}
std::optional<StatePosition> active_block_successor(const Lesson& lesson, std::string_view identity) {
    if (auto active = stable_block_position(lesson,identity)) return active;
    const StateRetirement* retired = nullptr;
    auto candidate = std::string(identity);
    for (std::size_t count = 0; count < lesson.state_layout.retired.size(); ++count) {
        const auto found = std::ranges::find_if(lesson.state_layout.retired,
            [&](const auto& item) { return item.id == candidate; });
        if (found == lesson.state_layout.retired.end()) break;
        if (!retired) retired = &*found;
        candidate = found->next;
        if (auto active = stable_block_position(lesson,candidate)) return active;
        if (candidate.empty()) break;
    }
    if (!retired) return {};
    for (std::size_t page = 0; page < lesson.pages.size(); ++page) {
        if (lesson.pages[page].stable_id != retired->page) continue;
        // A final archived block falls back to the preceding active content.
        if (!lesson.pages[page].blocks.empty()) return StatePosition{page,lesson.pages[page].blocks.size()-1};
        for (auto next = page + 1; next < lesson.pages.size(); ++next)
            if (!lesson.pages[next].blocks.empty()) return StatePosition{next,0};
        for (auto prior = page; prior > 0; --prior)
            if (!lesson.pages[prior-1].blocks.empty()) return StatePosition{prior-1,lesson.pages[prior-1].blocks.size()-1};
        break;
    }
    return {};
}
void validate_reference_relationships(const Lesson& lesson) {
    if (lesson.reference_after.empty()) return;
    if (!lesson.state_layout.version) throw std::invalid_argument("Reference relationships require stable state-layout identities");
    std::vector<std::string> activities, references;
    for (const auto& relation : lesson.reference_after) {
        if (std::ranges::find(activities,relation.activity) != activities.end()) throw std::invalid_argument("Duplicate reference activity");
        activities.push_back(relation.activity);
        const auto target = stable_block_position(lesson,relation.activity);
        if (!target) throw std::invalid_argument("Reference activity does not exist");
        const auto& activity = lesson.pages[target->page].blocks[target->block];
        if (!has_compiler_objective(activity))
            throw std::invalid_argument("Reference activity requires a compiler with an authored objective");
        if (relation.blocks.empty()) throw std::invalid_argument("Reference relationship has no presentation blocks");
        for (const auto& identity : relation.blocks) {
            if (identity == relation.activity || std::ranges::find(references,identity) != references.end())
                throw std::invalid_argument("Duplicate or self-referencing presentation block");
            references.push_back(identity);
            const auto position = stable_block_position(lesson,identity);
            if (!position) throw std::invalid_argument("Reference presentation block does not exist");
            const auto type = lesson.pages[position->page].blocks[position->block].type;
            if (type != BlockType::heading && type != BlockType::paragraph && type != BlockType::note && type != BlockType::code && type != BlockType::image && type != BlockType::simulation && type != BlockType::concept_diagram)
                throw std::invalid_argument("An exercise or editor cannot be hidden as a reference");
            if (position->page < target->page || (position->page == target->page && position->block <= target->block))
                throw std::invalid_argument("A reference must follow its activity in visual order");
        }
    }
}
std::optional<StatePosition> reference_activity(const Lesson& lesson, const Block& reference) {
    for (const auto& relation : lesson.reference_after)
        if (std::ranges::find(relation.blocks,reference.stable_id) != relation.blocks.end())
            return stable_block_position(lesson,relation.activity);
    return {};
}
void validate_activity_relationships(const Lesson& lesson) {
    if (lesson.activity_after.empty()) return;
    if (!lesson.state_layout.version) throw std::invalid_argument("Activity relationships require stable state-layout identities");
    std::vector<std::string> activities;
    for (const auto& relation : lesson.activity_after) {
        if (std::ranges::find(activities,relation.activity) != activities.end())
            throw std::invalid_argument("Duplicate dependent activity");
        activities.push_back(relation.activity);
        const auto target = stable_block_position(lesson,relation.activity);
        if (!target) throw std::invalid_argument("Dependent activity does not exist");
        const auto type = lesson.pages[target->page].blocks[target->block].type;
        if (type != BlockType::cpp_compiler && !puzzle_type(type))
            throw std::invalid_argument("Dependent activity requires a compiler or puzzle");
        if (relation.prerequisites.empty()) throw std::invalid_argument("Activity relationship has no prerequisites");
        std::vector<std::string> prerequisites;
        for (const auto& identity : relation.prerequisites) {
            if (identity == relation.activity || std::ranges::find(prerequisites,identity) != prerequisites.end())
                throw std::invalid_argument("Duplicate or self-referencing activity prerequisite");
            prerequisites.push_back(identity);
            const auto position = stable_block_position(lesson,identity);
            if (!position) throw std::invalid_argument("Activity prerequisite does not exist");
            const auto& activity = lesson.pages[position->page].blocks[position->block];
            if (!has_compiler_objective(activity))
                throw std::invalid_argument("Activity prerequisite requires a compiler with an authored objective");
            if (position->page > target->page || (position->page == target->page && position->block >= target->block))
                throw std::invalid_argument("An activity prerequisite must precede its dependent activity in visual order");
        }
    }
}
std::vector<StatePosition> activity_prerequisites(const Lesson& lesson, const Block& activity) {
    std::vector<StatePosition> result;
    for (const auto& relation : lesson.activity_after) {
        if (relation.activity != activity.stable_id) continue;
        for (const auto& identity : relation.prerequisites) {
            const auto position = stable_block_position(lesson,identity);
            if (!position) throw std::invalid_argument("Activity prerequisite does not exist");
            result.push_back(*position);
        }
        break;
    }
    return result;
}
bool compiler_is_puzzle_prerequisite(const Lesson& lesson, const Block& compiler) {
    if (!has_compiler_objective(compiler) || lesson.activity_after.empty()) return false;
    std::map<std::string,BlockType> types;
    for (const auto& page : lesson.pages) for (const auto& block : page.blocks) types.emplace(block.stable_id,block.type);
    std::map<std::string,std::vector<std::string_view>> successors;
    for (const auto& relation : lesson.activity_after) for (const auto& prerequisite : relation.prerequisites)
        successors[prerequisite].push_back(relation.activity);
    std::vector<std::string_view> pending{compiler.stable_id};
    std::set<std::string_view> visited;
    while (!pending.empty()) {
        const auto identity = pending.back(); pending.pop_back();
        if (!visited.insert(identity).second) continue;
        const auto descendants = successors.find(std::string(identity));
        if (descendants == successors.end()) continue;
        for (const auto target : descendants->second) {
            const auto found = types.find(std::string(target));
            if (found == types.end()) continue;
            if (puzzle_type(found->second)) return true;
            if (found->second == BlockType::cpp_compiler) pending.push_back(target);
        }
    }
    return false;
}
Block compiler_case_order_previous_block(
        const Block& owner,const CompilerCaseOrderRevision& revision) {
    if(owner.type!=BlockType::cpp_compiler||!owner.output_check||
            owner.stable_id!=revision.id)
        throw std::invalid_argument("A compiler case predecessor belongs to its output-check owner");
    auto previous=owner;
    previous.raw_json=revision.raw_json;
    previous.initial_code=revision.previous_initial_code;
    previous.project_files=revision.previous_project_files;
    // Keep independent root prerequisites. A source-bound graph retains the
    // same authored contract with hashes derived from this exact predecessor.
    if(revision.previous_cmake_graph_check)
        previous.cmake_graph_check=revision.previous_cmake_graph_check;
    previous.output_check->input_comparison=revision.previous_output_check.input_comparison;
    previous.output_check->cases=revision.previous_output_check.cases;
    previous.source_format_original_initial_code=revision.previous_source_format_initial_code;
    previous.source_format_original_project_files=revision.previous_source_format_project_files;
    previous.text_semantics=revision.previous_case_text_semantics;
    previous.compiler_client_epoch=revision.previous_client_epoch;
    previous.compiler_case_order_revisions.clear();
    previous.compiler_case_revisions.clear();
    return previous;
}
Block compiler_case_revision_previous_block(
        const Block& owner,const CompilerCaseRevision& revision) {
    if(owner.type!=BlockType::cpp_compiler||!owner.output_check||
            owner.stable_id!=revision.id)
        throw std::invalid_argument("A compiler case predecessor belongs to its output-check owner");
    auto previous=owner;
    previous.raw_json=revision.raw_json;
    previous.initial_code=revision.previous_initial_code;
    previous.project_files=revision.previous_project_files;
    if(revision.previous_cmake_graph_check)
        previous.cmake_graph_check=revision.previous_cmake_graph_check;
    if(revision.preserves_root_output_check) {
        if(!revision.client_revision||!revision.client_revision->cmake_recipe)
            throw std::invalid_argument("Only a CMake recipe revision can preserve a root output contract");
    } else {
        previous.output_check->input_comparison=revision.previous_output_check.input_comparison;
        previous.output_check->cases=revision.previous_output_check.cases;
    }
    previous.source_format_original_initial_code=revision.previous_source_format_initial_code;
    previous.source_format_original_project_files=revision.previous_source_format_project_files;
    previous.text_semantics=revision.previous_case_text_semantics;
    previous.compiler_client_epoch=revision.previous_client_epoch;
    previous.compiler_case_order_revisions.clear();
    previous.compiler_case_revisions.clear();
    return previous;
}
Block compiler_case_revision_after_block(
        const Block& owner,const CompilerCaseRevision& revision) {
    if(revision.client_revision) {
        if(revision.record_sha256.empty()||revision.revised_client_epoch!=revision.record_sha256||
           revision.revised_client_epoch==revision.previous_client_epoch)
            throw std::invalid_argument("A client-source revision requires its own authenticated epoch");
    } else if(revision.revised_client_epoch!=revision.previous_client_epoch) {
        throw std::invalid_argument("A case-only revision cannot change its client-source epoch");
    }
    auto revised=compiler_case_revision_previous_block(owner,revision);
    revised.raw_json=revision.after_raw_json;
    if(!revision.preserves_root_output_check) {
        revised.output_check->input_comparison=revision.revised_output_check.input_comparison;
        revised.output_check->cases=revision.revised_output_check.cases;
    }
    revised.text_semantics=revision.revised_case_text_semantics;
    revised.compiler_client_epoch=revision.revised_client_epoch;
    if(revision.client_revision) {
        const auto& client=*revision.client_revision;
        revised.initial_code=client.revised_initial_code;
        revised.project_files=client.revised_project_files;
        revised.source_format_original_initial_code=client.revised_source_format_initial_code;
        revised.source_format_original_project_files=client.revised_source_format_project_files;
    }
    // An unavailable historical derivation preserves the current stronger
    // requirement; it must never degrade a new graph objective to stdout.
    revised.cmake_graph_check=revision.revised_cmake_graph_check
        ?revision.revised_cmake_graph_check:owner.cmake_graph_check;
    return revised;
}
std::string reference_objective_frame(const Lesson& lesson, const Block& activity) {
    if (!has_compiler_objective(activity))
        throw std::invalid_argument("Only an authored compiler objective can unlock a reference");
    std::string result = "reference-objective-v1/";
    const auto token = [&](std::string_view text) { result += std::to_string(text.size()) + ':'; result += text; };
    token(lesson.id); token(lesson.locale); token(activity.stable_id);
    token(activity.address.addition_namespace);
    token(std::to_string(activity.address.page)); token(std::to_string(activity.address.block));
    token(activity.source_format_original_initial_code.value_or(activity.initial_code)); token(activity.language);
    if (activity.compile_check) {
        token("compile-check-v1"); token(activity.compile_check->diagnostic);
        if(const auto& goal=activity.compile_check->project) {
            token(goal->source); token(goal->symbol); token(goal->actual); token(goal->expected);
            if(!goal->header.empty()||!goal->declaration.empty()||!goal->symbols.empty()){
                token("diagnostic-cause-v1");
                token(goal->header); token(goal->declaration);
                token(std::to_string(goal->symbols.size()));
                for(const auto& symbol:goal->symbols)token(symbol);
            }
        }
        if(!activity.project_files.empty()) {
            token("compile-check-project-v1");
            const auto& files=activity.source_format_original_project_files.value_or(activity.project_files);
            token(cpp_project_frame(files,activity.source_files,activity.cmake));
        }
        return result;
    }
    // Keep historical single-file identities byte-for-byte compatible. A
    // project objective additionally owns all authored files and build inputs.
    if(!activity.project_files.empty()){
        token("cpp-project-v1");
        const auto& files=activity.source_format_original_project_files.value_or(activity.project_files);
        token(cpp_project_frame(files,activity.source_files,activity.cmake));
    }
    // A client may later return to identical bytes or retain an old complete
    // case as an optional trial. Neither situation carries an execution into
    // a different authenticated source epoch. Formatting within that epoch
    // continues to use its original source above.
    if(!activity.compiler_client_epoch.empty()) {
        token("compiler-client-epoch-v1");token(activity.compiler_client_epoch);
    }
    token(activity.output_check->input_comparison == TextComparison::tokens ? "tokens" : "exact");
    if(activity.output_check->rejection_operation)
        token(*activity.output_check->rejection_operation==RejectionOperation::boxes
            ? "semantic-rejection-boxes-v1" : "semantic-rejection-balances-v1");
    if(activity.output_check->observation_report)
        token(*activity.output_check->observation_report==ReportMode::complete
            ? "observation-complete-v1" : "observation-differences-v1");
    if(activity.output_check->assertion_check)
        token(*activity.output_check->assertion_check==AssertionMode::enabled_abort
            ? "windows-msvc-assertion-abort-v2"
            : *activity.output_check->assertion_check==AssertionMode::disabled
                ? "windows-msvc-assertion-suppressed-v2" : "windows-msvc-assertion-repair-v2");
    const bool forbidden_arithmetic=activity.local_int_check&&std::ranges::any_of(
        activity.local_int_check->probes,[](const auto& probe) {
            return probe.forbid_arithmetic;
        });
    const bool joint_local_int=activity.local_int_check&&std::ranges::any_of(
        activity.local_int_check->probes,[](const auto& probe) {
            return !probe.additional_replacements.empty();
        });
    if(joint_local_int||forbidden_arithmetic) {
        // Existing scalar plans keep their exact objective and receipt keys.
        // Joint and guarded plans each own their complete contract, including
        // ordinary probes, in a separate epoch without moving the saved draft.
        token(forbidden_arithmetic?"local-int-forbid-arithmetic-probes-v1":
            "local-int-joint-probes-v1");
        token(std::to_string(activity.local_int_check->probes.size()));
        for(const auto& probe:activity.local_int_check->probes) {
            if(forbidden_arithmetic)token(probe.forbid_arithmetic?"forbid-arithmetic":"ordinary-arithmetic");
            token(probe.variable);token(std::to_string(probe.replacement));
            token(probe.value_type==CppLocalValueType::integer?"int":
                probe.value_type==CppLocalValueType::character?"char":"bool");
            token(probe.after_update?"after-update":"after-initialization");
            token(probe.expected_increase?"exact-increase":"no-exact-increase");
            if(probe.expected_increase)token(std::to_string(*probe.expected_increase));
            token(std::to_string(probe.additional_replacements.size()));
            for(const auto& replacement:probe.additional_replacements) {
                token(replacement.variable);token(std::to_string(replacement.replacement));
            }
            token(std::to_string(probe.expected_stdout.size()));
            for(const auto& output:probe.expected_stdout)token(output);
        }
    }
    // An authored source prerequisite changes the objective, not the stable
    // student identity. Old stdout-only receipts must never grant it.
    if(activity.named_rule_source_check) {
        const auto& contract=*activity.named_rule_source_check;
        token("named-rule-source-v1");token(contract.path);
        token(std::to_string(contract.requirements.size()));
        for(const auto& rule:contract.requirements) {
            token(rule.function);token(std::to_string(rule.value));
            token(std::to_string(rule.min_uses));
            token(std::to_string(rule.purpose_words.size()));
            for(const auto& word:rule.purpose_words)token(word);
        }
        token(std::to_string(contract.editable_paths.size()));
        for(const auto& file:contract.editable_paths)token(file);
        token(std::to_string(contract.comment_only_paths.size()));
        for(const auto& path:contract.comment_only_paths)token(path);
        // Body preservation is explicitly authored. Its absence must retain
        // the exact legacy objective; IDs and draft coordinates do not change.
        if(!contract.editable_bodies.empty()) {
            token("named-rule-editable-bodies-v1");
            token(std::to_string(contract.editable_bodies.size()));
            for(const auto& signature:contract.editable_bodies)token(signature);
        }
        if(contract.execution_probe) {
            // The final-witness proof replaces the old exit-code-only
            // accreditation. Receipts from that weaker probe cannot silently
            // satisfy the updated objective; draft coordinates stay stable.
            token(contract.path.empty()?"independent-single-file-probe-v2":
                "independent-cmake-probe-v2");
            token(contract.execution_probe->harness_path);
            token(contract.execution_probe->header);
            token(std::to_string(contract.execution_probe->cases.size()));
            for(const auto& item:contract.execution_probe->cases) {
                token(item.function);token(std::to_string(item.input));
                token(std::to_string(item.expected));
            }
            // Absence adds no bytes to the legacy objective. The explicit
            // battery requirement creates a new receipt scope while keeping
            // the same owner, drafts and historical achievements.
            if(contract.execution_probe->battery_check)
                token(named_rule_battery_spec_frame(
                    *contract.execution_probe->battery_check));
            // Varying an authored agreement is a separate proof from using
            // its original value. Preserve every historical frame when this
            // optional requirement is absent.
            if(contract.execution_probe->constant_variations)
                token(named_rule_constant_variation_spec_frame(
                    *contract.execution_probe->constant_variations));
        }
    }
    if(activity.open_battery_probe) {
        // A new, root-authenticated mutation objective must never inherit
        // an older successful stdout receipt from this stable CMake editor.
        const auto& spec=*activity.open_battery_probe;
        token(open_battery_objective_version);
        token(spec.library_path);token(spec.test_path);
        token(spec.function_name);token(spec.comparison_name);
        token(spec.test_target);
        token(std::to_string(spec.original_cases.size()));
        for(const auto& item:spec.original_cases) {
            token(std::to_string(item.value));token(std::to_string(item.lower));
            token(std::to_string(item.upper));token(std::to_string(item.initial));
        }
        // Case identity belongs to this authenticated objective. A receipt
        // for the same tuples with different numbers must remain historical.
        token("open-battery-case-numbers-v1");
        token(std::to_string(spec.original_case_numbers.size()));
        for(const int number:spec.original_case_numbers)
            token(std::to_string(number));
    }
    if(activity.boolean_battery_probe) {
        const auto& spec=*activity.boolean_battery_probe;
        token(boolean_battery_objective_version);
        token(spec.function_name);
        const auto definition=code_format::cpp_tokens(spec.protected_definition);
        if(!definition)throw std::invalid_argument("Invalid protected battery function");
        for(const auto& part:*definition)
            if(!part.starts_with("comment:"))token(part);
        token(spec.published_result==BooleanBatteryPublishedResult::success
            ? "success" : "failure");
        token(std::to_string(spec.cases.size()));
        for(const auto& item:spec.cases) {
            token(std::to_string(item.first));token(std::to_string(item.second));
            token(item.expected ? "true" : "false");
        }
    }
    if(activity.reduction_probe) {
        // The new reduction objective keeps its historical editor address,
        // but needs evidence bound to this preserved source and call history.
        token(reduction_spec_frame(*activity.reduction_probe));
    }
    if(activity.integer_battery_probe) {
        // The original editor and its storage address stay unchanged, while
        // the complete case table and any earlier client observation belong
        // to this independently authenticated objective.
        token(integer_battery_spec_frame(*activity.integer_battery_probe));
    }
    if(activity.adjustment_project_probe) {
        // Root authoring introduces a complete new objective without moving
        // its saved draft or promoting any older successful execution.
        token(adjustment_project_spec_frame(*activity.adjustment_project_probe));
    }
    if(activity.cmake_graph_check) {
        const auto& graph=*activity.cmake_graph_check;
        token("cmake-generated-graph-v1");
        token(graph.project_name);
        // Preserve the original seal for older graph declarations. Only a
        // newly authored minimum requirement adds a new objective frame.
        if(!graph.minimum_cmake_version.empty()) {
            token("minimum-cmake-version-v1");
            token(graph.minimum_cmake_version);
        }
        if(graph.minimum_cmake_version_at_least)
            token("minimum-cmake-version-at-least-v1");
        token(std::to_string(graph.targets.size()));
        for(const auto& target:graph.targets) {
            token(target.name);token(target.type);
            token(target.exact_sources?"exact-sources":"required-sources");
            token(std::to_string(target.sources.size()));
            for(const auto& path:target.sources)token(path);
            token(std::to_string(target.links_to.size()));
            for(const auto& name:target.links_to)token(name);
            if(target.require_explicit_cxx20)token("authored-cxx20-v1");
            if(target.require_explicit_extensions_off)
                token("authored-extensions-off-v1");
            if(target.require_explicit_msvc_warnings)
                token("authored-msvc-warnings-v1");
            if(!target.authored_compile_options.empty()) {
                token("cmake-authored-compiler-options-v1");
                token(std::to_string(target.authored_compile_options.size()));
                for(const auto& option:target.authored_compile_options)
                    token(option);
            }
            if(!target.source_directory.empty()) {
                token("cmake-generated-source-directory-v1");
                token(target.source_directory);
            }
            if(!target.public_include_roots.empty()||
               !target.private_include_roots.empty()) {
                token("cmake-public-private-includes-v1");
                token(std::to_string(target.public_include_roots.size()));
                for(const auto& root:target.public_include_roots)token(root);
                token(std::to_string(target.private_include_roots.size()));
                for(const auto& root:target.private_include_roots)token(root);
            }
        }
        if(!graph.configure_message_order.empty()) {
            token("cmake-authored-message-order-v1");
            token(std::to_string(graph.configure_message_order.size()));
            for(const auto& [path,status]:graph.configure_message_order) {
                token(path);token(status);
            }
        }
        if(graph.target_list) {
            token("cmake-executed-target-list-v1");
            token(graph.target_list->require_append?"must-append":"set-list");
            token(std::to_string(graph.target_list->targets.size()));
            for(const auto& name:graph.target_list->targets)token(name);
        }
        if(!graph.source_integrity.empty()) {
            token("cmake-source-integrity-v1");
            token(std::to_string(graph.source_integrity.size()));
            for(const auto& [path,digest]:graph.source_integrity) {
                token(path);token(digest);
            }
        }
        if(graph.expression_repair)
            token(cpp_expression_repair_frame(*graph.expression_repair));
        if(graph.initial_observation)
            token(cmake_initial_observation_frame(*graph.initial_observation));
        if(graph.option_selection) {
            token("cmake-option-default-off-v1");
            token(graph.option_selection->name);
            token(graph.option_selection->library_target);
            token(graph.option_selection->disabled_source);
            token(graph.option_selection->disabled_stdout);
        }
    }
    result += std::to_string(activity.output_check->cases.size()) + '[';
    for (const auto& item : activity.output_check->cases) {
        token(item.standard_input); token(item.executable.value_or(""));
        bool equivalent_crt=false;
        if(activity.crt_output_original&&lesson.locale=="es"
            &&reviewed_source_owner(lesson,activity,
                "cpp_fundamentals__archivos_y_programa_completo__clasificar_caracteres_y_normalizar_una_copia",
                "block_0005_0004")&&activity.output_check->cases.size()==1
            &&item.outputs.size()==2&&item.outputs.front()==*activity.crt_output_original){
            std::string expanded;
            for(const char value:*activity.crt_output_original){if(value=='\n')expanded+='\r';expanded+=value;}
            equivalent_crt=item.outputs.back()==expanded;
        }
        result += std::to_string(equivalent_crt?1:item.outputs.size()) + '[';
        for(std::size_t index=0;index<(equivalent_crt?1:item.outputs.size());++index)token(item.outputs[index]);
        result += ']';
        if(item.balance_three_pairs)token("semantic-balance-three-pairs-v1");
        // Keep stdout-only proof identities byte-for-byte compatible, while a
        // newly authored stderr objective always requires fresh native proof.
        if (item.standard_error == StandardErrorExpectation::non_blank) token("standard-error/nonBlank/v1");
        // New exact stderr proof never inherits a previous stdout-only receipt.
        if (item.standard_error_exact) { token("standard-error/exact/v1"); token(*item.standard_error_exact); }
        // A normal nonzero termination is a new objective, never an inherited
        // stdout-only proof. Omitted/explicit zero keeps every old byte intact.
        if (item.exit_code != 0) { token("process-exit-code/v1"); token(std::to_string(item.exit_code)); }
    }
    result += ']';
    return result;
}

std::string_view math_evaluation_source(const Block& block) {
    return block.math_evaluation_raw_json.empty() ? std::string_view(block.raw_json)
        : std::string_view(block.math_evaluation_raw_json);
}

std::string exercise_key(const Lesson& lesson, const Block& block) {
    const auto& address = block.address;
    return "exercise_" + lesson.id + (address.addition_namespace.empty() ? "" : "_state_v2_" + address.addition_namespace) +
        "_page_" + std::to_string(address.page) + "_block_" + std::to_string(address.block);
}
std::string draft_key(std::string_view route_id, const Lesson& lesson, const Block& block) {
    const auto& address = block.address;
    return std::string(route_id) + "/" + lesson.id + "/" +
        (address.addition_namespace.empty() ? "" : "state-layout-v2/" + address.addition_namespace + "/") +
        std::to_string(address.page) + "/" + std::to_string(address.block);
}
std::size_t storage_page(const Lesson& lesson, std::size_t page) {
    const auto& layout = lesson.state_layout;
    if (page >= lesson.pages.size()) throw std::out_of_range("Unknown display page");
    if (!layout.version) return page;
    const auto id = layout.current.at(page).id;
    for (std::size_t i = 0; i < layout.origin.size(); ++i) if (layout.origin[i].id == id) return i;
    throw std::logic_error("Missing state page");
}
std::size_t display_page(const Lesson& lesson, std::size_t page) {
    const auto& layout = lesson.state_layout;
    if (!layout.version) return std::min(page, lesson.pages.size() - 1);
    auto id = layout.origin.at(std::min(page, layout.origin.size() - 1)).id;
    // IDs cannot be resurrected. Each edge is chronological and leads to a live page.
    while(layout.page_successors.contains(id))id=layout.page_successors.at(id);
    for (std::size_t i = 0; i < layout.current.size(); ++i) if (layout.current[i].id == id) return i;
    throw std::logic_error("Missing state page");
}
std::string normalize_cpp_answer(std::string_view text) {
    std::string result;
    bool pending_space = false;
    std::size_t index = 0, comment_end = 0;
    while (index < text.size()) {
        if (whitespace(text[index])) { pending_space = true; ++index; continue; }
        if (pending_space && !result.empty()) result += ' ';
        pending_space = false;
        if (index >= comment_end) {
            if (text.substr(index).starts_with("//")) {
                const auto end = text.find('\n', index + 2); comment_end = end == text.npos ? text.size() : end;
            } else if (text.substr(index).starts_with("/*")) {
                const auto end = text.find("*/", index + 2); comment_end = end == text.npos ? text.size() : end + 2;
            } else {
                const auto end = token_end(text, index);
                result.append(text.substr(index, end - index)); index = end; continue;
            }
        }
        result += text[index++];
    }
    return result;
}
AnswerEvaluation evaluate_text_answer(const Block& block, std::string_view answer) {
    if (block.type != BlockType::output_prediction && block.type != BlockType::fill_code)
        throw std::invalid_argument("Block has no text answer contract");
    if (block.type == BlockType::fill_code && block.answer_comparison == AnswerComparison::cpp_decimal_literal_value) {
        if (block.answers.empty()) throw std::invalid_argument("Missing canonical decimal literals");
        const auto expected = decimal_literal(block.answers.front());
        if (!expected) throw std::invalid_argument("Accepted answer must be a decimal int/double literal");
        for (const auto& candidate : block.answers)
            if (decimal_literal(candidate) != expected) throw std::invalid_argument("Accepted decimal literals must have the same exact value");
        return verdict(block,decimal_literal(answer) == expected);
    }
    const auto holes = block.type == BlockType::fill_code ? literal_holes(block.code,"___") : std::vector<bool>{};
    const bool literal_hole = std::ranges::any_of(holes,[](bool literal) { return literal; });
    const bool multiline_exact_output = block.type == BlockType::output_prediction &&
        block.output_comparison == TextComparison::exact && !uses_single_line_answer(block);
    const auto normalize = [&](std::string_view value) -> std::string {
        if (multiline_exact_output) return prediction_output_lines(value);
        if (block.type == BlockType::output_prediction)
            return std::string(block.output_comparison == TextComparison::exact ? value : trimmed(value));
        return literal_hole ? std::string(value) : normalize_cpp_answer(value);
    };
    const auto actual = normalize(answer);
    const auto correct = std::ranges::any_of(block.answers, [&](const auto& candidate) {
        auto expected = normalize(candidate);
        if (!multiline_exact_output) return expected == actual;
        // The authored final terminator is optional in a multiline answer.
        // Derive its payload once: trimming both sides would lose the valid
        // no-terminator form when an authored blank final line is significant.
        if (!expected.empty() && expected.back() == '\n') expected.pop_back();
        return actual == expected || (!actual.empty() && actual.back() == '\n' &&
            std::string_view(actual).substr(0,actual.size() - 1) == expected);
    });
    return verdict(block, correct);
}
std::string incorrect_feedback(const Block& block,std::optional<std::size_t> selected) {
    if(block.type==BlockType::multiple_choice&&selected&&*selected<block.review_feedback_options.size())
        return block.review_feedback_options[*selected];
    return block.review_feedback;
}
AnswerEvaluation evaluate_choice(const Block& block, std::size_t option) {
    if (block.type != BlockType::multiple_choice || !block.correct_index || option >= block.options.size())
        throw std::invalid_argument("Invalid choice answer");
    const bool correct=option==*block.correct_index;
    return {correct,correct?block.explanation:incorrect_feedback(block,option)};
}
AnswerEvaluation evaluate_order(const Block& block, std::span<const std::size_t> order) {
    if (block.type != BlockType::order_code) throw std::invalid_argument("Invalid order answer");
    if (order.size() != block.fragments.size() || block.correct_order.size() != block.fragments.size()) return verdict(block, false);
    auto seen = std::vector<bool>(order.size());
    for (const auto index : order) {
        if (index >= order.size() || seen[index]) return verdict(block, false);
        seen[index] = true;
    }
    // Every physical card must occur once. A reviewed group exchanges its
    // canonical text slots only; text-identical cards remain interchangeable
    // even when one physical index lies outside that group. Compare text bags
    // in those slots rather than inferring C++ semantics or normalizing source.
    const auto ungrouped = order.size();
    std::vector<std::size_t> groups(order.size(),ungrouped);
    std::vector<std::multiset<std::string_view>> expected_groups(block.order_equivalence_groups.size()), actual_groups(expected_groups.size());
    for (std::size_t group=0;group<block.order_equivalence_groups.size();++group) {
        const auto& members=block.order_equivalence_groups[group];
        if(members.size()<2)return verdict(block,false);
        for(const auto index:members) {
            if(index>=order.size()||groups[index]!=ungrouped)return verdict(block,false);
            groups[index]=group;expected_groups[group].insert(block.fragments[index]);
        }
    }
    std::fill(seen.begin(), seen.end(), false);
    for (std::size_t i = 0; i < order.size(); ++i) {
        const auto expected = block.correct_order[i];
        if (expected >= order.size() || seen[expected]) return verdict(block, false);
        seen[expected] = true;
        if(groups[expected]!=ungrouped)actual_groups[groups[expected]].insert(block.fragments[order[i]]);
        else if (block.fragments[order[i]] != block.fragments[expected]) return verdict(block, false);
    }
    if(actual_groups!=expected_groups)return verdict(block,false);
    return verdict(block, true);
}
std::string order_representation_frame(const Block& block) {
    if (block.type != BlockType::order_code) throw std::invalid_argument("Invalid order representation");
    // The current cards show the improved source, but an authenticated
    // formatting-only revision must retain the original answer representation.
    const auto& fragments=block.source_format_original_fragments.value_or(block.fragments);
    std::string result = "order-representation-v1/" + std::to_string(fragments.size()) + '[';
    for (const auto& fragment : fragments) result += std::to_string(fragment.size()) + ':' + fragment;
    result += "]/" + std::to_string(block.correct_order.size()) + '[';
    for (const auto index : block.correct_order) result += std::to_string(index) + ';';
    result += ']';
    return result;
}
std::string choice_representation_frame(const Block& block) {
    if(block.type!=BlockType::multiple_choice||!block.correct_index||*block.correct_index>=block.options.size())
        throw std::invalid_argument("Invalid choice representation");
    std::string result="choice-options-v1/"+std::to_string(block.options.size())+'[';
    for(const auto& option:block.options)result+=std::to_string(option.size())+':'+option;
    return result+"]/"+std::to_string(*block.correct_index);
}
AnswerEvaluation evaluate_hole_answers(const Block& block,std::span<const std::string> answers) {
    if (block.type != BlockType::inline_fill_code) throw std::invalid_argument("Invalid inline fill answer");
    const auto holes = literal_holes(block.code_template,"[]");
    if (holes.size() != block.answers.size() || (!block.answer_alternatives.empty() && block.answer_alternatives.size() != holes.size()))
        throw std::invalid_argument("Invalid inline fill configuration");
    if (answers.size() != holes.size()) return verdict(block,false);
    for (std::size_t index = 0; index < holes.size(); ++index) {
        const auto normalize = [&](std::string_view value) { return holes[index] ? std::string(value) : normalize_cpp_answer(value); };
        const auto actual = normalize(answers[index]);
        if (block.answer_alternatives.empty()) {
            if (actual != normalize(block.answers[index])) return verdict(block,false);
        } else {
            const auto& accepted = block.answer_alternatives[index];
            if (accepted.empty() || accepted.front() != block.answers[index]) throw std::invalid_argument("Canonical inline answer must remain first");
            if (!std::ranges::any_of(accepted,[&](const auto& value) { return normalize(value) == actual; })) return verdict(block,false);
        }
    }
    return verdict(block,true);
}
AnswerEvaluation evaluate_drag_answers(const Block& block,std::span<const std::size_t> choices) {
    if (block.type != BlockType::drag_fill_code) throw std::invalid_argument("Invalid drag fill answer");
    if (choices.size() != block.correct_order.size()) return verdict(block,false);
    std::vector<std::size_t> used;
    for (std::size_t index = 0; index < choices.size(); ++index) {
        if (block.correct_order[index] >= block.choices.size()) throw std::invalid_argument("Invalid canonical drag choice");
        if (choices[index] >= block.choices.size() || std::ranges::find(used,choices[index]) != used.end() ||
            block.choices[choices[index]] != block.choices[block.correct_order[index]]) return verdict(block,false);
        used.push_back(choices[index]);
    }
    return verdict(block,true);
}
bool uses_single_line_answer(const Block& block) {
    return !block.answers.empty() && std::ranges::all_of(block.answers, [](const auto& text) { return text.find_first_of("\r\n") == text.npos; });
}
OutputEvaluation evaluate_output_check(const OutputCheck& check, const FreshExecution& execution, std::uint64_t current_revision) {
    if(check.adjustment_project_check) {
        if(execution.source_revision!=current_revision||
           !execution.compilation_succeeded||check.cases.size()!=1||
           check.input_comparison!=TextComparison::exact)return {};
        const auto& selected=check.cases.front();
        if(!selected.standard_input.empty()||
           selected.standard_input!=execution.standard_input||
           !selected.executable||selected.executable!=execution.executable)return {};
        const bool exit_correct=execution.execution_completed&&execution.exit_code==0;
        const bool proved=execution.adjustment_project_probe_correct&&
            execution.cmake_graph_correct;
        const bool correct=proved&&exit_correct;
        const auto feedback=correct?selected.explanation:
            !execution.adjustment_project_probe_feedback.empty()
                ?execution.adjustment_project_probe_feedback:
                "El proyecto todavía no acredita el componente, el cliente y la batería de esta revisión.";
        return {correct?OutputVerdict::correct:OutputVerdict::incorrect,
            feedback,proved,proved,exit_correct};
    }
    if(check.integer_battery_check) {
        if(execution.source_revision!=current_revision||
           !execution.compilation_succeeded||!execution.integer_battery_exit_code||
           check.cases.size()!=1||check.input_comparison!=TextComparison::exact)
            return {};
        const auto& selected=check.cases.front();
        if(selected.standard_input!=execution.standard_input||
           !selected.executable||selected.executable!=execution.executable)
            return {};
        const auto actual_exit=*execution.integer_battery_exit_code;
        const bool exit_correct=execution.execution_completed&&
            (selected.exit_code==0?actual_exit==0:
                check.integer_battery_failure_exit_code
                    ?actual_exit==*check.integer_battery_failure_exit_code:actual_exit!=0);
        const bool proved=execution.integer_battery_probe_correct;
        const bool correct=proved&&exit_correct;
        const auto feedback=correct?selected.explanation:
            !execution.integer_battery_probe_feedback.empty()?execution.integer_battery_probe_feedback:
                "La batería todavía no acredita cada comparación y su diagnóstico.";
        return {correct?OutputVerdict::correct:OutputVerdict::incorrect,
            feedback,proved,proved,exit_correct};
    }
    if(check.reduction_check) {
        if(execution.source_revision!=current_revision||
           !execution.compilation_succeeded||check.cases.size()!=1||
           check.input_comparison!=TextComparison::exact)return {};
        const auto& selected=check.cases.front();
        if(selected.standard_input!=execution.standard_input||
           (selected.executable&&selected.executable!=execution.executable))return {};
        const bool exit_correct=execution.execution_completed&&execution.exit_code==0;
        const bool proved=execution.reduction_probe_correct;
        const bool correct=proved&&exit_correct;
        const auto feedback=correct?selected.explanation:
            !execution.reduction_probe_feedback.empty()?execution.reduction_probe_feedback:
                "La reducción todavía no acredita la reproducción calculada del fallo.";
        return {correct?OutputVerdict::correct:OutputVerdict::incorrect,
            feedback,proved,proved,exit_correct};
    }
    if(check.boolean_battery_result) {
        // Only the authenticated mutation evidence can certify this open
        // objective. A normal Win32 return is a DWORD, not an 8-bit status.
        // Keep the historical output/diagnostic contracts below unchanged.
        if(execution.source_revision!=current_revision||
           !execution.compilation_succeeded||!execution.boolean_battery_exit_code||
           check.cases.size()!=1||check.input_comparison!=TextComparison::exact)
            return {};
        const auto& selected=check.cases.front();
        if(selected.standard_input!=execution.standard_input||
           (selected.executable&&selected.executable!=execution.executable))
            return {};
        const bool expected_success=
            *check.boolean_battery_result==BooleanBatteryPublishedResult::success;
        const bool exit_correct=(*execution.boolean_battery_exit_code==0)==expected_success;
        const bool proved=execution.boolean_battery_probe_correct;
        const bool correct=proved&&exit_correct;
        const auto feedback=correct ? selected.explanation
            : !execution.boolean_battery_probe_feedback.empty()
                ? execution.boolean_battery_probe_feedback
                : "La batería todavía no acredita todas las comparaciones solicitadas.";
        return {correct?OutputVerdict::correct:OutputVerdict::incorrect,
            feedback,proved,proved,exit_correct};
    }
    // An authenticated native assert can terminate by Windows fast-fail
    // (0xC0000409). No ordinary output objective may accept that process
    // status; this unique opt-in proof is checked independently below.
    const bool proven_abort=check.assertion_check==AssertionMode::enabled_abort&&
        execution.assertion_abort_verified;
    if (execution.source_revision != current_revision || !execution.compilation_succeeded ||
        (!execution.execution_succeeded && !execution.execution_completed) ||
        (!proven_abort&&(execution.exit_code < 0 || execution.exit_code > 255)) ||
        (!proven_abort&&execution.exit_code!=0&&!execution.execution_completed))
        return {};
    const OutputCase* selected = nullptr;
    for (const auto& item : check.cases) {
        const bool input_matches = item.balance_three_pairs
            ? check.rejection_operation==RejectionOperation::balance
                &&balance_three_pair_variation(execution.standard_input).has_value()
            : check.input_comparison == TextComparison::tokens
                ? tokens(item.standard_input) == tokens(execution.standard_input)
                : item.standard_input == execution.standard_input;
        if (input_matches && (!item.executable || item.executable == execution.executable)) {
            if (selected) throw std::logic_error("Ambiguous output check cases");
            selected = &item;
        }
    }
    if (!selected) return {};
    const auto selected_path="/outputCheck/cases/"+std::to_string(static_cast<std::size_t>(selected-check.cases.data()));
    const bool verify_abort=check.assertion_check==AssertionMode::enabled_abort;
    if (selected->exit_code < 0 || selected->exit_code > 255 ||
        (selected->exit_code == 0 && execution.exit_code != 0 && !verify_abort)) return {};
    const auto equivalent_stdout=[](std::string_view expected,std::string_view actual) {
        if(expected==actual)return true;
        if(expected.find('\r')!=expected.npos||expected.find('\n')==expected.npos)return false;
        std::string native;native.reserve(expected.size());
        for(const auto value:expected){if(value=='\n')native+='\r';native+=value;}
        return native==actual;
    };
    const auto expected = check.rejection_operation
        ? selected->balance_three_pairs
            ? balance_three_pair_variation(execution.standard_input)
            : rejection_expected_for_input(*check.rejection_operation,execution.standard_input)
        : std::optional<RejectionExpected>{};
    if(check.rejection_operation&&!expected)return {};
    const auto report_expected = check.observation_report
        ? expected_observation_report(*check.observation_report,execution.standard_input)
        : std::optional<ReportExpectation>{};
    if(check.observation_report&&!report_expected)return {};
    const bool stdout_correct = (check.open_battery_check
        ? execution.open_battery_probe_correct
        : (selected->balance_three_pairs ||
           std::ranges::any_of(selected->outputs,[&](const auto& candidate) {
               return check.assertion_check
                   ?assertion_native_lines(candidate,execution.standard_output)
                   :candidate==execution.standard_output;
           }))) &&
        (!expected||equivalent_stdout(expected->standard_output,execution.standard_output)) &&
        (!report_expected||report_detail::exact_or_native_crlf(
            report_expected->standard_output,execution.standard_output));
    bool stderr_correct = selected->standard_error_exact
        ? (check.assertion_check
            ? assertion_native_lines(*selected->standard_error_exact,execution.standard_error)
            : execution.standard_error == *selected->standard_error_exact)
        : (selected->standard_error == StandardErrorExpectation::ignored ||
           !trimmed(execution.standard_error).empty());
    std::string semantic_feedback;
    if(verify_abort) {
        if(!execution.assertion_abort_verified) {
            semantic_feedback="El proceso no acredita un aborto de la aserción solicitada mediante el CRT de MSVC.";
            stderr_correct=false;
        }else stderr_correct=true;
    } else if(check.assertion_check==AssertionMode::repaired &&
              !execution.assertion_repair_probes_correct) {
        semantic_feedback="El cálculo reparado no pasó las entradas independientes conservando assert.";
        stderr_correct=false;
    }
    if(check.observation_report) {
        if(!execution.report_probe_correct) {
            semantic_feedback="La salida no acredita las comparaciones en las entradas independientes del informe.";
            stderr_correct=false;
        } else if(!report_detail::exact_or_native_crlf(
                report_expected->standard_error,execution.standard_error)) {
            semantic_feedback="Las líneas de FORMATO no conservan sus números ni el texto exacto.";
            stderr_correct=false;
        } else if(report_expected->exit_code!=selected->exit_code) {
            return {};
        } else {
            // This is an exact authored diagnostic, with the one native CRT
            // line-ending conversion that stdout already supports.
            stderr_correct=true;
        }
    }
    if(check.rejection_operation) {
        if(!execution.rejection_probe_correct) {
            semantic_feedback="Falta acreditar que la función conserve el std::ostream& recibido en otro flujo.";
            stderr_correct=false;
        }else {
            const auto facts=evaluate_rejection_diagnostics(
                execution.standard_error,*check.rejection_operation,expected->rejected);
            if(!facts.correct){semantic_feedback=facts.reason;stderr_correct=false;}
            if(expected->exit_code!=selected->exit_code) return {};
        }
    }
    const bool exit_code_correct = verify_abort
        ? execution.assertion_abort_verified
        : execution.exit_code == selected->exit_code;
    if (!exit_code_correct) return {OutputVerdict::incorrect, {}, stdout_correct, stderr_correct, false};
    if (stdout_correct && stderr_correct) {
        OutputEvaluation result{OutputVerdict::correct, selected->explanation, true, true};
        if(!selected->explanation.empty())result.feedback_path=selected_path+"/explanation";
        return result;
    }
    if (stdout_correct)
        return {OutputVerdict::incorrect, !semantic_feedback.empty()
            ? semantic_feedback : selected->standard_error_exact
                ? "La salida estándar coincide; stderr no coincide exactamente con el diagnóstico solicitado."
                : "La salida estándar es correcta; falta el diagnóstico solicitado en stderr.", true, false};
    if(!semantic_feedback.empty())
        return {OutputVerdict::incorrect, semantic_feedback, false, false};
    for (std::size_t n=0;n<selected->review_feedback.size();++n) {
        const auto& rule=selected->review_feedback[n];
        if(std::ranges::find(rule.outputs,execution.standard_output)!=rule.outputs.end()) {
            OutputEvaluation result{OutputVerdict::incorrect,rule.text,false,stderr_correct};
            result.feedback_path=selected_path+"/reviewFeedback/"+std::to_string(n)+"/text";
            return result;
        }
    }
    return {OutputVerdict::incorrect, {}, false, stderr_correct};
}

} // namespace lgaed::curriculum
