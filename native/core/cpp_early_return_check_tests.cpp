#include "core/cpp_early_return_check.hpp"
#include <iostream>
#include <stdexcept>

using lgaed::curriculum::cpp_early_return_check;

int main() {
    try {
        const auto check=[](std::string_view source,bool expected,
                            std::string_view name="avisarSiTermino") {
            if(cpp_early_return_check(source,name)!=expected)
                throw std::runtime_error(std::string(source));
        };
        check(R"(void avisarSiTermino(int n){if(n!=0){return;}std::cout<<"ok";})",true);
        check(R"(void avisarSiTermino(int valor) { if (!(valor==0)) return; cout<<"ok"; })",true);
        check(R"(void avisarCambio(bool distinto){if(!distinto)return;std::println("ok");})",true,"avisarCambio");
        check(R"(void avisarSiTermino(int n){if(n!=0){/* return; */}cout<<"ok";})",false);
        check(R"(void avisarSiTermino(int n){if(n==0){cout<<"ok";}})",false);
        check(R"(void avisarSiTermino(int n){if(false)return;cout<<"ok";})",false);
        check(R"(void avisarSiTermino(int n){if(!(1))return;cout<<"ok";})",false);
        check(R"(void avisarSiTermino(int n){if(0!=0)return;cout<<"ok";})",false);
        check(R"(void avisarSiTermino(int n){return;if(n)return;cout<<"ok";})",false);
        check(R"(void avisarSiTermino(int n){cout<<"ok";if(n)return;})",false);
        check(R"(void avisarSiTermino(int n){if(n){auto f=[](){return;};}cout<<"ok";})",false);
        check(R"(void otra(int n){if(n)return;cout<<"ok";})",false);
        check(R"(void avisarSiTermino(int n); void avisarSiTermino(int n){if(n)return;cout<<"ok";})",true);
        check(R"(void avisarSiTermino(int n){if(n)return;else cout<<"ok";})",false);
        check(R"(void avisarSiTermino(int n){if(n)return;})",false);
        std::cout<<"cpp_early_return_check tests passed\n";
    } catch(const std::exception& e) {
        std::cerr<<e.what()<<'\n';
        return 1;
    }
}
