#pragma once

#include "core/lesson.hpp"
#include "platform/windows/state_store.hpp"
#include <winrt/Windows.Data.Json.h>

namespace lgaed::windows {
inline bool math_completion_candidate(const curriculum::Block& block,const state::Response& response){
    return response.correct||(!block.previous_assessments.empty()&&state::response_reviewed(response,block));
}
inline std::vector<std::string> published_math_sources(const curriculum::Block& block){
    std::vector<std::string> sources;
    for(auto it=block.previous_assessments.rbegin();it!=block.previous_assessments.rend();++it)
        if((*it)->type==curriculum::BlockType::math_puzzle)sources.emplace_back(curriculum::math_evaluation_source(**it));
    return sources;
}
struct MathRestoreVerdict {bool compatible=false,correct=false;};
// Re-run the student's actual responses against the recorded criteria and
// the current activity. A matching fingerprint authenticates which published
// assessment issued the old result, including a reviewed unsuccessful try.
template<class Evaluate>
MathRestoreVerdict restore_published_math(const winrt::Windows::Data::Json::JsonObject& saved,
        const winrt::Windows::Data::Json::JsonObject& current,std::span<const std::string> previous,Evaluate evaluate){
    if(!current.GetNamedBoolean(L"evaluable",false))return {};
    const auto fingerprint=saved.GetNamedString(L"contentFingerprint",L"");
    if(fingerprint.empty())return {};
    const bool old_correct=saved.GetNamedBoolean(L"correct",false),correct=current.GetNamedBoolean(L"correct",false);
    if(fingerprint==current.GetNamedString(L"contentFingerprint",L""))return {true,old_correct&&correct};
    for(const auto& source:previous){
        const auto old=evaluate(source);
        if(old.GetNamedBoolean(L"evaluable",false)&&old.GetNamedString(L"contentFingerprint",L"")==fingerprint
                &&old.GetNamedBoolean(L"correct",false)==old_correct)return {true,correct};
    }
    return {};
}
}
