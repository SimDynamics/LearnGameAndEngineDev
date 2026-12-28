#include "core/cpp_guarded_usage_check.hpp"
#include "core/cpp_input_probe.hpp"
#include <fstream>
#include <iostream>
#include <iterator>
#include <stdexcept>
using namespace lgaed::curriculum;
constexpr std::string_view nonce="lgaed_qa_607_1";
static std::string read(const char* p){std::ifstream f(p,std::ios::binary);return {std::istreambuf_iterator<char>(f),{}};}
static CppReferenceCheck spec(bool report) {
    CppReferenceCheck s;
    s.kind="guardedUsage";
    s.signatures={{"repartoValido","bool",{"intValue","intValue"}},
        {report?"informeCorrecto":"cajasCompletas",report?"bool":"int",
            report?std::vector<std::string>{"intValue","intValue","intValue","intValue"}:std::vector<std::string>{"intValue","intValue"}}};
    s.argument_sources={{0,1},report?std::vector<std::size_t>{0,1,2,3}:std::vector<std::size_t>{0,1}};
    s.guarded_operations={"/","%"};
    auto add=[&](std::string in,std::string out,std::string mode,std::size_t idx,int value,std::vector<std::size_t> calls){
        s.cases.push_back({in,mode,{out,out+"\n"},idx,value,calls});
    };
    if(!report) {
        add("120 12","10 0 1","ordinary",0,0,{0,1});
        add("120 5","24 0 1","ordinary",0,0,{0,1});
        add("121 5","Fuera del dominio","ordinary",0,0,{0});
        add("23 12","1 11 1","ordinary",0,0,{0,1});
        add("23 13","Fuera del dominio","ordinary",0,0,{0});
        add("0 1","0 0 1","ordinary",0,0,{0,1});
        add("0 0","Fuera del dominio","ordinary",0,0,{0});
        add("23 12","Fuera del dominio","forceComparisonFalse",0,0,{0});
        add("120 12","9 0 0","forceCount",1,9,{0,1});
    } else {
        add("18 5 3 3","Informe correcto","ordinary",0,0,{0,1});
        add("18 5 3 2","Informe incorrecto","ordinary",0,0,{0,1});
        add("26 13 2 0","Fuera del dominio","ordinary",0,0,{0});
        add("120 12 10 0","Informe correcto","ordinary",0,0,{0,1});
        add("18 5 3 3","Fuera del dominio","forceComparisonFalse",0,0,{0});
        add("120 12 10 0","Informe incorrecto","forceComparisonFalse",1,0,{0,1});
        add("18 5 3 2","Informe correcto","forceComparisonTrue",1,0,{0,1});
    }
    return s;
}
int main(int argc,char**argv){
    try {
        auto a=spec(false),b=spec(true);
        if(!cpp_reference_check_valid(a)||!cpp_reference_check_valid(b))throw std::runtime_error("invalid guarded contract");
        auto bad=a;bad.cases.back().function_index=0;bad.cases.back().mode="forceComparisonTrue";
        if(cpp_reference_check_valid(bad))throw std::runtime_error("forced acceptance admitted");
        auto wrong=b;wrong.argument_sources[1]={0,1,2};
        if(cpp_reference_check_valid(wrong))throw std::runtime_error("missing argument origin admitted");
        CppInputCheck x;x.reference_checks={a};
        auto y=x;y.reference_checks[0].argument_sources[1]={1,0};
        if(cpp_input_extended_frame(x)==cpp_input_extended_frame(y))throw std::runtime_error("argument sources missing from seal");
        if(argc==1){std::cout<<"guarded contract OK\n";return 0;}
        if(argc!=5)throw std::runtime_error("usage: emit|validate p8|p10 case path");
        const auto s=std::string_view(argv[2])=="p10"?b:a;
        const auto index=std::stoul(argv[3]);const auto &c=s.cases.at(index);
        if(std::string_view(argv[1])=="emit"){
            auto source=read(argv[4]);std::vector<CppFunctionSignatureMatch> matches;
            for(const auto& sig:s.signatures){auto m=cpp_function_signature_check(source,sig);if(!m)return 3;matches.push_back(*m);}
            auto plan=make_cpp_guarded_usage_probe(source,s,c,matches,nonce);
            if(!plan)return 4;
            std::cout<<plan->source;return 0;
        }
        if(std::string_view(argv[1])=="validate"){
            auto feedback=cpp_guarded_usage_feedback(read(argv[4]),nonce,s,c);
            if(!feedback.empty()){std::cout<<feedback;return 2;}
            return 0;
        }
        throw std::runtime_error("unknown");
    }catch(const std::exception& e){std::cerr<<e.what();return 1;}
}
