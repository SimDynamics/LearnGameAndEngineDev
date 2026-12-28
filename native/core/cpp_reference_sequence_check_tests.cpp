#include "core/cpp_reference_sequence_check.hpp"
#include <iostream>
#include <stdexcept>
#include <string>

using namespace lgaed::curriculum;
namespace {
void require(bool value,const char* message){if(!value)throw std::runtime_error(message);}
const std::string standard=R"CPP(#include <iostream>
#include <utility>
void intercambiar(int& one,int& other){std::swap(one,other);}
)CPP";
void sequence_test(){
    const CppReferenceSequenceCheck once{"swapOnce","intercambiar"};
    const CppReferenceSequenceCheck aliases{"swapAliases","intercambiar"};
    const CppReferenceSequenceCheck twice{"swapTwice","intercambiar"};
    const CppReferenceSequenceCheck vector{"vectorOriginal","quitarNegativos"};
    require(cpp_reference_sequence_check_valid(once)&&cpp_reference_sequence_check_valid(aliases)&&
        cpp_reference_sequence_check_valid(twice)&&cpp_reference_sequence_check_valid(vector),"Valid reference objectives rejected");
    require(!cpp_reference_sequence_check_valid({"swapOnce","main"})&&!cpp_reference_sequence_check_valid({"other","intercambiar"}),"Invalid objectives accepted");
    const auto single=standard+R"CPP(int main(){int izquierda{8},derecha{-3};
        intercambiar((izquierda), derecha);std::cout<<izquierda<<derecha;}
)CPP";
    require(cpp_reference_sequence_instrument(single,once).has_value(),"Equivalent qualified std::swap and parenthesized argument rejected");
    auto missing=standard+"int main(){int izquierda{8},derecha{-3};std::swap(izquierda,derecha);}";
    require(!cpp_reference_sequence_instrument(missing,once),"Missing actual named call accepted");
    const auto share=standard+R"CPP(int main(){int izquierda{10},derecha{-4};
        auto& vistaIzquierda=izquierda;int &vistaDerecha(derecha);int& segundaVista{izquierda};
        intercambiar(vistaIzquierda, vistaDerecha);
        intercambiar(vistaIzquierda, segundaVista);
        ::intercambiar(vistaIzquierda, vistaDerecha);}
)CPP";
    require(cpp_reference_sequence_instrument(share,aliases).has_value(),"Valid alias syntax rejected");
    auto wrong=share;const std::string shared_call="intercambiar(vistaIzquierda, segundaVista)";
    wrong.replace(wrong.find(shared_call),shared_call.size(),"intercambiar(vistaDerecha,vistaDerecha)");
    require(!cpp_reference_sequence_instrument(wrong,aliases),"Wrong shared right variable accepted as authored aliases");
    auto direct=share;auto p=direct.find("intercambiar(vistaIzquierda, segundaVista)");direct.replace(p,std::string("intercambiar(vistaIzquierda, segundaVista)").size(),"intercambiar(izquierda,izquierda)");
    require(!cpp_reference_sequence_instrument(direct,aliases),"Named alias omission passed");
    const auto round=standard+R"CPP(int main(){int x{},y{};std::cin>>x>>y;
        intercambiar(x,y);intercambiar((x),(x));intercambiar(x,y);}
)CPP";
    require(cpp_reference_sequence_instrument(round,twice).has_value(),"Unspecified user variable names rejected");
    require(cpp_reference_sequence_independent_probe(round,twice).has_value(),"Actual function harness missing");
    const auto normalize=R"CPP(#include <vector>
