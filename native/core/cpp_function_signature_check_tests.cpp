#include "core/cpp_function_signature_check.hpp"
#include <iostream>
#include <stdexcept>

using namespace lgaed::curriculum;
int main() {
    try {
        const CppFunctionSignatureRequirement compare{"coinciden","bool",{"constStringRef","constStringRef"}};
        const CppFunctionSignatureRequirement count{"","int",{"constIntVectorRef","intValue"}};
        const CppFunctionSignatureRequirement update{"quitarNegativos","void",{"intVectorRef"}};
        const CppFunctionSignatureRequirement swap{"intercambiar","void",{"intRef","intRef"}};
        const auto test=[](const auto& req,std::string_view source,bool expected,
                           std::string_view name={},std::vector<std::string> parameters={}){
            std::string diagnostic;
            const auto result=cpp_function_signature_check(source,req,&diagnostic);
            if(result.has_value()!=expected)throw std::runtime_error(std::string(source)+" "+diagnostic);
            if(result) {
                if((!name.empty()&&result->name!=name)||
                   (!parameters.empty()&&result->parameter_names!=parameters)||
                   source[result->body_open]!='{'||source[result->body_close]!='}'||
                   source[result->parameter_open]!='('||source[result->parameter_close]!=')'||
                   !diagnostic.empty())throw std::runtime_error("Wrong definition match");
            } else if(diagnostic.empty())throw std::runtime_error("Missing diagnosis");
        };
        test(compare,R"(#include <string>
bool coinciden(const std::string& a, const std::string& b){return a==b;})",true,"coinciden",{"a","b"});
        test(compare,R"(using namespace std; inline bool coinciden(string const& p,const string & q) noexcept {return p==q;})",true,"coinciden",{"p","q"});
        test(compare,R"(using std::string; auto coinciden(::std::string const &p,const string& q) -> bool {return p==q;})",true);
        test(compare,R"(bool coinciden(const std::string a,const std::string b){return a==b;})",false);
        test(compare,R"(bool coinciden(std::string& a,const std::string& b){return a==b;})",false);
        test(compare,R"(int coinciden(const std::string& a,const std::string& b){return a==b;})",false);
        test(compare,R"(const bool& coinciden(const std::string& a,const std::string& b){static const bool x=false;return x;})",false);
        test(compare,R"(bool coinciden(const std::string&,const std::string&);)",false);
        test(compare,R"(bool coinciden(const std::string&,const std::string&); // declaration only
int main(){return 0;})",false);
        test(compare,R"(/*bool coinciden(const std::string&a,const std::string&b){return a==b;}*/
int main(){return 0;})",false);
        test(compare,R"(bool coinciden(const std::string& a,const std::string& b);
bool coinciden(const std::string& izquierda,const std::string& derecha){return izquierda==derecha;})",true,"coinciden",{"izquierda","derecha"});
        test(compare,R"(#if 0
bool coinciden(const std::string& a,const std::string& b){return a==b;}
#endif
int main(){return 0;})",false);
        test(count,R"(int contar(const std::vector<int>& cajas,int limite){return 0;}
int main(){return 0;})",true,"contar",{"cajas","limite"});
        test(count,R"(using std::vector; static int contar(vector<int> const& valores,const signed int maximo){return 0;})",true,"contar",{"valores","maximo"});
        test(count,R"(int contar(const std::vector<int> cajas,int limite){return 0;})",false);
        test(count,R"(int contar(std::vector<int>& cajas,int limite){return 0;})",false);
        test(count,R"(int contar(const std::vector<int>& cajas,const int& limite){return 0;})",false);
        test(count,R"(int contar(const std::vector<int>& cajas,int& limite){return 0;})",false);
        test(count,R"(int contar(const std::vector<double>& cajas,int limite){return 0;})",false);
        test(count,R"(int contar1(const std::vector<int>& v,int n){return 0;}
int contar2(const std::vector<int>& v,int n){return 0;})",false);
        test(update,R"(void quitarNegativos(std::vector<int>& xs){for(int& v:xs)if(v<0)v=0;})",true,"quitarNegativos",{"xs"});
        test(update,R"(void quitarNegativos(const std::vector<int>& xs){})",false);
        test(update,R"(void quitarNegativos(std::vector<int> xs){})",false);
        test(update,R"(void quitarNegativos(std::vector<int>&& xs){})",false);
        test(swap,R"(void intercambiar(int &x,int &y){int z=x;x=y;y=z;})",true,"intercambiar",{"x","y"});
        test(swap,R"(void intercambiar(int x,int y){int z=x;x=y;y=z;})",false);
        test(swap,R"(int intercambiar(int& x,int& y){return 0;})",false);
        test(swap,R"(void intercambiar(int const& x,int& y){})",false);
        test(swap,R"(void intercambiar(int& x,int& y);int main(){return 0;})",false);
        test(CppFunctionSignatureRequirement{"main","int",{}},R"(int main(){return 0;})",true,"main");
        test(CppFunctionSignatureRequirement{"","int",{}},R"(int main(){return 0;})",false);
        test(CppFunctionSignatureRequirement{"conUnaMas","int",{"constIntVectorRef"}},R"(int conUnaMas(const std::vector<int>& datos){return datos[0]+1;})",true);
        test(CppFunctionSignatureRequirement{"conUnaMas","int",{"constIntVectorRef"}},R"(int conUnaMas(std::vector<int> datos){++datos[0];return datos[0];})",false);
        std::cout<<"cpp_function_signature_check tests passed\n";
    } catch(const std::exception& e) {
        std::cerr<<e.what()<<'\n';return 1;
    }
}
