#pragma once
// A narrow lexical proof for one ordinary C++ stdout label and the matching
// line prefix in every exact authored answer. Publication/history ownership
// is authenticated separately by the loader; this never edits student data.
#include "core/code_format_compat.hpp"

#include <algorithm>
#include <cstddef>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace lgaed::curriculum::output_label {

struct Rewrite {
    std::string code, original_label;
    std::vector<std::string> answers;
};

inline bool valid_label(std::string_view label) {
    if(label.size()<3||!label.ends_with(": "))return false;
    const auto body=label.substr(0,label.size()-2);
    if(body.empty()||body.front()==' '||body.back()==' ')return false;
    return std::ranges::none_of(body,[](unsigned char value) {
        return value<=0x1f||value==0x7f||(value>='0'&&value<='9')||
            value==':'||value=='"'||value=='\\';
    });
}

inline bool exactly_once(std::string_view source,std::string_view value) {
    const auto at=source.find(value);
    return at!=source.npos&&source.find(value,at+1)==source.npos;
}

[[nodiscard]] inline std::optional<Rewrite> rewrite(
        std::string_view source,const std::vector<std::string>& answers,
        std::size_t literal_index,std::string_view replacement,std::size_t answer_line) {
    if(!valid_label(replacement)||answers.empty()||
            code_format::physical_splice(source))return {};
    const auto scanned=code_format::cpp_tokens(source);
    if(!scanned||literal_index>=scanned->size())return {};
    const auto& tokens=*scanned;
    for(const auto& token:tokens) {
        if(token=="op:\\")return {};
        if(token.starts_with("directive:")&&!code_format::cpp_literal_include(token))return {};
    }
    const auto selected=std::string_view(tokens[literal_index]);
    if(!selected.starts_with("literal:\"")||!selected.ends_with('"')||
            selected.size()<10)return {};
    const auto original=selected.substr(9,selected.size()-10);
    if(!valid_label(original)||original==replacement||
            !exactly_once(source,original)||source.find(replacement)!=source.npos)return {};
    if(literal_index<4||literal_index+2>=tokens.size()||
            tokens[literal_index-4]!="id:std"||tokens[literal_index-3]!="op:::"||
            tokens[literal_index-2]!="id:cout"||tokens[literal_index-1]!="op:<<"||
            tokens[literal_index+1]!="op:<<"||
            !(tokens[literal_index+2].starts_with("id:")||
              tokens[literal_index+2].starts_with("number:")))return {};
    if(literal_index>4&&tokens[literal_index-5]!="op:;"&&
            tokens[literal_index-5]!="op:{"&&tokens[literal_index-5]!="op:}")return {};
    // The lexer preserves comments and directives as tokens. Walk its exact
    // physical spans; only whitespace may occur between consecutive tokens.
    std::size_t cursor=0,opening=0;
    for(std::size_t index=0;index<=literal_index;++index) {
        const auto token=std::string_view(tokens[index]);
        const auto colon=token.find(':');
        if(colon==token.npos)return {};
        const auto bytes=token.substr(colon+1);
        const auto found=source.find(bytes,cursor);
        if(found==source.npos||!std::ranges::all_of(source.substr(cursor,found-cursor),
                [](char value){return code_format::space(value);}))return {};
        if(index==literal_index)opening=found;
        cursor=found+bytes.size();
    }
    Rewrite result;
    result.original_label=std::string(original);
    result.code=std::string(source.substr(0,opening))+"\""+
        std::string(replacement)+"\""+std::string(source.substr(cursor));
    const auto revised=code_format::cpp_tokens(result.code);
    if(!revised||revised->size()!=tokens.size())return {};
    for(std::size_t index=0;index<tokens.size();++index)
        if((*revised)[index]!=(index==literal_index?
                "literal:\""+std::string(replacement)+"\"":tokens[index]))return {};
    for(const auto& answer:answers) {
        if(!exactly_once(answer,original)||answer.find(replacement)!=answer.npos)return {};
        std::size_t start=0;
        for(std::size_t line=0;line<answer_line;++line) {
            const auto next=answer.find('\n',start);
            if(next==answer.npos)return {};
            start=next+1;
        }
        const auto tail=std::string_view(answer).substr(start);
        const auto newline=tail.find('\n');
        auto line=tail.substr(0,newline);
        if(line.ends_with('\r'))line.remove_suffix(1);
        if(!line.starts_with(original)||line.size()==original.size())return {};
        result.answers.push_back(answer.substr(0,start)+std::string(replacement)+
            answer.substr(start+original.size()));
    }
    return result;
}
} // namespace lgaed::curriculum::output_label