void quitarNegativos(std::vector<int>& values){for(auto& x:values)if(x<0)x=0;}
int main(){std::vector<int> numeros{-8,2,-3};quitarNegativos(numeros);})CPP";
    require(cpp_reference_sequence_instrument(normalize,vector).has_value(),"Correct vector signature/actual call rejected");
    require(cpp_reference_sequence_independent_probe(normalize,vector).has_value(),"Vector independent harness missing");
    auto by_value=std::string(normalize);by_value.replace(by_value.find("int>& values"),12,"int> values");
    require(!cpp_reference_sequence_instrument(by_value,vector),"By-value vector accepted");
}
void trace_test(){
    const CppReferenceSequenceCheck once{"swapOnce","intercambiar"},aliases{"swapAliases","intercambiar"},
        twice{"swapTwice","intercambiar"},vector{"vectorOriginal","quitarNegativos"};
    const auto one="LGAED reference swap 1 8 -3 -3 8 1 2 1 1\r\nLGAED reference end 1 1 1\r\n";
    require(cpp_reference_sequence_verify(once,one,""),"Correct actual swap trace rejected");
    require(!cpp_reference_sequence_verify(once,"LGAED reference swap 1 8 -3 -3 8 1 2 0 1\nLGAED reference end 0 1 1\n",""),"Print-based imitation accredited without named function entry");
    const std::string three="LGAED reference swap 1 10 -4 -4 10 1 2 1 1\n"
        "LGAED reference swap 2 -4 10 -4 10 1 1 1 1\n"
        "LGAED reference swap 1 -4 10 10 -4 1 2 1 1\nLGAED reference end 3 3 1\n";
    require(cpp_reference_sequence_verify(aliases,three,""),"Alias sequence trace rejected");
    require(cpp_reference_sequence_verify(twice,three,"10 -4"),"Authentic ordered calls with original input rejected");
    require(!cpp_reference_sequence_verify(twice,three,"-4 10"),"Wrong original input values accepted");
    require(!cpp_reference_sequence_verify(twice,three,"10 -4 999999999999999999999"),"Malformed original input accepted");
    auto damaged=three;auto position=damaged.find("1 1 1 1",damaged.find("swap 2"));damaged.replace(position,7,"2 2 1 1");
    require(!cpp_reference_sequence_verify(aliases,damaged,""),"Same right object accepted instead of same left");
    damaged=three;const auto second=damaged.find("LGAED reference swap 2");damaged.erase(second,damaged.find('\n',second)-second+1);
    require(!cpp_reference_sequence_verify(twice,damaged,"10 -4"),"Missing middle real call not rejected");
    require(cpp_reference_sequence_verify(twice,"LGAED reference swap 1 4 4 4 4 1 2 1 1\n"
        "LGAED reference swap 2 4 4 4 4 1 1 1 1\nLGAED reference swap 1 4 4 4 4 1 2 1 1\nLGAED reference end 3 3 1\n","4 4"),"Equal distinct integer values confused with alias");
    require(cpp_reference_sequence_verify(vector,"LGAED reference vector before 4 0 -8 2 -3\n"
        "LGAED reference vector after 4 0 0 2 0\nLGAED reference vector call 1 1\nLGAED reference end 1 1 1\n","4 0 -8 2 -3"),"Correct original vector mutation rejected");
    require(!cpp_reference_sequence_verify(vector,"LGAED reference vector before 4 0 -8 2 -3\n"
        "LGAED reference vector after 4 0 -8 2 -3\nLGAED reference vector call 1 1\nLGAED reference end 1 1 1\n","4 0 -8 2 -3"),"Output-only normalization without vector change accepted");
    require(cpp_reference_sequence_verify(vector,"LGAED reference vector before 0\nLGAED reference vector after 0\n"
        "LGAED reference vector call 1 1\nLGAED reference end 1 1 1\n","0"),"Empty vector rejected");
    require(cpp_reference_sequence_independent_verified("LGAED reference independent ok\r\n")&&
        !cpp_reference_sequence_independent_verified("LGAED reference independent ok\nother"),"Independent exact trace not authenticated");
}
}
int main(){try{sequence_test();trace_test();std::cout<<"PASS reference sequence lexical and execution trace contracts\n";return 0;}catch(const std::exception& e){std::cerr<<e.what()<<'\n';return 1;}}
