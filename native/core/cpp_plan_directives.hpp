#pragma once
#include "core/cpp_reference_contract.hpp"
#include "core/cpp_project.hpp"
#include <map>

namespace lgaed::curriculum::cpp_plan::interfaces {
using File=CppProjectFiles::value_type;
using Token=cpp_expression_repair_detail::Token;
using Words=std::vector<std::string>;

inline Words directive(const Token& token){
    if(!token.value.starts_with("directive:"))return {};
    auto text=std::string_view(token.value).substr(10);
    text.remove_prefix(text.starts_with("%:")?2:1);
    const auto scan=code_format::cpp_tokens(text);
    Words result;
    if(scan)for(const auto& item:*scan)if(!item.starts_with("comment:"))
        result.emplace_back(item.substr(item.find(':')+1));
    return result;
}

// Include only the syntax that the public compiler actually processes.
// Keep the replacement tokens of directives, including the header spelling.
inline std::optional<Words> comparable(std::string_view code){
    if(code.empty())return Words{};
    const auto tokens=cpp_expression_repair_detail::tokens(code);
    if(!tokens)return {};
    Words result;
    for(const auto& token:*tokens){
        if(token.value.starts_with("comment:"))continue;
        if(!token.value.starts_with("directive:")){result.push_back(token.value);continue;}
        auto parts=directive(token);
        if(parts.empty())return {};
        // Whitespace between a macro name and '(' changes the macro's kind.
        if(parts[0]=="define"&&parts.size()>2&&parts[2]=="("){
            const auto raw=std::string_view(token.value).substr(token.value.starts_with("directive:%:")?12:11);
            auto words=cpp_expression_repair_detail::tokens(raw);
            if(!words)return {};
            std::erase_if(*words,[](const auto& t){return t.value.starts_with("comment:");});
            if(words->size()<3)return {};
            result.emplace_back((*words)[1].end==(*words)[2].begin?"function-macro":"object-macro");
        }
        if(parts[0]=="include"&&parts.size()>1&&parts[1]=="<"){
            const auto start=token.value.find('<'),end=token.value.find('>',start);
            if(start==std::string::npos||end==std::string::npos)return {};
            result.push_back("header:"+token.value.substr(start,end-start+1));
        }
        result.emplace_back("directive:");
        for(const auto& word:parts)result.push_back("part:"+word);
    }
    return result;
}
inline std::optional<std::string> fixed_mismatch(const CppProjectFiles& files,const CppReferenceCheck& ref){
    for(const auto& [path,original]:ref.procedure.project_files){
        if(ref.preserve!="program"&&std::ranges::find(ref.procedure.fixed_files,path)==ref.procedure.fixed_files.end())continue;
        const auto current=std::ranges::find(files,path,&File::first);
        if(current!=files.end()){
            if(current->second==original)continue;
            auto a=comparable(original),b=comparable(current->second);
            if(a&&b&&*a==*b)continue;
            if(!a||!b)return std::nullopt;
        }
        return path;
    }
    return std::string{};
}

// Only local directives that cannot put inactive statements in the
// procedure analyser. A scoped switch or literal header alias must have
// expired before any statement. MSVC decides which branches are active.
inline bool only_conditional_includes(std::vector<Token>& tokens){
    std::map<std::string,std::string> macros;
    unsigned depth=0;
    for(auto& t:tokens){
        if(t.value.starts_with("comment:")||cpp_expression_repair_detail::include_directive(t.value))continue;
        if(!t.value.starts_with("directive:")){
            if(depth||!macros.empty())return false;
            continue;
        }
        const auto parts=directive(t);
        if(parts.empty())return false;
        const auto& op=parts.front();
        if(op=="if"||op=="ifdef"||op=="ifndef")++depth;
        else if(op=="include"&&parts.size()==2&&macros.contains(parts[1])){
            const auto& name=macros.at(parts[1]);
            if(!name.starts_with('"')||!name.ends_with('"'))return false;
            t.value="directive:#include "+name;
        }else if(!depth&&op=="define"&&(parts.size()==2||parts.size()==3)){
            if(!macros.emplace(parts[1],parts.size()==3?parts[2]:"").second)return false;
        }else if(!depth&&op=="undef"&&parts.size()==2){
            macros.erase(parts[1]);
        }else if(!depth)return false;
        else if(op=="endif")--depth;
        else if(op!="else"&&op!="elif"&&op!="elifdef"&&op!="elifndef")return false;
    }
    return depth==0&&macros.empty();
}
} // namespace lgaed::curriculum::cpp_plan::interfaces
