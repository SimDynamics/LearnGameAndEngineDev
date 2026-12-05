#pragma once
#include "core/narration_state.hpp"
#include <algorithm>
#include <optional>
#include <string_view>

namespace lgaed::narration::publication {
// The route comes from the exact published layout; only a surviving block or
// the retained first-page title owns a passage in both pages.
template<class Route>
std::optional<std::string> prior_owner(const Route& route,std::string_view current){
    if(!current.starts_with(route.target_prefix))return {};
    const auto suffix=current.substr(route.target_prefix.size());
    if(suffix=="title")return route.retain_title?std::optional(route.owner_prefix+"title"):std::nullopt;
    const auto slash=suffix.find('/');
    if(slash==std::string_view::npos||
        std::ranges::find(route.retained_blocks,suffix.substr(0,slash))==route.retained_blocks.end())return {};
    return route.owner_prefix+std::string(suffix);
}

template<class Route>
bool owns_proof(const Route& route,const SemanticPlanProof& proof){
    return !proof.regions.empty()&&std::ranges::all_of(proof.regions,[&](const auto& field){
        if(!field.owner.starts_with(route.owner_prefix))return false;
        const auto suffix=std::string_view(field.owner).substr(route.owner_prefix.size());
        if(suffix=="title")return true;
        const auto slash=suffix.find('/');
        return slash!=std::string_view::npos&&std::ranges::find(route.block_ids,suffix.substr(0,slash))!=route.block_ids.end();
    });
}
template<class Route,class Part> struct Plan {
    Route route;
    std::string key;
    std::vector<Part> parts;
};

// Plans are authenticated using their complete historic script before this
// function sees them. When pages merge, each block contributes its own last
// position; a new sentence or a changed cell starts at its first syllable.
template<class Route,class Part,class Owner,class Equivalent,class IsFeedback,class Admission>
std::optional<Position> resume(const History& history,const std::vector<Plan<Route,Part>>& plans,
        const std::vector<Part>& current,Owner owner,Equivalent equivalent,IsFeedback feedback,Admission admission){
    struct Source {const Plan<Route,Part>* plan;Position at;};
    std::vector<Source> sources;
    for(const auto& plan:plans)if(auto at=restore(history,plan.key,plan.parts.size()))
        sources.push_back({&plan,std::move(*at)});
    if(sources.empty()||current.empty())return {};
    // Stable order resolves identical layout hashes by bounded slot recency.
    std::stable_sort(sources.begin(),sources.end(),[](const auto& a,const auto& b){return a.plan->route.revision>b.plan->route.revision;});
    Position result;bool positioned=false,heard_contiguous=true;
    for(std::size_t i=0;i<current.size();++i){
        const auto& part=current[i];bool passed=false,heard=false;
        for(const auto& source:sources){
            const auto& plan=*source.plan;
            const auto previous_owner=prior_owner(plan.route,owner(part));if(!previous_owner)continue;
            const auto before=std::ranges::find_if(plan.parts,[&](const auto& prior){
                return owner(prior)==*previous_owner&&equivalent(prior,part);});
            // A more recent authenticated version of this block supersedes
            // older pauses, even when it removed or replaced this field.
            if(before==plan.parts.end())break;
            const auto index=static_cast<std::int64_t>(before-plan.parts.begin());
            passed=source.at.finished||index<source.at.segment;
            heard=index<source.at.heard_through;
            if(!admission(part).empty()&&!admission(*before).empty()&&
                std::ranges::find(source.at.feedback_admissions,admission(*before))!=source.at.feedback_admissions.end())
                result.feedback_admissions.push_back(admission(part));
            if(!positioned&&index==source.at.segment){
                result.milliseconds=source.at.milliseconds;
                result.heard_prefix=source.at.heard_prefix;
                if(result.heard_prefix&&result.heard_prefix->recording_binding.empty())result.heard_prefix->recording_binding=plan.key;
            }
            break;
        }
        if(!positioned){
            result.segment=static_cast<std::int64_t>(i);
            if(!passed)positioned=true;
            else if(i+1<current.size()){result.milliseconds=0;result.heard_prefix.reset();}
        }
        if(feedback(part)&&heard_contiguous){
            heard_contiguous=heard;
            if(heard)result.heard_through=static_cast<std::int64_t>(i+1);
        }
    }
    result.finished=!positioned;
    return result;
}
}
